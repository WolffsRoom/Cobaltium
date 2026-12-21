import sys,array
d=open(sys.argv[1],'rb').read()
tg=[int(x,16) for x in sys.argv[2:]]
t0,t1=0x72ef80,0x72ef80+0x3659bf8
for fo in range(t0,t1-4,2):
    h1=d[fo]|d[fo+1]<<8
    if h1&0xf800!=0xf000:continue
    h2=d[fo+2]|d[fo+3]<<8
    if h2&0xd000 not in (0xd000,0xc000,0x9000):continue
    S=(h1>>10)&1;imm10=h1&0x3ff;J1=(h2>>13)&1;J2=(h2>>11)&1;imm11=h2&0x7ff
    I1=1-(J1^S);I2=1-(J2^S)
    off=(S<<24)|(I1<<23)|(I2<<22)|(imm10<<12)|(imm11<<1)
    if S:off-=1<<25
    a=fo+0x10000;t=a+4+off
    if h2&0xd000==0xc000:t&=~3
    for x in tg:
        if t==x:print(hex(a),'->',hex(x),{0xd000:'bl',0xc000:'blx',0x9000:'b.w'}[h2&0xd000])
# also literal pointers (function pointer stored pc-relative): skip
