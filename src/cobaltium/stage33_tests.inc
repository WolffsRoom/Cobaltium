#define VB_ICU_CRC32 0x04232d13u /* host zlib.crc32 of cobalt_content/icudtl.dat (CRX 7.20.2) */
/* Stage 33 tests: VM arena through Cobalt's own mmap/mprotect/munmap/madvise
 * slots, in the order PartitionAlloc uses them. */
typedef void*(*T_mmap33)(void*,size_t,int,int,int,int64_t);
typedef int(*T_mprot33)(void*,size_t,int);
typedef int(*T_munmap33)(void*,size_t);
typedef int(*T_madv33)(void*,size_t,int);
#define MF33 ((void*)(intptr_t)-1)
static int s33_zero(const uint8_t*p,size_t n){for(size_t i=0;i<n;i++)if(p[i])return 0;return 1;}

#ifdef VB_EXC_PROBE
static volatile int s33_exc_phase=0;
static void s33_exc(KuKernelExceptionContext*c){
  logmsg("S33_EXC_PROBE fired phase=%d ctx=0x%08x",s33_exc_phase,(unsigned)(uintptr_t)c);
  logmsg("DONE rc=5 exc_probe");sceKernelExitProcess(5);
}
#endif
static int stage33_tests(void){
  T_mmap33 mm=FN(T_mmap33,"mmap");T_mprot33 mp=FN(T_mprot33,"mprotect");
  T_munmap33 mu=FN(T_munmap33,"munmap");T_madv33 ma=FN(T_madv33,"madvise");
  T_openat op=FN(T_openat,"openat");T_rw rd=FN(T_rw,"read");T_fd cl=FN(T_fd,"close");
  vb_vm33_stats s0,s1;vb_vm33_get_stats(&s0);
  const int ANON=VB_MAP_PRIVATE|VB_MAP_ANONYMOUS;

  /* 1. the exact request of constructor 1: 2 MiB PROT_NONE at a random hint */
  uint8_t*sp=(uint8_t*)mm((void*)0x2ba00000,0x200000,VB_PROT_NONE,ANON,-1,0);
  CHECK(sp!=MF33&&vb_vm33_contains(sp,0x200000),"reserve_2m",(long)(uintptr_t)sp,0);
  CHECK(((uintptr_t)sp&0x1FFFFF)==0,"reserve_2m_aligned",(long)((uintptr_t)sp&0x1FFFFF),0);
  /* the hint itself (now inside the arena and free) is honoured */
  uint8_t*hinted=(uint8_t*)mm(sp+0x200000,0x10000,VB_PROT_NONE,ANON,-1,0);
  CHECK(hinted==sp+0x200000,"hint_honoured",(long)(uintptr_t)hinted,(long)(uintptr_t)(sp+0x200000));
  CHECK(mu(hinted,0x10000)==0,"hint_unmap",-1,0);

  /* 2. commit, use, decommit (PartitionAlloc order) */
  CHECK(mp(sp,0x10000,VB_PROT_READ|VB_PROT_WRITE)==0,"commit_64k",-1,0);
  CHECK(s33_zero(sp,0x10000),"commit_zero",0,1);
  memset(sp,0x5A,0x10000);
  CHECK(sp[0]==0x5A&&sp[0xFFFF]==0x5A,"commit_rw",sp[0],0x5A);
  CHECK(mp(sp,0x10000,VB_PROT_NONE)==0,"decommit_none",-1,0);
  CHECK(ma(sp,0x10000,4)==0,"madvise_dontneed_on_none",-1,0);
  CHECK(mp(sp,0x10000,VB_PROT_READ|VB_PROT_WRITE)==0&&s33_zero(sp,0x10000),"recommit_zero",sp[0],0);
  sp[100]=7;
  CHECK(ma(sp,0x1000,VB_MADV_FREE)==0&&sp[100]==0,"madv_free",sp[100],0);

  /* 3. read-only and back */
  sp[0x2000]=0x33;
  CHECK(mp(sp+0x2000,0x1000,VB_PROT_READ)==0&&sp[0x2000]==0x33,"read_only",sp[0x2000],0x33);
  CHECK(mp(sp+0x2000,0x1000,VB_PROT_READ|VB_PROT_WRITE)==0,"rw_again",-1,0);

  /* 4. W^X and JIT-style execute */
#if VB_JIT_RWX
  /* stage 35: V8 JIT pages are RWX: write, flush, execute, rewrite, execute */
  {uint16_t*j=(uint16_t*)(sp+0x4000);
   CHECK(mp(sp+0x4000,0x1000,VB_PROT_READ|VB_PROT_WRITE|VB_PROT_EXEC)==0,"rwx_jit_page",-1,0);
   j[0]=0x2007;j[1]=0x4770;kuKernelFlushCaches(j,4); /* movs r0,#7 ; bx lr */
   int r1=((int(*)(void))(uintptr_t)((uintptr_t)j|1))();
   j[0]=0x2009;kuKernelFlushCaches(j,4);
   int r2=((int(*)(void))(uintptr_t)((uintptr_t)j|1))();
   CHECK(r1==7&&r2==9,"rwx_rewrite_exec",r1*16+r2,0x79);
   CHECK(mp(sp+0x4000,0x1000,VB_PROT_READ|VB_PROT_WRITE)==0,"rwx_to_rw",-1,0);}
#else
  EXPECT_ERR(mp(sp,0x1000,VB_PROT_READ|VB_PROT_WRITE|VB_PROT_EXEC),13,"wx_refused");
  EXPECT_ERR(mm(NULL,0x1000,VB_PROT_WRITE|VB_PROT_EXEC,ANON,-1,0)==MF33?-1:0,13,"wx_mmap_refused");
#endif
  uint16_t*code=(uint16_t*)(sp+0x3000);
  code[0]=0x202a;code[1]=0x4770; /* movs r0,#42 ; bx lr (Thumb) */
  CHECK(mp(sp+0x3000,0x1000,VB_PROT_READ|VB_PROT_EXEC)==0,"rx",-1,0);
  int jit=((int(*)(void))(uintptr_t)((uintptr_t)code|1))();
  CHECK(jit==42,"exec_generated_code",jit,42);
  vb_vm33_get_stats(&s1);
  CHECK(s1.exec_pages==1,"exec_pages",s1.exec_pages,1);
  CHECK(mp(sp+0x3000,0x1000,VB_PROT_READ|VB_PROT_WRITE)==0,"rx_to_rw",-1,0);

  /* 5. partial munmap in the middle, MAP_FIXED into the hole */
  CHECK(mu(sp+0x80000,0x100000)==0,"partial_munmap",-1,0);
  EXPECT_ERR(mp(sp+0x80000,0x1000,VB_PROT_READ),12,"mprotect_unmapped");
  CHECK(mp(sp+0x180000,0x1000,VB_PROT_READ|VB_PROT_WRITE)==0,"tail_still_mapped",-1,0);
  uint8_t*fx=(uint8_t*)mm(sp+0x80000,0x20000,VB_PROT_READ|VB_PROT_WRITE,ANON|VB_MAP_FIXED,-1,0);
  CHECK(fx==sp+0x80000&&s33_zero(fx,0x20000),"map_fixed_hole",(long)(uintptr_t)fx,0);
  fx[0]=1;
  uint8_t*fr=(uint8_t*)mm(sp+0x80000,0x1000,VB_PROT_READ|VB_PROT_WRITE,ANON|VB_MAP_FIXED,-1,0);
  CHECK(fr==sp+0x80000&&fr[0]==0,"map_fixed_replaces",fr[0],0);
  EXPECT_ERR(mm(sp+0x80000,0x1000,VB_PROT_READ,ANON|VB_MAP_FIXED_NOREPLACE,-1,0)==MF33?-1:0,17,"fixed_noreplace");
  EXPECT_ERR(mm(sp+1,0x1000,VB_PROT_READ,ANON|VB_MAP_FIXED,-1,0)==MF33?-1:0,22,"fixed_unaligned");

  /* 6. PartitionAlloc's trimming path: map size+alignment, cut both ends */
  uint8_t*big=(uint8_t*)mm(NULL,0x400000,VB_PROT_NONE,ANON,-1,0);
  CHECK(big!=MF33,"overmap",-1,0);
  uintptr_t al=((uintptr_t)big+0x1FFFFF)&~(uintptr_t)0x1FFFFF;
  size_t pre=al-(uintptr_t)big,post=0x400000-pre-0x200000;
  CHECK((pre==0||mu(big,pre)==0)&&(post==0||mu((void*)(al+0x200000),post)==0),"trim_ends",(long)pre,0);
  CHECK(mp((void*)al,0x200000,VB_PROT_READ|VB_PROT_WRITE)==0,"trimmed_commit",-1,0);
  CHECK(mu((void*)al,0x200000)==0,"trimmed_unmap",-1,0);

  /* 7. limits and argument errors */
  EXPECT_ERR(mm(NULL,0x40000000,VB_PROT_NONE,ANON,-1,0)==MF33?-1:0,12,"over_budget");
  EXPECT_ERR(mm(NULL,0,VB_PROT_READ,ANON,-1,0)==MF33?-1:0,22,"zero_len");
  EXPECT_ERR(mm(NULL,0x1000,VB_PROT_READ,VB_MAP_ANONYMOUS,-1,0)==MF33?-1:0,22,"no_private_shared");
  EXPECT_ERR(mm(NULL,0x1000,VB_PROT_READ,VB_MAP_SHARED|VB_MAP_ANONYMOUS,-1,0)==MF33?-1:0,95,"shared_anon");
  EXPECT_ERR(mu(sp+1,0x1000),22,"munmap_unaligned");
  EXPECT_ERR(mu(sp,0),22,"munmap_zero");
  CHECK(mu(sp+0x200000*4,0x1000)==0||!vb_vm33_contains(sp+0x200000*4,0x1000),"munmap_free_range",-1,0);
  int stackv=0;
  CHECK(mu((void*)(((uintptr_t)&stackv)&~4095u),0)==-1,"munmap_stack_zero",-1,-1);

  /* 8. private file mapping (ICU-style): contents equal read() */
  int fd=op(VB_AT_FDCWD,"/app0/fd-fixture.txt",VB_O_RDONLY|VB_O_CLOEXEC);
  CHECK(fd>=0,"file_open",fd,0);
  char rb[128];memset(rb,0,sizeof(rb));
  ssize_t fn=rd(fd,rb,sizeof(rb));
  uint8_t*fm=(uint8_t*)mm(NULL,(size_t)fn,VB_PROT_READ,VB_MAP_SHARED,fd,0);
  CHECK(fm!=MF33&&fn>0&&memcmp(fm,rb,(size_t)fn)==0,"file_map",(long)fn,0);
  CHECK(s33_zero(fm+fn,4096-(size_t)fn),"file_map_tail_zero",0,1);
  EXPECT_ERR(mm(NULL,4096,VB_PROT_READ,VB_MAP_PRIVATE,fd,1)==MF33?-1:0,22,"file_map_offset");
  EXPECT_ERR(mm(NULL,4096,VB_PROT_READ|VB_PROT_WRITE,VB_MAP_SHARED,fd,0)==MF33?-1:0,95,"file_map_shared_write");
  EXPECT_ERR(mm(NULL,4096,VB_PROT_READ,VB_MAP_PRIVATE,0x1234,0)==MF33?-1:0,9,"file_map_badfd");
  CHECK(mu(fm,(size_t)fn)==0&&cl(fd)==0,"file_unmap",-1,0);


  /* 8b. the real ICU data file, exactly as constructor 7 maps it */
  {T_pread prd=FN(T_pread,"pread");
   int ifd=op(VB_AT_FDCWD,"/app0/content/icudtl.dat",VB_O_RDONLY|VB_O_CLOEXEC);
   CHECK(ifd>=0,"icu_open",ifd,0);
   const size_t IL=0x69e6e0;
   uint8_t*im=(uint8_t*)mm(NULL,IL,VB_PROT_READ,VB_MAP_SHARED,ifd,0);
   CHECK(im!=MF33,"icu_map",(long)(uintptr_t)im,0);
   CHECK(im[2]==0xda&&im[3]==0x27&&memcmp(im+12,"CmnD",4)==0,"icu_header",im[2],0xda);
#ifdef VB_EXC_PROBE
   kuKernelRegisterExceptionHandler(0,s33_exc,NULL,NULL);
   s33_exc_phase=1;
#endif
   uint32_t crc=0xFFFFFFFFu;
   for(size_t i=0;i<IL;i++){crc^=im[i];for(int k=0;k<8;k++)crc=(crc>>1)^(0xEDB88320u&(0u-(crc&1u)));}
   crc=~crc;
#ifdef VB_EXC_PROBE
   s33_exc_phase=2;{volatile uint32_t x=*(volatile uint32_t*)(im+IL-4);(void)x;}
   s33_exc_phase=3;{volatile uint8_t*q=(volatile uint8_t*)(sp+0x10000);q[0]=q[0];}
   s33_exc_phase=4;{int okm=ma(im,IL,0);(void)okm;volatile uint32_t x=*(volatile uint32_t*)im;(void)x;}
   logmsg("S33_EXC_PROBE no_dispatch_phases=1..4");
   kuKernelReleaseExceptionHandler(0);
#endif
   logmsg("S33_ICU map=0x%08x len=%u crc32=0x%08x",(unsigned)(uintptr_t)im,(unsigned)IL,(unsigned)crc);
   CHECK(crc==VB_ICU_CRC32,"icu_crc32",(long)crc,(long)VB_ICU_CRC32);
   static uint8_t ib[4096];
   CHECK(prd(ifd,ib,4096,0x400000)==4096&&memcmp(ib,im+0x400000,4096)==0,"icu_pread_eq",-1,0);
   CHECK(cl(ifd)==0&&mu(im,IL)==0,"icu_unmap",-1,0);}

  /* 9. clean-up and accounting */
  CHECK(mu(sp,0x200000)==0,"unmap_superpage",-1,0);
  vb_vm33_get_stats(&s1);
  logmsg("S33_VM base=0x%08x size=%u aligned_alloc=%d mapped_pages=%u->%u peak=%u largest_free=%u",
    s1.base,s1.size,s1.aligned_alloc,s0.mapped_pages,s1.mapped_pages,s1.peak_mapped_pages,s1.largest_free_pages);
  CHECK(s1.mapped_pages==s0.mapped_pages&&s1.largest_free_pages==s0.largest_free_pages,"no_leak",s1.mapped_pages,s0.mapped_pages);
  return 1;
}
