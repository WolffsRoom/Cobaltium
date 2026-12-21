"""Stage 35: capture the Vita3K window this test started with PrintWindow
(PW_RENDERFULLCONTENT), so a window lying on top of it (for example a pending
Windows Firewall prompt, which is left untouched for the user) does not end up
in the evidence. Falls back to the screen-region grab of tools/."""
import ctypes
from ctypes import wintypes
from pathlib import Path
from PIL import Image

_seen = []
def _windows(pid):
    user32 = ctypes.windll.user32
    out = []
    CB = ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)
    @CB
    def cb(hwnd, _):
        owner = wintypes.DWORD()
        user32.GetWindowThreadProcessId(hwnd, ctypes.byref(owner))
        if owner.value != pid:
            return True
        if not user32.IsWindowVisible(hwnd):
            c = ctypes.create_unicode_buffer(256); user32.GetClassNameW(hwnd, c, 256)
            _seen.append("%x:%s:hidden" % (hwnd, c.value))
            return True
        r = wintypes.RECT(); user32.GetWindowRect(hwnd, ctypes.byref(r))
        w, h = r.right - r.left, r.bottom - r.top
        t0 = ctypes.create_unicode_buffer(256); user32.GetClassNameW(hwnd, t0, 256)
        _seen.append("%x:%s:%dx%d:vis" % (hwnd, t0.value, w, h))
        if w > 300 and h > 200:
            t = ctypes.create_unicode_buffer(512); user32.GetWindowTextW(hwnd, t, 512)
            out.append((w * h, hwnd, w, h, t.value))
        return True
    user32.EnumWindows(cb, 0)
    return out

def capture(pid: int, path: Path):
    wins = _windows(pid)
    if not wins:
        return "NO_WINDOW"
    # Vita3K draws the guest in its own (SDL) window next to the Qt library
    # window: capture every window of the process, the largest one first.
    results = []
    for k, (_, hwnd, w, h, title) in enumerate(sorted(wins, reverse=True)):
        p = path if k == 0 else path.with_name(path.stem + "-w%d" % k + path.suffix)
        results.append(_grab(hwnd, w, h, title, p))
        if k > 0:
            # the guest's GL window: PrintWindow returns blank for GL content,
            # so raise this test's own window above everything (topmost, not
            # activated) and grab its screen rectangle
            results.append(_grab_screen(hwnd, p.with_name(p.stem + "-screen" + p.suffix)))
    info = "WINDOWS[" + ",".join(_seen[:12]) + "] "
    _seen.clear()
    return info + " | ".join(results)

def _grab(hwnd, w, h, title, path):
    user32, gdi32 = ctypes.windll.user32, ctypes.windll.gdi32
    hdc = user32.GetWindowDC(hwnd)
    mdc = gdi32.CreateCompatibleDC(hdc)
    bmp = gdi32.CreateCompatibleBitmap(hdc, w, h)
    gdi32.SelectObject(mdc, bmp)
    ok = user32.PrintWindow(hwnd, mdc, 2)
    class BIH(ctypes.Structure):
        _fields_ = [("biSize", wintypes.DWORD), ("biWidth", ctypes.c_long), ("biHeight", ctypes.c_long),
                    ("biPlanes", wintypes.WORD), ("biBitCount", wintypes.WORD), ("biCompression", wintypes.DWORD),
                    ("biSizeImage", wintypes.DWORD), ("biXPelsPerMeter", ctypes.c_long), ("biYPelsPerMeter", ctypes.c_long),
                    ("biClrUsed", wintypes.DWORD), ("biClrImportant", wintypes.DWORD)]
    bi = BIH(ctypes.sizeof(BIH), w, -h, 1, 32, 0, 0, 0, 0, 0, 0)
    buf = ctypes.create_string_buffer(w * h * 4)
    gdi32.GetDIBits(mdc, bmp, 0, h, buf, ctypes.byref(bi), 0)
    gdi32.DeleteObject(bmp); gdi32.DeleteDC(mdc); user32.ReleaseDC(hwnd, hdc)
    img = Image.frombuffer("RGB", (w, h), buf, "raw", "BGRX", 0, 1)
    path.parent.mkdir(parents=True, exist_ok=True)
    img.save(path)
    return f"PRINTWINDOW ok={ok} WINDOW={title!r} HANDLE={hwnd} IMAGE={img.size} FILE={path}"

def _grab_screen(hwnd, path):
    from PIL import ImageGrab
    user32 = ctypes.windll.user32
    HWND_TOPMOST = wintypes.HWND(-1)
    # A pending Windows Firewall prompt (left for the user) stays on top in
    # the middle of the screen: place this test's window in the free strip on
    # the right (960x544 guest scaled to 724x411 client) and keep it topmost.
    sw = user32.GetSystemMetrics(0)
    user32.SetWindowPos(hwnd, HWND_TOPMOST, sw - 742, 30, 742, 452, 0x0010)  # NOACTIVATE
    import time; time.sleep(0.4)
    r = wintypes.RECT(); user32.GetWindowRect(hwnd, ctypes.byref(r))
    img = ImageGrab.grab(bbox=(r.left, r.top, r.right, r.bottom), all_screens=True)
    img.save(path)
    return "SCREEN FILE=%s" % path
