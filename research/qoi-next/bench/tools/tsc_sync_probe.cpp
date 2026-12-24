#include <cstdio>
#include <cstdint>
#include <thread>
#include <vector>
#include <atomic>
#include <time.h>
#include <sched.h>
#include <x86intrin.h>
static double ns(){timespec t; clock_gettime(CLOCK_MONOTONIC_RAW,&t); return (double)t.tv_sec*1e9+(double)t.tv_nsec;}
static void pin(int c){cpu_set_t s; CPU_ZERO(&s); CPU_SET(c,&s); sched_setaffinity(0,sizeof s,&s);}
struct R{double n; uint64_t t;};
static R stamp(){ unsigned aux = 0; R r; asm volatile("":::"memory"); r.t=__rdtscp(&aux); r.n=ns(); return r; }
int main(){
  int cpus[]={0,1,2,3,4,5,6,7,8,15};
  const int N=10;
  std::atomic<int> ready{0},go{0};
  std::vector<R> res(N);
  std::vector<std::thread> th;
  for(int i=0;i<N;i++) th.emplace_back([&,i]{ pin(cpus[i]); ready++; while(!go.load()){ _mm_pause(); } res[i]=stamp(); });
  while(ready.load()!=N){ _mm_pause(); }
  go.store(1);
  for(auto&t:th) t.join();
  double base_n=res[0].n; uint64_t base_t=res[0].t;
  printf("cpu  n_offset_ns  tsc_offset  implied_tsc_ns_offset\n");
  for(int i=0;i<N;i++){ double dns=res[i].n-base_n; double dt=(double)(res[i].t-base_t)/3.6; printf("%3d %12.1f %14lld %18.1f\n",cpus[i],dns,(long long)(res[i].t-base_t),dt); }
  return 0;
}
