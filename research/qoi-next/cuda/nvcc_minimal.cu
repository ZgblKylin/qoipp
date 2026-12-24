__global__ void k(int* p) { *p = 42; }
extern "C" int launch(int* d) { k<<<1,1>>>(d); return 0; }
