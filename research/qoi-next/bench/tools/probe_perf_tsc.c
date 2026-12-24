#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <sys/ioctl.h>
#include <sys/syscall.h>
#include <linux/perf_event.h>
#include <time.h>
#include <x86intrin.h>
static double now_ns(void){struct timespec t; clock_gettime(CLOCK_MONOTONIC,&t); return t.tv_sec*1e9+t.tv_nsec;}
static int open_ev(uint32_t type, uint64_t config, const char* name){
  struct perf_event_attr pe; memset(&pe,0,sizeof pe);
  pe.type=type; pe.size=sizeof pe; pe.config=config; pe.disabled=1; pe.exclude_kernel=1; pe.exclude_hv=1;
  errno=0; int fd=(int)syscall(__NR_perf_event_open,&pe,0,-1,-1,0);
  printf("open %-16s type=%u config=%llu => fd=%d errno=%d (%s)\n",name,type,(unsigned long long)config,fd,errno,strerror(errno));
  return fd;
}
int main(void){
  int fdc=open_ev(PERF_TYPE_HARDWARE,PERF_COUNT_HW_CPU_CYCLES,"cycles");
  int fdi=open_ev(PERF_TYPE_HARDWARE,PERF_COUNT_HW_INSTRUCTIONS,"instructions");
  int fdb=open_ev(PERF_TYPE_HARDWARE,PERF_COUNT_HW_BRANCH_INSTRUCTIONS,"branches");
  int fdbr=open_ev(PERF_TYPE_HARDWARE,PERF_COUNT_HW_BRANCH_MISSES,"branch-misses");
  int fdca=open_ev(PERF_TYPE_HARDWARE,PERF_COUNT_HW_CACHE_REFERENCES,"cache-refs");
  int fdcm=open_ev(PERF_TYPE_HARDWARE,PERF_COUNT_HW_CACHE_MISSES,"cache-misses");
  int fds=open_ev(PERF_TYPE_SOFTWARE,PERF_COUNT_SW_TASK_CLOCK,"task-clock");
  int fds2=open_ev(PERF_TYPE_SOFTWARE,PERF_COUNT_SW_CPU_CLOCK,"cpu-clock");
  int fds3=open_ev(PERF_TYPE_SOFTWARE,PERF_COUNT_SW_CONTEXT_SWITCHES,"ctx-switches");
  int fds4=open_ev(PERF_TYPE_SOFTWARE,PERF_COUNT_SW_PAGE_FAULTS,"page-faults");
  if(fdc>=0){ ioctl(fdc,PERF_EVENT_IOC_RESET,0); ioctl(fdc,PERF_EVENT_IOC_ENABLE,0); }
  if(fdi>=0){ ioctl(fdi,PERF_EVENT_IOC_RESET,0); ioctl(fdi,PERF_EVENT_IOC_ENABLE,0); }
  if(fds3>=0){ ioctl(fds3,PERF_EVENT_IOC_RESET,0); ioctl(fds3,PERF_EVENT_IOC_ENABLE,0); }
  uint64_t t0=__rdtsc(); double n0=now_ns();
  volatile uint64_t acc=0; for(uint64_t i=0;i<200000000ULL;i++) acc+=i;
  double n1=now_ns(); uint64_t t1=__rdtsc();
  long long v;
  if(fdc>=0){ ioctl(fdc,PERF_EVENT_IOC_DISABLE,0); read(fdc,&v,sizeof v); printf("cycles=%lld  tsc=%.1fM  tsc_GHz=%.4f  ratio_cycles_per_tsc=%.4f\n",v,(double)(t1-t0)/1e6,(double)(t1-t0)/(n1-n0),(double)v/(double)(t1-t0)); }
  if(fdi>=0){ ioctl(fdi,PERF_EVENT_IOC_DISABLE,0); read(fdi,&v,sizeof v); printf("instructions=%lld\n",v); }
  if(fds3>=0){ ioctl(fds3,PERF_EVENT_IOC_DISABLE,0); read(fds3,&v,sizeof v); printf("ctx_switches=%lld\n",v); }
  printf("acc=%llu\n",(unsigned long long)acc);
  return 0; }