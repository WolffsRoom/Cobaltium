/* VitaBrowser (ported from GitHub Vita 16/12): time spent inside vitaGL, per GL entry, on the thread that
   calls it (Chromium's GPU thread). Real numbers come from a real Vita:
   ux0:data/vitabrowser/gltime.log is rewritten every 10 s by the watchdog.
   Wrapped entries are listed in gen_gl_tables35.py (OWN set, vb_own_*). */
#include <vitaGL.h>
#include <stdio.h>
#include <string.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/io/fcntl.h>
enum{T_TEXSUB,T_TEXIMG,T_DRAWA,T_DRAWE,T_CLEAR,T_USEPROG,T_BUFDATA,T_BUFSUB,T_COMPILE,T_LINK,T_READPIX,T_FINISH,T_FLUSH,T_FBTEX,T_DELTEX,T_COPYSUB,T_SWAP,T_BINDFB,T_N};
static const char*const vbg_glt_name[T_N]={"glTexSubImage2D","glTexImage2D","glDrawArrays","glDrawElements","glClear","glUseProgram","glBufferData","glBufferSubData","glCompileShader","glLinkProgram","glReadPixels","glFinish","glFlush","glFramebufferTexture2D","glDeleteTextures","glCopyTexSubImage2D","eglSwapBuffers","glBindFramebuffer"};
volatile unsigned long long vbg_glt_us[T_N];volatile unsigned vbg_glt_n[T_N];volatile unsigned long long vbg_glt_bytes;
volatile unsigned vbg_frames,vbg_frame_us_max;volatile unsigned long long vbg_frame_us_sum,vbg_last_swap;
static inline unsigned long long now(void){return sceKernelGetProcessTimeWide();}
#define T0 unsigned long long t0_=now()
#define T1(k) do{vbg_glt_us[k]+=now()-t0_;vbg_glt_n[k]++;}while(0)
void vbg_glt_add(int k,unsigned long long us){vbg_glt_us[k]+=us;vbg_glt_n[k]++;}
void vbg_glt_frame(void){unsigned long long t=now();if(vbg_last_swap){unsigned d=(unsigned)(t-vbg_last_swap);vbg_frame_us_sum+=d;vbg_frames++;if(d>vbg_frame_us_max)vbg_frame_us_max=d;}vbg_last_swap=t;}
static unsigned bpp(GLenum f,GLenum t){if(t==GL_UNSIGNED_BYTE)return f==GL_RGBA?4:f==GL_RGB?3:f==GL_LUMINANCE_ALPHA?2:1;return 2;}
void vb_own_glTexSubImage2D(GLenum a,GLint l,GLint x,GLint y,GLsizei w,GLsizei h,GLenum f,GLenum t,const void*p){T0;glTexSubImage2D(a,l,x,y,w,h,f,t,p);T1(T_TEXSUB);vbg_glt_bytes+=(unsigned long long)w*h*bpp(f,t);}
void vb_own_glTexImage2D(GLenum a,GLint l,GLint i,GLsizei w,GLsizei h,GLint b,GLenum f,GLenum t,const void*p){T0;glTexImage2D(a,l,i,w,h,b,f,t,p);T1(T_TEXIMG);if(p)vbg_glt_bytes+=(unsigned long long)w*h*bpp(f,t);}
void vb_own_glDrawArrays(GLenum m,GLint f,GLsizei c){T0;glDrawArrays(m,f,c);T1(T_DRAWA);}
void vb_own_glDrawElements(GLenum m,GLsizei c,GLenum t,const void*i){T0;glDrawElements(m,c,t,i);T1(T_DRAWE);}
void vb_own_glClear(GLbitfield b){T0;glClear(b);T1(T_CLEAR);}
void vb_own_glUseProgram(GLuint p){T0;glUseProgram(p);T1(T_USEPROG);}
void vb_own_glBufferData(GLenum a,GLsizeiptr s,const void*d,GLenum u){T0;glBufferData(a,s,d,u);T1(T_BUFDATA);}
void vb_own_glBufferSubData(GLenum a,GLintptr o,GLsizeiptr s,const void*d){T0;glBufferSubData(a,o,s,d);T1(T_BUFSUB);}
void vb_own_glReadPixels(GLint x,GLint y,GLsizei w,GLsizei h,GLenum f,GLenum t,void*p){T0;glReadPixels(x,y,w,h,f,t,p);T1(T_READPIX);}
void vb_own_glFinish(void){T0;glFinish();T1(T_FINISH);}
void vb_own_glFlush(void){T0;glFlush();T1(T_FLUSH);}
void vb_own_glFramebufferTexture2D(GLenum a,GLenum b,GLenum c,GLuint t,GLint l){T0;glFramebufferTexture2D(a,b,c,t,l);T1(T_FBTEX);}
void vb_own_glDeleteTextures(GLsizei n,const GLuint*t){T0;glDeleteTextures(n,t);T1(T_DELTEX);}
void vb_own_glCopyTexSubImage2D(GLenum a,GLint l,GLint xo,GLint yo,GLint x,GLint y,GLsizei w,GLsizei h){T0;glCopyTexSubImage2D(a,l,xo,yo,x,y,w,h);T1(T_COPYSUB);}
void vbg_gltime_dump(void){
  static char b[2048];int n=0;unsigned long long tot=0;
  for(int k=0;k<T_N;k++)tot+=vbg_glt_us[k];
  n+=snprintf(b+n,sizeof b-n,"uptime_ms=%llu gl_total_ms=%llu frames=%u frame_avg_ms=%.1f frame_max_ms=%.1f tex_upload_MiB=%.1f\n",
    now()/1000,tot/1000,vbg_frames,vbg_frames?(double)vbg_frame_us_sum/vbg_frames/1000.0:0.0,vbg_frame_us_max/1000.0,(double)vbg_glt_bytes/1048576.0);
  for(int k=0;k<T_N;k++)if(vbg_glt_n[k])n+=snprintf(b+n,sizeof b-n,"%-24s n=%7u ms=%8llu avg_us=%6llu\n",vbg_glt_name[k],vbg_glt_n[k],vbg_glt_us[k]/1000,vbg_glt_us[k]/vbg_glt_n[k]);
  sceIoRemove("ux0:data/vitabrowser/gltime.log");
  SceUID f=sceIoOpen("ux0:data/vitabrowser/gltime.log",SCE_O_WRONLY|SCE_O_CREAT,0666);if(f>=0){sceIoWrite(f,b,n);sceIoClose(f);}
}
