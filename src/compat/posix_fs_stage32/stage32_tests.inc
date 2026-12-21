/* Stage 32 tests: POSIX filesystem imports called through Cobalt's own
 * patched slots. Linux errno values are read from the musl cell. */
#include <psp2/io/dirent.h>
typedef int(*T_openat)(int,const char*,int,...);
typedef ssize_t(*T_rw)(int,void*,size_t);
typedef ssize_t(*T_wr)(int,const void*,size_t);
typedef int(*T_fd)(int);
typedef int(*T_fcntl32)(int,int,...);
typedef int64_t(*T_lseek)(int,int64_t,int);
typedef ssize_t(*T_pread)(int,void*,size_t,int64_t);
typedef ssize_t(*T_pwrite)(int,const void*,size_t,int64_t);
typedef int(*T_fstat)(int,vb_musl_stat*);
typedef int(*T_fstatat)(int,const char*,vb_musl_stat*,int);
typedef int(*T_ftrunc)(int,int64_t);
typedef int(*T_pathi)(const char*,int);
typedef int(*T_pathu)(const char*,unsigned);
typedef int(*T_unlinkat)(int,const char*,int);
typedef int(*T_path2)(const char*,const char*);
typedef int(*T_fdu)(int,unsigned);
typedef int(*T_fchown)(int,unsigned,unsigned);
typedef int(*T_utimens)(int,const char*,const vb_musl_ts64*,int);
typedef char*(*T_getcwd)(char*,size_t);
typedef char*(*T_realpath)(const char*,char*);
typedef ssize_t(*T_readlink)(const char*,char*,size_t);
typedef int(*T_statvfs)(const char*,vb_musl_statvfs*);
typedef long(*T_pathconf)(const char*,int);
typedef int(*T_mkstemp)(char*);
typedef char*(*T_mkdtemp)(char*);
typedef vb_musl_DIR*(*T_opendir)(const char*);
typedef vb_musl_DIR*(*T_fdopendir)(int);
typedef vb_musl_dirent*(*T_readdir)(vb_musl_DIR*);
typedef int(*T_readdir_r)(vb_musl_DIR*,vb_musl_dirent*,vb_musl_dirent**);
typedef int(*T_closedir)(vb_musl_DIR*);
typedef int(*T_pipe)(int*);
typedef int(*T_pipe2)(int*,int);

#define S32_DIR "/ux0/data/vitabrowser/cobalt27/tmp/s32"
#define E32 (*vb_musl_errno_location())
static int s32_fail(const char*what,long a,long b){
  logmsg("STAGE32_FAIL %s got=%ld errno=%d expect=%ld",what,a,E32,b);return 0;
}
#define CHECK(cond,what,a,b) do{if(!(cond))return s32_fail(what,(long)(a),(long)(b));}while(0)
/* expects failure (-1) with a given Linux errno */
#define EXPECT_ERR(expr,err,what) do{E32=0;long r_=(long)(expr);if(r_!=-1||E32!=(err))return s32_fail(what,r_,err);}while(0)

static void s32_cleanup(void){
  /* own scratch directory only (created by this test) */
  const char*files[]={"file.bin","renamed.bin","target.bin","sub/x.txt","sub/t.bin"};
  char p[320];
  for(unsigned i=0;i<sizeof(files)/sizeof(files[0]);i++){
    snprintf(p,sizeof(p),"ux0:data/vitabrowser/cobalt27/tmp/s32/%s",files[i]);sceIoRemove(p);
  }
  SceUID d=sceIoDopen("ux0:data/vitabrowser/cobalt27/tmp/s32");
  if(d>=0){
    SceIoDirent e;
    while(memset(&e,0,sizeof(e)),sceIoDread(d,&e)>0){
      if(strncmp(e.d_name,"tmp",3)==0){
        snprintf(p,sizeof(p),"ux0:data/vitabrowser/cobalt27/tmp/s32/%s",e.d_name);
        if(SCE_S_ISDIR(e.d_stat.st_mode))sceIoRmdir(p);else sceIoRemove(p);
      }
    }
    sceIoDclose(d);
  }
  sceIoRmdir("ux0:data/vitabrowser/cobalt27/tmp/s32/sub");
  sceIoRmdir("ux0:data/vitabrowser/cobalt27/tmp/s32");
}

static int stage32_tests(void){
  T_openat op=FN(T_openat,"openat");T_rw rd=FN(T_rw,"read");T_wr wr=FN(T_wr,"write");
  T_fd cl=FN(T_fd,"close");T_fcntl32 fc=FN(T_fcntl32,"fcntl");T_lseek ls=FN(T_lseek,"lseek");
  T_pread pr=FN(T_pread,"pread");T_pwrite pw=FN(T_pwrite,"pwrite");T_fstat fst=FN(T_fstat,"fstat");
  T_fstatat fsa=FN(T_fstatat,"fstatat");T_ftrunc ftr=FN(T_ftrunc,"ftruncate");
  T_fd fsy=FN(T_fd,"fsync"),fds=FN(T_fd,"fdatasync"),dup1=FN(T_fd,"dup"),tty=FN(T_fd,"isatty");
  T_pathi acc=FN(T_pathi,"access");T_pathu mkd=FN(T_pathu,"mkdir"),chm=FN(T_pathu,"chmod");
  T_unlinkat unl=FN(T_unlinkat,"unlinkat");T_path2 ren=FN(T_path2,"rename"),sym=FN(T_path2,"symlink");
  T_fdu fchm=FN(T_fdu,"fchmod");T_fchown fcho=FN(T_fchown,"fchown");T_utimens utn=FN(T_utimens,"utimensat");
  T_getcwd gcw=FN(T_getcwd,"getcwd");T_realpath rp=FN(T_realpath,"realpath");T_readlink rl=FN(T_readlink,"readlink");
  T_statvfs svf=FN(T_statvfs,"statvfs");T_pathconf pc=FN(T_pathconf,"pathconf");
  T_mkstemp mks=FN(T_mkstemp,"mkstemp");T_mkdtemp mkdt=FN(T_mkdtemp,"mkdtemp");
  T_opendir od=FN(T_opendir,"opendir");T_fdopendir fod=FN(T_fdopendir,"fdopendir");
  T_readdir rdd=FN(T_readdir,"readdir");T_readdir_r rdr=FN(T_readdir_r,"readdir_r");T_closedir cd=FN(T_closedir,"closedir");
  T_pipe pp=FN(T_pipe,"pipe");T_pipe2 pp2=FN(T_pipe2,"pipe2");
  vb_musl_stat st;
  s32_cleanup();
  int open0=vb_fs_open_count();

  /* 1. /dev/urandom exactly as constructor 1 opens it */
  int u=op(VB_AT_FDCWD,"/dev/urandom",VB_O_RDONLY|VB_O_CLOEXEC);
  CHECK(vb_fs_is_fd(u),"urandom_open",u,VB_FS_FD_BASE);
  uint8_t r1[64],r2[64];memset(r1,0,64);memset(r2,0,64);
  CHECK(rd(u,r1,64)==64&&rd(u,r2,64)==64,"urandom_read",0,64);
  int nz=0;for(int i=0;i<64;i++)nz|=r1[i];
  CHECK(nz&&memcmp(r1,r2,64)!=0,"urandom_distinct",nz,1);
  CHECK(fc(u,VB_MUSL_F_GETFD)==VB_MUSL_FD_CLOEXEC,"urandom_cloexec",fc(u,VB_MUSL_F_GETFD),1);
  CHECK(fc(u,VB_MUSL_F_GETFL)==(VB_O_RDONLY|VB_O_LARGEFILE),"urandom_getfl",fc(u,VB_MUSL_F_GETFL),VB_O_LARGEFILE);
  CHECK(fst(u,&st)==0&&(st.st_mode&VB_S_IFMT)==VB_S_IFCHR&&st.st_rdev==0x109,"urandom_fstat",st.st_rdev,0x109);
  EXPECT_ERR(wr(u,r1,4),9,"urandom_write_rdonly");
  CHECK(cl(u)==0,"urandom_close",-1,0);
  EXPECT_ERR(cl(u),9,"urandom_double_close");
  EXPECT_ERR(rd(u,r1,4),9,"read_closed");
  int nul=op(VB_AT_FDCWD,"/dev/null",VB_O_RDWR);
  CHECK(nul>=0&&wr(nul,"abc",3)==3&&rd(nul,r1,8)==0&&cl(nul)==0,"dev_null",nul,0);
  logmsg("S32_URANDOM fd=0x%x bytes=%02x%02x%02x%02x... cloexec=1 rdev=1:9",u,r1[0],r1[1],r1[2],r1[3]);

  /* 2. directories and regular files */
  int m=mkd(S32_DIR,0700);
  CHECK(m==0,"mkdir",m,0);
  EXPECT_ERR(mkd(S32_DIR,0700),17,"mkdir_exists");
  CHECK(mkd(S32_DIR "/sub",0700)==0,"mkdir_sub",-1,0);
  int f=op(VB_AT_FDCWD,S32_DIR "/file.bin",VB_O_RDWR|VB_O_CREAT|VB_O_TRUNC|VB_O_CLOEXEC,0644);
  {extern int vb_fs_open_diag[4] __attribute__((weak));extern volatile unsigned vb_fs_open_retries __attribute__((weak));
   if(&vb_fs_open_retries&&(!vb_fs_is_fd(f)||vb_fs_open_retries))logmsg("S32_CREATE f=%d errno=%d retries=%u sce=0x%x,0x%x,0x%x flags_mode=0x%x",f,f<0?E32:0,
     vb_fs_open_retries,(unsigned)vb_fs_open_diag[0],(unsigned)vb_fs_open_diag[1],(unsigned)vb_fs_open_diag[2],(unsigned)vb_fs_open_diag[3]);}
  CHECK(vb_fs_is_fd(f),"create",f,0);
  static uint8_t buf[1000],back[1000];
  for(int i=0;i<1000;i++)buf[i]=(uint8_t)(i*7+3);
  CHECK(wr(f,buf,1000)==1000,"write1000",-1,1000);
  CHECK(ls(f,0,1)==1000,"lseek_cur",ls(f,0,1),1000);
  CHECK(pr(f,back,50,100)==50&&memcmp(back,buf+100,50)==0,"pread",-1,50);
  CHECK(ls(f,0,1)==1000,"pread_keeps_offset",ls(f,0,1),1000);
  CHECK(pw(f,"HDR",3,0)==3&&ls(f,0,1)==1000,"pwrite",ls(f,0,1),1000);
  CHECK(fst(f,&st)==0&&(st.st_mode&VB_S_IFMT)==VB_S_IFREG&&st.st_size==1000&&st.st_blocks==2,"fstat_file",st.st_size,1000);
  int64_t mt=st.st_mtim.tv_sec;
  CHECK(st.mtim32[0]==(int32_t)mt&&st.st_ino!=0&&st.st_nlink==1,"fstat_times",st.mtim32[0],mt);
  CHECK(fsy(f)==0&&fds(f)==0,"fsync",-1,0);
  int f2=dup1(f);
  CHECK(vb_fs_is_fd(f2)&&f2!=f,"dup",f2,0);
  CHECK(ls(f,10,0)==10&&ls(f2,0,1)==10,"dup_shares_offset",ls(f2,0,1),10);
  CHECK(fc(f2,VB_MUSL_F_GETFD)==0&&fc(f,VB_MUSL_F_GETFD)==1,"dup_cloexec_per_fd",fc(f2,VB_MUSL_F_GETFD),0);
  CHECK(rd(f2,back,5)==5&&memcmp(back,buf+10,5)==0&&ls(f,0,1)==15,"dup_read",ls(f,0,1),15);
  CHECK(ls(f,0,0)==0&&rd(f,back,3)==3&&memcmp(back,"HDR",3)==0,"pwrite_visible",back[0],'H');
  int tr=ftr(f,500);
  {extern int vb_fs_trunc_diag[4];logmsg("S32_FTRUNCATE rc=%d errno=%d diag=0x%x,%d,0x%x,0x%x",tr,tr?E32:0,
    vb_fs_trunc_diag[0],vb_fs_trunc_diag[1],vb_fs_trunc_diag[2],vb_fs_trunc_diag[3]);}
  CHECK(tr==0,"ftruncate",tr,0);
  CHECK(fst(f,&st)==0&&st.st_size==500,"ftruncate_size",st.st_size,500);
  CHECK(ls(f,0,2)==500,"lseek_end",ls(f,0,2),500);
  EXPECT_ERR(ls(f,0,7),22,"lseek_bad_whence");
  CHECK(tty(f)==0&&E32==25,"isatty",E32,25);
  CHECK(cl(f2)==0,"close_dup",-1,0);

  /* 3. error paths with Linux numbering */
  EXPECT_ERR(op(VB_AT_FDCWD,S32_DIR "/file.bin",VB_O_RDWR|VB_O_CREAT|VB_O_EXCL,0644),17,"excl_exists");
  { /* O_TRUNC on an existing, non-empty file */
    int t1=op(VB_AT_FDCWD,S32_DIR "/sub/t.bin",VB_O_WRONLY|VB_O_CREAT,0644);
    CHECK(t1>=0&&wr(t1,"0123456789",10)==10&&cl(t1)==0,"trunc_prep",t1,0);
    int t2=op(VB_AT_FDCWD,S32_DIR "/sub/t.bin",VB_O_RDWR|VB_O_TRUNC);
    CHECK(t2>=0&&fst(t2,&st)==0&&st.st_size==0,"o_trunc_existing",st.st_size,0);
    CHECK(wr(t2,"ab",2)==2&&fst(t2,&st)==0&&st.st_size==2&&cl(t2)==0,"o_trunc_write",st.st_size,2);
    CHECK(unl(VB_AT_FDCWD,S32_DIR "/sub/t.bin",0)==0,"trunc_cleanup",-1,0);
  }
  EXPECT_ERR(op(VB_AT_FDCWD,S32_DIR "/missing",VB_O_RDONLY),2,"enoent");
  EXPECT_ERR(op(VB_AT_FDCWD,S32_DIR "/file.bin",VB_O_RDONLY|VB_O_DIRECTORY),20,"enotdir");
  EXPECT_ERR(op(VB_AT_FDCWD,S32_DIR,VB_O_WRONLY),21,"eisdir");
  EXPECT_ERR(op(VB_AT_FDCWD,"/app0/eboot.bin",VB_O_RDWR),30,"erofs");
  EXPECT_ERR(op(VB_AT_FDCWD,"/proc/self/maps",VB_O_RDONLY),2,"no_procfs");
  EXPECT_ERR(op(VB_AT_FDCWD,S32_DIR "/x",VB_O_RDWR|VB_O_TMPFILE,0600),95,"tmpfile");
  EXPECT_ERR(rl("/proc/self/exe",(char*)back,64),2,"readlink_proc");
  EXPECT_ERR(rl(S32_DIR "/file.bin",(char*)back,64),22,"readlink_regular");
  EXPECT_ERR(sym(S32_DIR "/file.bin",S32_DIR "/link"),1,"symlink");
  EXPECT_ERR(acc("/app0/eboot.bin",2),30,"access_w_app0");
  EXPECT_ERR(acc(S32_DIR "/missing",0),2,"access_enoent");
  CHECK(acc(S32_DIR "/file.bin",4|2)==0&&acc("/app0/eboot.bin",4)==0,"access_ok",-1,0);

  /* 4. relative lookups, fstatat, read-only device */
  int dfd=op(VB_AT_FDCWD,S32_DIR,VB_O_RDONLY|VB_O_DIRECTORY|VB_O_CLOEXEC);
  CHECK(vb_fs_is_fd(dfd),"open_dir",dfd,0);
  CHECK(fsa(dfd,"file.bin",&st,0)==0&&st.st_size==500,"fstatat_rel",st.st_size,500);
  CHECK(fsa(dfd,"",&st,VB_AT_EMPTY_PATH)==0&&(st.st_mode&VB_S_IFMT)==VB_S_IFDIR,"fstatat_empty",st.st_mode,VB_S_IFDIR);
  CHECK(fsa(VB_AT_FDCWD,"eboot.bin",&st,0)==0&&st.st_size>0&&!(st.st_mode&0222),"cwd_app0_ro",st.st_mode,0444);
  EXPECT_ERR(fsa(f,"x",&st,0),20,"fstatat_notdir");
  EXPECT_ERR(rd(dfd,back,1),21,"read_dir");
  CHECK(fsa(VB_AT_FDCWD,"/",&st,0)==0&&(st.st_mode&VB_S_IFMT)==VB_S_IFDIR,"stat_root",st.st_mode,0);
  int fx=op(VB_AT_FDCWD,"/app0/fd-fixture.txt",VB_O_RDONLY);
  CHECK(fx>=0&&fst(fx,&st)==0&&st.st_size>0,"app0_fixture",fx,0);
  int64_t fsz=st.st_size;ssize_t got=0,n;
  while((n=rd(fx,back,sizeof(back)))>0)got+=n;
  CHECK(n==0&&got==fsz&&cl(fx)==0,"app0_fixture_read",got,fsz);

  /* 5. readdir, readdir_r and fdopendir */
  int fsub=op(VB_AT_FDCWD,S32_DIR "/sub/x.txt",VB_O_WRONLY|VB_O_CREAT,0644);
  CHECK(fsub>=0&&wr(fsub,"x",1)==1&&cl(fsub)==0,"sub_file",fsub,0);
  vb_musl_DIR*dir=od(S32_DIR);
  CHECK(dir!=NULL,"opendir",0,1);
  int dot=0,dotdot=0,file=0,sub=0,other=0;vb_musl_dirent*e;
  E32=0;
  while((e=rdd(dir))!=NULL){
    if(!strcmp(e->d_name,"."))dot++;else if(!strcmp(e->d_name,".."))dotdot++;
    else if(!strcmp(e->d_name,"file.bin")&&e->d_type==8)file++;
    else if(!strcmp(e->d_name,"sub")&&e->d_type==4)sub++;
    else other++;
  }
  CHECK(E32==0&&dot==1&&dotdot==1&&file==1&&sub==1&&other==0,"readdir",file*10+sub,11);
  CHECK(cd(dir)==0,"closedir",-1,0);
  vb_musl_DIR*dir2=fod(dfd); /* takes ownership of dfd */
  CHECK(dir2!=NULL,"fdopendir",0,1);
  vb_musl_dirent ent,*res=NULL;int count=0,rr;
  while((rr=rdr(dir2,&ent,&res))==0&&res){CHECK(res==&ent,"readdir_r_ptr",0,1);count++;}
  CHECK(rr==0&&count==4,"readdir_r",count,4);
  CHECK(cd(dir2)==0,"closedir2",-1,0);
  EXPECT_ERR(cl(dfd),9,"fdopendir_owned");
  vb_musl_DIR*dd=od("/dev");int devn=0;
  while(dd&&(e=rdd(dd))!=NULL)devn++;
  CHECK(dd&&devn==6&&cd(dd)==0,"opendir_dev",devn,6);
  EXPECT_ERR(od(S32_DIR "/file.bin")==NULL?-1:0,20,"opendir_file");

  /* 6. metadata */
  CHECK(chm(S32_DIR "/file.bin",0600)==0&&fchm(f,0600)==0&&fcho(f,0,0)==0,"chmod_fat",-1,0);
  EXPECT_ERR(chm("/app0/eboot.bin",0600),30,"chmod_app0");
  vb_musl_ts64 tv[2];memset(tv,0,sizeof(tv));
  tv[0].tv_nsec=VB_UTIME_OMIT;tv[1].tv_sec=1700000000;tv[1].tv_nsec=0;
  int ut=utn(VB_AT_FDCWD,S32_DIR "/file.bin",tv,0);
  int64_t newmt=-1;if(fsa(VB_AT_FDCWD,S32_DIR "/file.bin",&st,0)==0)newmt=st.st_mtim.tv_sec;
  int ute=E32;(void)ute;
  logmsg("S32_UTIMENSAT rc=%d errno=%d mtime_before=%lld after=%lld",ut,ut?E32:0,(long long)mt,(long long)newmt);
  /* Stored (physical Vita expected) or explicit EIO when the device drops it
   * (Vita3K); never success with the old time. */
  CHECK((ut==0&&newmt>=1699999998&&newmt<=1700000002)||(ut==-1&&E32==5&&(newmt<1699999998||newmt>1700000002)),"utimensat",newmt,1700000000);
  logmsg("S32_UTIMENSAT_RESULT %s",ut==0?"stored":"device_dropped_time_EIO");
  CHECK(cl(f)==0,"close_file",-1,0);

  /* 7. cwd, realpath, statvfs, pathconf */
  char cw[64];
  CHECK(gcw(cw,sizeof(cw))==cw&&!strcmp(cw,"/app0"),"getcwd",0,0);
  EXPECT_ERR(gcw(cw,3)==NULL?-1:0,34,"getcwd_erange");
  char*cwa=gcw(NULL,0);
  CHECK(cwa&&!strcmp(cwa,"/app0"),"getcwd_alloc",0,0);
  vb_m_free(cwa);
  char rpb[1024];
  CHECK(rp(S32_DIR "/sub/.././/file.bin",rpb)==rpb&&!strcmp(rpb,S32_DIR "/file.bin"),"realpath",0,0);
  CHECK(rp("ux0:data/vitabrowser/cobalt27/tmp/s32",rpb)==rpb&&!strcmp(rpb,S32_DIR),"realpath_device_form",0,0);
  EXPECT_ERR(rp(S32_DIR "/nope",rpb)==NULL?-1:0,2,"realpath_enoent");
  vb_musl_statvfs sv;memset(&sv,0,sizeof(sv));
  int svr=svf("/ux0/data",&sv);
  logmsg("S32_STATVFS rc=%d bsize=%u blocks=%llu bavail=%llu namemax=%u flag=%u",svr,sv.f_bsize,
    (unsigned long long)sv.f_blocks,(unsigned long long)sv.f_bavail,sv.f_namemax,sv.f_flag);
  CHECK(svr==0&&sv.f_bsize>0&&sv.f_blocks>0&&sv.f_bavail>0&&sv.f_bavail<=sv.f_blocks&&sv.f_namemax==255&&sv.f_flag==0,"statvfs",svr,0);
  CHECK(svf("/app0",&sv)==0&&sv.f_flag==1,"statvfs_app0_ro",sv.f_flag,1);
  CHECK(pc(S32_DIR,3)==255&&pc(S32_DIR,4)==1024,"pathconf",pc(S32_DIR,3),255);
  E32=0;CHECK(pc(S32_DIR,1)==-1&&E32==0,"pathconf_nolimit",E32,0);

  /* 8. rename (with replacement), mkstemp, mkdtemp, unlinkat */
  int tg=op(VB_AT_FDCWD,S32_DIR "/target.bin",VB_O_WRONLY|VB_O_CREAT,0644);
  CHECK(tg>=0&&wr(tg,"old",3)==3&&cl(tg)==0,"target",tg,0);
  CHECK(ren(S32_DIR "/file.bin",S32_DIR "/target.bin")==0,"rename_replace",-1,0);
  CHECK(fsa(VB_AT_FDCWD,S32_DIR "/target.bin",&st,0)==0&&st.st_size==500,"rename_result",st.st_size,500);
  EXPECT_ERR(fsa(VB_AT_FDCWD,S32_DIR "/file.bin",&st,0),2,"rename_source_gone");
  CHECK(ren(S32_DIR "/target.bin",S32_DIR "/renamed.bin")==0,"rename",-1,0);
  EXPECT_ERR(ren(S32_DIR "/renamed.bin","/app0/x"),30,"rename_erofs");
  char tmpl[]=S32_DIR "/tmpXXXXXX";
  int ts=mks(tmpl);
  CHECK(ts>=0&&strcmp(tmpl+strlen(tmpl)-6,"XXXXXX")!=0,"mkstemp",ts,0);
  CHECK(wr(ts,"t",1)==1&&cl(ts)==0&&unl(VB_AT_FDCWD,tmpl,0)==0,"mkstemp_use",-1,0);
  char dtmpl[]=S32_DIR "/tmpXXXXXX";
  CHECK(mkdt(dtmpl)==dtmpl&&fsa(VB_AT_FDCWD,dtmpl,&st,0)==0&&(st.st_mode&VB_S_IFMT)==VB_S_IFDIR,"mkdtemp",0,0);
  CHECK(unl(VB_AT_FDCWD,dtmpl,VB_AT_REMOVEDIR)==0,"rmdir_tmp",-1,0);
  char bad[]="/ux0/data/x";EXPECT_ERR(mks(bad),22,"mkstemp_einval");
  EXPECT_ERR(unl(VB_AT_FDCWD,S32_DIR "/sub",VB_AT_REMOVEDIR),39,"rmdir_notempty");
  EXPECT_ERR(unl(VB_AT_FDCWD,S32_DIR "/sub",0),21,"unlink_dir");
  EXPECT_ERR(unl(VB_AT_FDCWD,S32_DIR "/renamed.bin",VB_AT_REMOVEDIR),20,"rmdir_file");
  CHECK(unl(VB_AT_FDCWD,S32_DIR "/sub/x.txt",0)==0&&unl(VB_AT_FDCWD,S32_DIR "/sub",VB_AT_REMOVEDIR)==0,"unlink_sub",-1,0);
  CHECK(unl(VB_AT_FDCWD,S32_DIR "/renamed.bin",0)==0,"unlink",-1,0);
  EXPECT_ERR(unl(VB_AT_FDCWD,S32_DIR "/renamed.bin",0),2,"unlink_enoent");
  CHECK(unl(VB_AT_FDCWD,S32_DIR,VB_AT_REMOVEDIR)==0,"rmdir_s32",-1,0);

  /* 9. pipes (one-way loopback stream) */
  int pf[2]={-1,-1};
  CHECK(pp(pf)==0,"pipe",-1,0);
  CHECK(wr(pf[1],"pipe!",5)==5&&rd(pf[0],back,5)==5&&memcmp(back,"pipe!",5)==0,"pipe_rw",0,5);
  EXPECT_ERR(wr(pf[0],"x",1),9,"pipe_write_read_end");
  EXPECT_ERR(rd(pf[1],back,1),9,"pipe_read_write_end");
  CHECK(cl(pf[1])==0&&rd(pf[0],back,5)==0&&cl(pf[0])==0,"pipe_eof",0,0);
  int pn[2]={-1,-1};
  CHECK(pp2(pn,VB_O_NONBLOCK|VB_O_CLOEXEC)==0,"pipe2",-1,0);
  EXPECT_ERR(rd(pn[0],back,1),11,"pipe2_eagain");
  CHECK(cl(pn[0])==0&&cl(pn[1])==0,"pipe2_close",-1,0);
  EXPECT_ERR(pp2(pn,0x40),22,"pipe2_flags");

  /* 10. Starboard paths in the POSIX namespace */
  vb_sb_set_posix_paths(1);
  char sp[128];
  T_getpath gp=FN(T_getpath,"SbSystemGetPath");
  CHECK(gp(0,sp,sizeof(sp))&&!strcmp(sp,"/app0/content"),"sb_content",0,0);
  CHECK(gp(1,sp,sizeof(sp))&&!strcmp(sp,"/ux0/data/vitabrowser/cobalt27/cache"),"sb_cache",0,0);
  CHECK(fsa(VB_AT_FDCWD,sp,&st,0)==0&&(st.st_mode&VB_S_IFMT)==VB_S_IFDIR,"sb_cache_stat",0,0);
  int open1=vb_fs_open_count();
  CHECK(open1==open0,"no_leaked_fds",open1,open0);
  logmsg("S32_SUMMARY fs_fds_open=%d stat=152B dirent=280B statvfs=96B",open1);
  return 1;
}
