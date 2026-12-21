import sys,array
d=open(sys.argv[1],'rb').read()
targets=[int(x,16) for x in sys.argv[2:]]
n=len(d)//4;a=array.array('I',d[:n*4])
def hw(v):fo=v-0x10000;return d[fo]|d[fo+1]<<8
for t in targets:
  for i in range(0x73ef80//4-0x4000,min(0x3d98b78//4,n)):
    w=a[i];A=(t-4-w)&0xffffffff
    if A&1 or A<0x73ef80 or A>0x3d98b78:continue
    h=hw(A)
    if h&0xfff8!=0x4478:continue
    rd=h&7;L=i*4+0x10000;ok=None
    for back in range(2,300,2):
      B=A-back;x=hw(B)
      if x&0xff00==(0x4800|rd<<8) and ((B+4)&~3)+(x&0xff)*4==L:ok=('t16',B);break
      if back>=4:
        x1=hw(B);x2=hw(B+2)
        if x1==0xf8df and (x2>>12)==rd and ((B+4)&~3)+(x2&0xfff)==L:ok=('t32',B);break
    if ok:print(hex(t),'ldr@',hex(ok[1]),'add@',hex(A),'rd',rd)
