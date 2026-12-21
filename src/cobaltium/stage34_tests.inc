/* Stage 34 tests: /dev/shm and shared writable mappings, in the order
 * Chromium's PlatformSharedMemoryRegion (POSIX) uses them. */
extern int vb_fs_shm_removed_at_init;
static int stage34_tests(void){
  T_pathi ac=FN(T_pathi,"access");T_mkstemp mks=FN(T_mkstemp,"mkstemp");
  T_ftrunc ftr=FN(T_ftrunc,"ftruncate");T_openat op=FN(T_openat,"openat");
  T_unlinkat ul=FN(T_unlinkat,"unlinkat");T_fd cl=FN(T_fd,"close");
  T_mmap33 mm=FN(T_mmap33,"mmap");T_munmap33 mu=FN(T_munmap33,"munmap");
  T_fstat fst=FN(T_fstat,"fstat");
  vb_vm33_stats s0,s1;vb_vm33_get_stats(&s0);
  uint32_t l0,m0,r0;vb_vm34_shm_stats(&l0,&m0,&r0);
  CHECK(ac("/dev/shm",2|1)==0,"shm_access_wx",-1,0);
  char path[]="/dev/shm/.org.chromium.Chromium.XXXXXX";
  int fd=mks(path);
  CHECK(fd>=0,"shm_mkstemp",fd,0);
  CHECK(ftr(fd,0x10000)==0,"shm_ftruncate",-1,0);
  vb_musl_stat st;memset(&st,0,sizeof(st));
  CHECK(fst(fd,&st)==0&&st.st_size==0x10000,"shm_fstat_size",(long)st.st_size,0x10000);
  int ro=op(VB_AT_FDCWD,path,VB_O_RDONLY|VB_O_CLOEXEC);
  CHECK(ro>=0,"shm_open_readonly",ro,0);
  int ur=ul(VB_AT_FDCWD,path,0); /* may fail while open on a Windows host: only logged */
  uint8_t*w=(uint8_t*)mm(NULL,0x10000,VB_PROT_READ|VB_PROT_WRITE,VB_MAP_SHARED,fd,0);
  CHECK(w!=MF33,"shm_map_rw",-1,0);
  CHECK(s33_zero(w,0x10000),"shm_zero",0,1);
  memcpy(w+100,"shared",7);
  uint8_t*r=(uint8_t*)mm(NULL,0x10000,VB_PROT_READ,VB_MAP_SHARED,ro,0);
  CHECK(r==w&&memcmp(r+100,"shared",7)==0,"shm_second_view_coherent",(long)(uintptr_t)r,(long)(uintptr_t)w);
  CHECK(mu(w,0x10000)==0,"shm_unmap_first_view",-1,0);
  CHECK(memcmp(r+100,"shared",7)==0,"shm_survives_first_unmap",0,0);
  CHECK(mu(r,0x10000)==0,"shm_unmap_last_view",-1,0);
  CHECK(cl(fd)==0&&cl(ro)==0,"shm_close",-1,0);
  if(ur!=0)CHECK(ul(VB_AT_FDCWD,path,0)==0,"shm_unlink_after_close",-1,0);
  /* other shared writable file mappings stay refused (no write-back) */
  int af=op(VB_AT_FDCWD,"/app0/fd-fixture.txt",VB_O_RDONLY|VB_O_CLOEXEC);
  EXPECT_ERR(mm(NULL,4096,VB_PROT_READ|VB_PROT_WRITE,VB_MAP_SHARED,af,0)==MF33?-1:0,95,"nonshm_shared_write");
  cl(af);
  vb_vm33_get_stats(&s1);uint32_t l1,m1,r1;vb_vm34_shm_stats(&l1,&m1,&r1);
  logmsg("S34_SHM removed_at_init=%d unlink_while_open=%d live=%u->%u maps=%u reuses=%u mapped_pages=%u->%u",
    vb_fs_shm_removed_at_init,ur,l0,l1,m1-m0,r1-r0,s0.mapped_pages,s1.mapped_pages);
  CHECK(l1==l0&&s1.mapped_pages==s0.mapped_pages&&m1-m0==1&&r1-r0==1,"shm_no_leak",(long)l1,(long)l0);
  return 1;
}
static int stage34_abi_fixups(void);
