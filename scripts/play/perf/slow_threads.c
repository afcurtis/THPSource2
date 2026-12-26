/* slow_threads.c: a slow processor for one process, the machine untouched (LD_PRELOAD, built and used by slow_ab.sh). Every SLOW_PERIOD_US the game thread and Mesa's three
 * (GL, driver, submit) get a SIGURG whose handler holds them for SLOW_SHARE percent of the period, from SLOW_AFTER seconds on: held during a load, Mesa crashed once (libgallium 26.0.8 +cdd093,
 * a build without the held swap; not seen again in 14 loads).
 * lavapipe (the graphics chip's part) runs on. The held time counts as processor time in the log's thread numbers. */
#define _GNU_SOURCE
#include <dirent.h>
#include <dlfcn.h>
#include <errno.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>
static long hold_ns, period_ns; static int on; static volatile long long until;
static long long now_ns(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec*1000000000LL+t.tv_nsec;}
int pthread_sigmask(int how,const sigset_t*set,sigset_t*old){
 static int(*real)(int,const sigset_t*,sigset_t*); if(!real) real=dlsym(RTLD_NEXT,"pthread_sigmask");
 sigset_t k; if(set&&on&&how!=SIG_UNBLOCK){k=*set;sigdelset(&k,SIGURG);set=&k;} return real(how,set,old);}
static void hold(int s){(void)s;int e=errno;while(now_ns()<until)__builtin_ia32_pause();errno=e;}
static void*beat(void*u){(void)u;int own=syscall(SYS_gettid),pid=getpid(),t[64],n=0;prctl(PR_SET_NAME,"slow-beat");prctl(PR_SET_TIMERSLACK,1000UL);
 const char*d=getenv("SLOW_AFTER");sleep(d?atoi(d):5);long long next=now_ns();
 for(unsigned i=0;;++i){ if(i%1000==0){DIR*f=opendir("/proc/self/task");struct dirent*e;n=0;while(f&&(e=readdir(f))&&n<64){char p[320],c[32]="";int id=atoi(e->d_name);
   snprintf(p,sizeof p,"/proc/self/task/%s/comm",e->d_name);FILE*g=id?fopen(p,"r"):0;if(g){if(!fgets(c,32,g))c[0]=0;fclose(g);}
   if(id&&id!=own&&(id==pid||strstr(c,":gl0")||strstr(c,":gdrv")||strstr(c,":zfq")))t[n++]=id;} if(f)closedir(f);}
  until=now_ns()+hold_ns; for(int k=0;k<n;++k)syscall(SYS_tgkill,pid,t[k],SIGURG);
  next+=period_ns; long long l=next-now_ns(); if(l>0){struct timespec q={0,l};nanosleep(&q,0);}else next=now_ns();}
 return 0;}
__attribute__((constructor))static void start(void){char c[32]="";FILE*f=fopen("/proc/self/comm","r");if(f){if(!fgets(c,32,f))c[0]=0;fclose(f);}
 if(strncmp(c,"opentony_spike",14))return; const char*s=getenv("SLOW_SHARE"),*p=getenv("SLOW_PERIOD_US");
 period_ns=(p?atol(p):500)*1000;hold_ns=period_ns/100*(s?atol(s):80);on=1;
 struct sigaction a;memset(&a,0,sizeof a);a.sa_handler=hold;a.sa_flags=SA_RESTART;sigaction(SIGURG,&a,0);pthread_t t;pthread_create(&t,0,beat,0);}
