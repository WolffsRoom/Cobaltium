/* Stage 35: does this kernel give a second virtual view of the same pages?
 * kubridge kuKernelMemReserve + kuKernelMemCommit(HAS_BASE) maps pages of an
 * existing memblock at another address (a mirror). Chromium keys shared
 * memory mappings by address (base::SharedMemoryTracker), so two views of
 * one /dev/shm region must not share an address. */
static int vb_mirror_ok=0;
static void stage35_mirror_selftest(void){
  const SceSize SZ=0x10000;
  SceUID b=sceKernelAllocMemBlock("VB_MirrorBase",SCE_KERNEL_MEMBLOCK_TYPE_USER_RW,SZ,NULL);
  void*base=NULL;if(b>=0)sceKernelGetMemBlockBase(b,&base);
  void*view=NULL;SceUID r=-1;int crc=-1;
  if(b>=0)r=kuKernelMemReserve(&view,SZ,SCE_KERNEL_MEMBLOCK_TYPE_USER_RW);
  if(r>=0){
    KuKernelMemCommitOpt o;memset(&o,0,sizeof(o));o.size=sizeof(o);o.attr=KU_KERNEL_MEM_COMMIT_ATTR_HAS_BASE;o.baseBlock=b;o.baseOffset=0;
    crc=kuKernelMemCommit(view,SZ,KU_KERNEL_PROT_READ|KU_KERNEL_PROT_WRITE,&o);
  }
  uint32_t a=0,c=0;
  if(crc>=0&&base&&view&&view!=base){
    volatile uint32_t*pb=(volatile uint32_t*)base,*pv=(volatile uint32_t*)view;
    pb[0]=0x5a17c0deu;a=pv[0];
    pv[0x3ff0/4]=0x0badf00du;c=pb[0x3ff0/4];
    vb_mirror_ok=(a==0x5a17c0deu&&c==0x0badf00du);
  }
  logmsg("STAGE35_MIRROR base_uid=0x%08x base=%p reserve=0x%08x view=%p commit=0x%08x read_via_view=0x%08x read_via_base=0x%08x ok=%d",
         (unsigned)b,base,(unsigned)r,view,(unsigned)crc,a,c,vb_mirror_ok);
  if(r>=0){kuKernelMemDecommit(view,SZ);sceKernelFreeMemBlock(r);}
  if(b>=0)sceKernelFreeMemBlock(b);
}
