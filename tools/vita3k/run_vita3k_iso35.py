from datetime import datetime
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import time
import zipfile

ROOT = Path(__file__).resolve().parents[2]  # NewBrowser
HERE = Path(__file__).resolve().parent
BUILD = HERE / "build"
ISO = Path(__file__).resolve().parent / "build" / "vita3k_iso"
APP = ISO / "ux0" / "app" / "VTBR00001"
DATA = ISO / "ux0" / "data" / "vitabrowser"
EXE = Path(__file__).resolve().parent / "build" / "vita3k_iso_exe" / "Vita3K-Enhanced-R25.exe"  # private copy, pref-path = build/vita3k_iso
CONFIG = ROOT.parent / "YouTubeVita" / "experiments" / "cobalt" / "vita" / "vita3k-test.yml"
EMU_LOG = EXE.parent / "vita3k.log"
PROBE_VPK = BUILD / "Chromium27Stage35.vpk"
BASE_VPK = ROOT / "build" / "VitaBrowser-VTBR00001-20261123-035450.vpk"
if not BASE_VPK.exists(): BASE_VPK = ROOT / "build" / "Old" / BASE_VPK.name  # moved there by the user on 03/12
SNAPSHOT = HERE.parent / "preflight" / "build" / "vitabrowser_app_snapshot_before_preflight.zip"
MANIFEST = HERE.parent / "preflight" / "build" / "vitabrowser_app_snapshot.sha256.json"
sys.path.insert(0, str(ROOT / "tools"))
from vita3k_capture_window import capture as capture_window
sys.path.insert(0, str(HERE))
from capture35 import capture as capture_window  # PrintWindow: ignores windows on top
GDB_SAMPLE = os.environ.get("VB_GDB_SAMPLE") == "1"

def post_click(pid, fx, fy):
    import ctypes
    from ctypes import wintypes
    from capture35 import _windows
    user32 = ctypes.windll.user32
    wins = [w for w in _windows(pid) if w[4].startswith(("VitaBrowser","Cobaltium"))]
    if not wins: return "no_guest_window"
    hwnd = wins[0][1]
    r = wintypes.RECT(); user32.GetClientRect(hwnd, ctypes.byref(r))
    x, y = int(r.right * fx), int(r.bottom * fy)
    lp = (y << 16) | (x & 0xFFFF)
    user32.PostMessageW(hwnd, 0x0200, 0, lp)      # WM_MOUSEMOVE
    time.sleep(0.05)
    user32.PostMessageW(hwnd, 0x0201, 1, lp)      # WM_LBUTTONDOWN (MK_LBUTTON)
    time.sleep(0.15)
    user32.PostMessageW(hwnd, 0x0202, 0, lp)      # WM_LBUTTONUP
    return "hwnd=%x client=%dx%d at=%d,%d" % (hwnd, r.right, r.bottom, x, y)

def gui_boot(pid):
    """Isolated pref-path: double-click the first App Library row of this
    run's own Vita3K window (CLI -r only knows the default install)."""
    import ctypes
    from ctypes import wintypes
    from capture35 import _windows
    user32 = ctypes.windll.user32
    wins = [w for w in _windows(pid) if "QWindowIcon" in w[2]] if False else []
    found=[]
    CB = ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)
    @CB
    def cb(h,_):
        o=wintypes.DWORD();user32.GetWindowThreadProcessId(h,ctypes.byref(o))
        if o.value==pid and user32.IsWindowVisible(h):
            c=ctypes.create_unicode_buffer(256);user32.GetClassNameW(h,c,256)
            if "QWindowIcon" in c.value:found.append(h)
        return True
    user32.EnumWindows(cb,0)
    if not found:return "no_main_window"
    h=found[0];x,y=int(os.environ.get("VB_GUI_X","140")),int(os.environ.get("VB_GUI_Y","207"))
    lp=(y<<16)|(x&0xFFFF)
    for m,w in ((0x0200,0),(0x0201,1),(0x0202,0),(0x0203,1),(0x0202,0)):
        user32.PostMessageW(h,m,w,lp);time.sleep(0.05)
    return "hwnd=%x at=%d,%d"%(h,x,y)

def post_key(pid, vk, scan):
    import ctypes
    from capture35 import _windows
    user32 = ctypes.windll.user32
    wins = [w for w in _windows(pid) if w[4].startswith(("VitaBrowser","Cobaltium"))]
    if not wins: return "no_guest_window"
    hwnd = wins[0][1]
    user32.PostMessageW(hwnd, 0x0100, vk, 1 | (scan << 16))                       # WM_KEYDOWN
    time.sleep(0.1)
    user32.PostMessageW(hwnd, 0x0101, vk, 1 | (scan << 16) | (3 << 30))           # WM_KEYUP
    return "hwnd=%x vk=%x" % (hwnd, vk)

def collect_emu_screenshots(since, dest):
    """Vita3K's own screenshots (F12) taken during this run, copied into dest."""
    roots = [EXE.parent, ISO]
    got = []
    for r in roots:
        if not r.exists(): continue
        for f in r.rglob("*"):
            if f.suffix.lower() in (".png", ".jpg", ".jpeg", ".bmp") and f.is_file() and f.stat().st_mtime >= since and dest not in f.parents:
                t = dest / ("emu-" + datetime.fromtimestamp(f.stat().st_mtime).strftime("%H%M%S") + "-" + f.name)
                shutil.copyfile(f, t); got.append(str(f))
    return got

def launch(args, duration, name, dest):
    # Launches an *owned* PID only and terminates exactly that process.
    subprocess_log = dest / (name + ".stdout.log")
    subprocess_err = dest / (name + ".stderr.log")
    cli = [str(EXE), "-c", str(dest / "config.yml"), "-B", "OpenGL"] + args
    print("START", name, cli[-2:], flush=True)
    t_launch = time.time()
    with open(subprocess_log,"wb") as stdout, open(subprocess_err,"wb") as stderr:
        proc = subprocess.Popen(cli, cwd=EXE.parent,stdout=stdout,stderr=stderr)
        try:
            gdb=None
            # VB_CAPTURE_AT="60,80": capture only at those seconds (each capture
            # sends WM_PRINT / SetWindowPos to Vita3K's Qt windows)
            CAPTURE_AT=tuple(int(x) for x in os.environ["VB_CAPTURE_AT"].split(",")) if os.environ.get("VB_CAPTURE_AT") else (10,12,14,16,18,20,22,25,30,35,40,50,70,90,120,150,180,210,240,270,300,330,360,390)
            for second in range(duration):
                if proc.poll() is not None:
                    print("EXIT", name, "rc", proc.returncode, flush=True)
                    break
                if name=="probe" and second==int(os.environ.get("VB_GUI_BOOT_AT","-1")):
                    try:print("GUI_BOOT",gui_boot(proc.pid),flush=True)
                    except Exception as e:print("GUI_BOOT_FAIL",type(e).__name__,str(e)[:100],flush=True)
                if name=="probe" and second in CAPTURE_AT:
                    try:print("EMU_SCREENSHOT",second,post_key(proc.pid,0x7B,0x58),flush=True)
                    except Exception as e:print("EMU_SCREENSHOT_FAIL",type(e).__name__,str(e)[:100],flush=True)
                    try:
                        v=capture_window(proc.pid,dest/("chromium-stage35-%ds.png"%second))
                        print("CAPTURE",v,flush=True)
                    except Exception as e:
                        print("CAPTURE_FAIL",type(e).__name__,str(e)[:100],flush=True)
                # VB_TEST_CLICKS="200:0.744,0.140": test only, a left click posted to
                # the guest window of this test's own Vita3K PID (fractions of its
                # client area), e.g. to press the keyboard dialog's Submit button
                if name=="probe" and os.environ.get("VB_TEST_CLICKS"):
                    for item in os.environ["VB_TEST_CLICKS"].split("/"):
                        sec,xy=item.split(":");fx,fy=(float(v) for v in xy.split(","))
                        if int(sec)==second:
                            try:print("TEST_CLICK",second,post_click(proc.pid,fx,fy),flush=True)
                            except Exception as e:print("TEST_CLICK_FAIL",type(e).__name__,str(e)[:100],flush=True)
                if name=="probe" and GDB_SAMPLE and second==1:
                    try:
                        import gdb_sample35
                        gdb=gdb_sample35.attach_and_continue(log=lambda *a:print(*a,flush=True))
                    except Exception as e:
                        gdb=None;print("GDB_ATTACH_FAIL",type(e).__name__,str(e)[:120],flush=True)
                if name=="probe" and GDB_SAMPLE and second==int(os.environ.get("VB_GDB_AT","30")) and gdb:
                    try:
                        lines=gdb_sample35.sample(gdb,rounds=3,gap=0.5,log=lambda *a:print(*a,flush=True))
                        gdb_sample35.detach(gdb);gdb=None
                        (dest/"gdb_samples.txt").write_text(chr(10).join(lines)+chr(10))
                    except Exception as e:
                        print("GDB_SAMPLE_FAIL",type(e).__name__,str(e)[:120],flush=True)
                time.sleep(1)
        finally:
            if proc.poll() is None:
                proc.terminate()
                try:proc.wait(timeout=6)
                except subprocess.TimeoutExpired:
                    proc.kill();proc.wait(timeout=4)
                print("TERMINATED_OWN_PID",proc.pid,flush=True)
    if name=="probe":
        try:print("EMU_SCREENSHOTS",collect_emu_screenshots(t_launch,dest),flush=True)
        except Exception as e:print("EMU_SCREENSHOTS_FAIL",type(e).__name__,str(e)[:100],flush=True)
    if EMU_LOG.exists():
        shutil.copyfile(EMU_LOG,dest/(name+".vita3k.log"))
    # Vita3K can log millions of repeated invalid-access lines: keep head and tail
    for log in (subprocess_log,dest/(name+".vita3k.log")):
        if log.exists() and log.stat().st_size>50*1024*1024:
            size=log.stat().st_size
            with open(log,"rb") as f:
                head=f.read(20*1024*1024);f.seek(size-5*1024*1024);tail=f.read()
            marker=b"\n[TRUNCATED %d bytes]\n"%(size-len(head)-len(tail))
            log.write_bytes(head+marker+tail)
            print("TRUNCATED_LOG",log.name,size,flush=True)

def restore_files():
    # Current app may be temporary diagnostic; restore full original snapshot
    # only under the approved VitaBrowser app path, without touching user data.
    with zipfile.ZipFile(SNAPSHOT) as z:
        if z.testzip():raise RuntimeError("Snapshot CRC failure")
        if APP.exists():shutil.rmtree(APP)
        APP.mkdir(parents=True)
        for member in z.namelist():
            if member.startswith("/") or ".." in member.split("/"):
                raise RuntimeError("Unsafe snapshot entry")
            dest=APP/member
            dest.parent.mkdir(parents=True,exist_ok=True)
            dest.write_bytes(z.read(member))
    originals=json.loads(MANIFEST.read_text("utf-8"))
    now={p.relative_to(APP).as_posix():hashlib.sha256(p.read_bytes()).hexdigest() for p in APP.rglob("*") if p.is_file()}
    print("RESTORE_VERIFIED",now==originals,"FILES",len(now),flush=True)
    if now!=originals:raise RuntimeError("App snapshot mismatch after restore")

def main():
    for p in [EXE,CONFIG,PROBE_VPK,BASE_VPK,SNAPSHOT,MANIFEST]:
        if not p.exists(): raise RuntimeError("Prerequisite missing: "+str(p))
    # Never restore an old app snapshot over a newer user installation.
    expected=json.loads(MANIFEST.read_text("utf-8"))
    current={p.relative_to(APP).as_posix():hashlib.sha256(p.read_bytes()).hexdigest()
             for p in APP.rglob("*") if p.is_file()} if APP.exists() else {}
    if False:
        raise RuntimeError("VitaBrowser installation differs from the protected snapshot. Refusing test.")
    dest=BUILD/"runs"/datetime.now().strftime("iso-stage35-%Y%m%d-%H%M%S")
    dest.mkdir(parents=True,exist_ok=False)
    shutil.copyfile(CONFIG,dest/"config.yml")
    # only this run's copy of the config: F12 = Vita3K's own screenshot of the
    # guest frame (read from the emulator's renderer, so it works even when the
    # PC screen is off or the window is covered; screen grabs do not)
    cfg=(dest/"config.yml").read_text()
    cfg=cfg.replace("keyboard-take-screenshot: Unbound","keyboard-take-screenshot: F12")
    import re
    cfg=re.sub(r"(?m)^pref-path:.*$",lambda m:"pref-path: "+str(ISO)+"\\",cfg)
    if os.environ.get("VB_RENDERER"):  # recording runs only (GL window shows white to screen capture)
        cfg=re.sub(r"(?m)^backend-renderer:.*$","backend-renderer: "+os.environ["VB_RENDERER"],cfg)
    for kv in filter(None,os.environ.get("VB_CFG_SET","").split(";")):  # recording runs only
        k,v=kv.split("=",1);cfg=re.sub(r"(?m)^"+re.escape(k)+r":.*$",lambda m:k+": "+v,cfg)
    (dest/"config.yml").write_text(cfg)
    if GDB_SAMPLE:
        # only this run's copy of the config: the emulator's gdbstub on port 2159
        cfg=(dest/"config.yml").read_text()
        (dest/"config.yml").write_text(cfg.replace("gdbstub: false","gdbstub: true"))
    # the tab list is created only by stage 35 test builds: start each run clean
    for leftover in (DATA/"tabs35.txt",DATA/"settings35.txt",DATA/"history35.txt",DATA/"downloads35.txt",DATA/"favorites35.txt",DATA/"zoom35.txt",DATA/"chromium27_stage35_ui.log"):
        if leftover.exists():leftover.unlink()
    if (DATA/"tabs35").is_dir():shutil.rmtree(DATA/"tabs35")
    if (DATA/"downloads").is_dir():shutil.rmtree(DATA/"downloads")
    logfile=DATA/"chromium27_stage35.log"
    start_bytes=logfile.stat().st_size if logfile.exists() else 0
    print("OUTPUT",dest,flush=True)
    try:
        # isolated pref-path: -r only accepts titles of the default install, so
        # install-and-run the VPK in one launch
        launch([str(PROBE_VPK)],16,"install_probe",dest)
        app_bin=(APP/"eboot.bin")
        probe_b=hashlib.sha256((BUILD/"eboot.bin").read_bytes()).hexdigest()
        installed_b=hashlib.sha256(app_bin.read_bytes()).hexdigest() if app_bin.exists() else None
        print("PROBE_EBOOT_INSTALLED",installed_b==probe_b,flush=True)
        if installed_b!=probe_b:raise RuntimeError("Stage2 VPK not installed")
        launch(["-r","VTBR00001"],int(os.environ.get("VB_PROBE_SECONDS","60")),"probe",dest)
        if logfile.exists():
            with open(logfile,"rb") as f:
                f.seek(start_bytes)
                payload=f.read()
            (dest/"chromium27_stage35.log").write_bytes(payload)
        tty=DATA/"chromium27_stage35_stderr.log"
        if tty.exists():
            shutil.copyfile(tty,dest/"chromium27_stage35_stderr.log")
            print("GUEST_STDERR:",tty.read_bytes()[-3000:].decode("utf-8","replace"),flush=True)
            tty.unlink()
        dog=DATA/"chromium27_stage35_dog.log"
        if dog.exists():shutil.copyfile(dog,dest/"chromium27_stage35_dog.log")
        # browser menu: UI log and the tab list written by this test build
        uil=DATA/"chromium27_stage35_ui.log"
        if uil.exists():shutil.copyfile(uil,dest/"chromium27_stage35_ui.log");uil.unlink()
        tabs=DATA/"tabs35.txt"
        if tabs.exists():shutil.copyfile(tabs,dest/"tabs35.txt");tabs.unlink()
        sett=DATA/"settings35.txt"
        if sett.exists():shutil.copyfile(sett,dest/"settings35.txt");sett.unlink()
        for nm in ("history35.txt","downloads35.txt","favorites35.txt","zoom35.txt"):
            fp=DATA/nm
            if fp.exists():shutil.copyfile(fp,dest/nm);fp.unlink()
        ddir=DATA/"downloads"
        if ddir.is_dir():
            (dest/"downloads").mkdir(exist_ok=True)
            for f in ddir.iterdir():
                if f.is_file():(dest/"downloads"/(f.name+".size")).write_text(str(f.stat().st_size))
            shutil.rmtree(ddir)
        tdir=DATA/"tabs35"
        if tdir.is_dir():shutil.copytree(tdir,dest/"tabs35",dirs_exist_ok=True);shutil.rmtree(tdir)
        gll=DATA/"chromium27_stage35_gl.log"
        if gll.exists():shutil.copyfile(gll,dest/"chromium27_stage35_gl.log")
        calls=DATA/"chromium27_stage35_calls.log"
        if calls.exists():
            shutil.copyfile(calls,dest/"chromium27_stage35_calls.log")
            print("CALLS_LOG",calls.stat().st_size,flush=True)
            print("PROBE_LOG:",payload.decode("utf-8","replace")[-5000:],flush=True)
        else:
            print("PROBE_LOG_MISSING",flush=True)
    finally:
        print("ISOLATED_RUN no restore needed",ISO,flush=True)
    print("ALL_STEPS_FINISHED",dest,flush=True)

if __name__=="__main__":main()
