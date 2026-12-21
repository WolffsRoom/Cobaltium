"""Finds Thumb code that builds a PC-relative pointer to a given string in
libcobalt.so (ldr rN,[pc,#imm] ; ... ; add rN,pc). Usage: str_xref35.py STRING..."""
import sys,struct,pathlib
so=pathlib.Path(__file__).resolve().parents[2]/"libcobalt.so"
d=so.read_bytes()
TEXT0,TEXT1=0x73e000,0x3d9c000
targets={}
for s in sys.argv[1:]:
    i=d.find(s.encode()+b"\0")
    while i>0 and d[i-1]!=0: i=d.find(s.encode()+b"\0",i+1)
    targets[i]=s; print("string",s,hex(i))
h=struct.unpack_from("<%dH"%((TEXT1-TEXT0)//2),d,TEXT0)
for k,v in enumerate(h):
    rt=None
    if (v&0xf800)==0x4800:
        rt=(v>>8)&7; a=TEXT0+2*k; lit=((a+4)&~3)+(v&0xff)*4
    elif v==0xf8df and k+1<len(h):
        rt=h[k+1]>>12; a=TEXT0+2*k; lit=((a+4)&~3)+(h[k+1]&0xfff)
    if rt is not None:
        if lit+4>len(d): continue
        w=struct.unpack_from("<I",d,lit)[0]
        for j in range(1,24):
            if k+j>=len(h): break
            if (rt<8 and h[k+j]==0x4478+rt) or h[k+j]==0x4478+(rt&7)+((rt&8)<<4):
                p=TEXT0+2*(k+j); t=(p+4+w)&0xffffffff
                if t in targets: print(targets[t],"ldr at",hex(a),"add at",hex(p))
                break
