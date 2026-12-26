// Reconstruct upstream QOI RGBA streams with third_party/qoi.h and write them for SHA cross-checks.
#define QOI_IMPLEMENTATION
#define QOI_NO_STDIO
#include "third_party/qoi.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static unsigned char* rd(const char* p, size_t* n) { FILE* f=fopen(p,"rb"); if(!f){perror(p);exit(2);} fseek(f,0,SEEK_END); long z=ftell(f); fseek(f,0,SEEK_SET); unsigned char* b=malloc((size_t)z); if(fread(b,1,(size_t)z,f)!=(size_t)z){exit(2);} fclose(f); *n=(size_t)z; return b; }
int main(int argc,char** argv){ if(argc!=4){fprintf(stderr,"usage: qoi_recon items.tsv out.csv outdir\n");return 2;} FILE* in=fopen(argv[1],"rb"); FILE* out=fopen(argv[2],"wb"); if(!in||!out)return 2; char line[8192]; fgets(line,sizeof line,in); fprintf(out,"id,qoi_bytes,file\n");
 while(fgets(line,sizeof line,in)){ char* c[6]; char* s=line; for(int i=0;i<6;i++){c[i]=s; char* t=strchr(s,'\t'); if(i<5){*t=0;s=t+1;}} char* nl=strpbrk(c[5],"\r\n"); if(nl)*nl=0; int w=atoi(c[2]),h=atoi(c[3]); size_t n=0; unsigned char* p=rd(c[4],&n); if(n!=(size_t)4*w*h){fprintf(stderr,"size %s\n",c[0]);return 2;} qoi_desc d; memset(&d,0,sizeof d); d.width=(unsigned)w; d.height=(unsigned)h; d.channels=4; d.colorspace=0; int len=0; void* q=qoi_encode(p,&d,&len); if(!q){fprintf(stderr,"encode fail %s\n",c[0]);return 2;} char path[4096]; snprintf(path,sizeof path,"%s/%s.qoi",argv[3],c[0]); FILE* qf=fopen(path,"wb"); if(!qf||fwrite(q,1,(size_t)len,qf)!=(size_t)len){fprintf(stderr,"write fail %s\n",path);return 2;} fclose(qf); fprintf(out,"%s,%d,%s\n",c[0],len,path); QOI_FREE(q); free(p); } fclose(in); fclose(out); return 0; }