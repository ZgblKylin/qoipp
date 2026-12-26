// Round-8 ui-control: review-rate7 rule reimplementation (rgb.ps1 Check7 / i420.ps1 CheckY7)
// plus QOI opcode accounting and spatial diagnostics. Static analysis helpers only.
using System;
using System.Collections.Generic;

public static class UiRule7 {
  static int W(int v){return v==0?0:v<4?2:v<8?3:v<16?4:v<32?5:v<64?6:v<128?7:8;}
  static int Z(int v){v=(sbyte)v;return (v<<1)^(v>>31);}
  static long B(long bits){return 32+((bits+7)>>3);}

  // ---- Verbatim reimplementation of Check7.Scan (review-rate7/rgb.ps1) ----
  public static long[] ScanRgb(byte[] p,int w,int h){
    int[] color=new int[64]; Array.Fill(color,-1);
    int[] hist=new int[16384],num=new int[16384]; Array.Fill(hist,-1);
    long qoi=22,repeats=0,near=0,veryLong=0,sameUp=0,hits=0,gw=0;
    long rl=0,mask=0,c64=0,c2k=0,both=0,noidx=0;
    int prev=0,run=0,pos=0,seq=0;
    long[] cat=new long[9]; long lite=0,mid=0,med=0,noIndexCopy=0,upOnly=0,large_no_run=0;
    for(int y=0;y<h;y++){
      int leftR=0,leftG=0,leftB=0,reps=0;
      for(int x=0;x<w;x+=8){
        int count=Math.Min(8,w-x),a=0,b=0,c=0,changes=0,pxbits=0,plain=0,start=pos;
        uint hash=2166136261;
        for(int k=0;k<count;k++){
          int r=p[pos],g=p[pos+1],bl=p[pos+2],v=(r<<16)|(g<<8)|bl;
          int dr=r-(prev>>16),dg=g-((prev>>8)&255),db=bl-(prev&255);
          if(y!=0 && p[pos-3*w]==r && p[pos+1-3*w]==g && p[pos+2-3*w]==bl)sameUp++;
          hash=(hash^(uint)v)*16777619u;pos+=3;
          a|=Z(r-g-leftR);b|=Z(g-leftG);c|=Z(bl-g-leftB);
          leftR=r-g;leftG=g;leftB=bl-g;
          if(v==prev){run++;repeats++;continue;}
          if(Math.Abs(dr)<=3 && Math.Abs(dg)<=3 && Math.Abs(db)<=3)near++;
          qoi+=(run+61)/62; if(run>62)veryLong+=run;run=0;changes++;
          int slot=(3*r+5*g+7*bl+11*255)&63;
          dr=(sbyte)dr;dg=(sbyte)dg;db=(sbyte)db;
          int bytes=(dr>=-2&&dr<=1&&dg>=-2&&dg<=1&&db>=-2&&db<=1)?1:
            (dg>=-32&&dg<32&&(sbyte)(dr-dg)>=-8&&(sbyte)(dr-dg)<8&&(sbyte)(db-dg)>=-8&&(sbyte)(db-dg)<8)?2:4;
          plain+=bytes*8;
          if(color[slot]==v){bytes=1;hits++;}color[slot]=v;prev=v;pxbits+=bytes*8;qoi+=bytes;
        }
        if(count<8){int bits=count*24;gw+=bits;rl+=bits;mask+=bits;c64+=bits;c2k+=bits;both+=bits;noidx+=bits;lite+=bits;mid+=bits;med+=bits;noIndexCopy+=bits;upOnly+=bits;large_no_run+=bits;continue;}
        int val=9+8*(W(a)+W(b)+W(c));
        gw+=val;
        int ix=(int)((hash^(hash>>16))&16383);
        int old=hist[ix],dist=seq-num[ix];hist[ix]=start;num[ix]=seq++;
        if(changes==0){if(reps%256==0){rl+=10;mask+=10;c64+=10;c2k+=10;both+=10;noidx+=10;lite+=10;mid+=10;med+=10;noIndexCopy+=10;upOnly+=10;}reps++;large_no_run+=Math.Min(val+1,11);}else{
          reps=0;
          if(old<0||dist>2048||!p.AsSpan(start,24).SequenceEqual(p.AsSpan(old,24)))dist=int.MaxValue;
          int cost=val+1, m=Math.Min(cost,11+pxbits),small=dist<=64?9:cost,large=dist<=2048?14:cost;
          rl+=cost;mask+=m;noidx+=Math.Min(cost,11+plain);c64+=Math.Min(cost,small);c2k+=Math.Min(cost,large);both+=Math.Min(m,large);lite+=Math.Min(m,small);mid+=Math.Min(m,dist<=256?11:cost);
          med+=Math.Min(m,dist<=512?12:cost);
          noIndexCopy+=Math.Min(Math.Min(cost,11+plain),large);
          upOnly+=y>0&&w*3<=49152&&p.AsSpan(start,24).SequenceEqual(p.AsSpan(start-w*3,24))?3:m;
          large_no_run+=Math.Min(m,large);
        }
        int ci=changes==0?0:changes<=2?3:6;
        cat[ci]++;cat[ci+1]+=val;cat[ci+2]+=pxbits;
      }
    }
    qoi+=(run+61)/62;if(run>62)veryLong+=run;
    return new long[]{w*h,qoi,B(gw),repeats,veryLong,near,sameUp,hits,B(rl),B(noidx),B(mask),B(c64),B(c2k),B(both),cat[0],cat[1],cat[3],cat[4],cat[6],cat[7],B(lite),B(mid),B(med),B(noIndexCopy),B(upOnly),B(large_no_run)};
  }

  // ---- QOI opcode accounting, following third_party/qoi.h encode order ----
  // Returns: 0 runPx, 1 indexPx, 2 diffPx, 3 lumaPx, 4 rawPx,
  //          5 runBytes, 6 indexBytes, 7 diffBytes, 8 lumaBytes, 9 rawBytes,
  //          10 totalBytes(incl 22 header/padding), 11 eqRuns, 12 eqRunMax,
  //          13 nearRuns, 14 nearRunMax, 15 nearPxInRunsGe4, 16 nearPxInRunsGe8,
  //          17 deltaLe1, 18 eqRunsOver62, 19 eqPxInRunsOver62, 20 nearPx,
  //          21 rowTransitionsNear (near px where x==0), 22 uniqueColors,
  //          23 eqPxInRunsGe4, 24 eqPxAtRowStart (pixel equal to left-prev across row boundary)
  public static long[] QoiOps(byte[] p,int w,int h){
    long[] res=new long[25];
    int[] index=new int[64]; Array.Fill(index,-1);
    int prev=0,run=0,pos=0;
    long runPx=0,indexPx=0,diffPx=0,lumaPx=0,rawPx=0;
    long runBytes=0,indexBytes=0,diffBytes=0,lumaBytes=0,rawBytes=0;
    HashSet<int> uniq=new HashSet<int>();
    for(int i=0;i<w*h;i++){
      int r=p[pos],g=p[pos+1],b=p[pos+2],v=(r<<16)|(g<<8)|b; pos+=3;
      uniq.Add(v);
      if(v==prev){
        run++;
        if(run==62 || i==w*h-1){ runBytes++; runPx+=run; run=0; }
      } else {
        if(run>0){ runBytes++; runPx+=run; run=0; }
        int slot=(3*r+5*g+7*b+11*255)&63;
        if(index[slot]==v){ indexPx++; indexBytes++; }
        else {
          index[slot]=v;
          int vr=(sbyte)(r-(prev>>16)),vg=(sbyte)(g-((prev>>8)&255)),vb=(sbyte)(b-(prev&255));
          if(vr>=-2&&vr<=1&&vg>=-2&&vg<=1&&vb>=-2&&vb<=1){ diffPx++; diffBytes++; }
          else {
            int vgr=(sbyte)(vr-vg), vgb=(sbyte)(vb-vg);
            if(vg>=-32&&vg<=31&&vgr>=-8&&vgr<=7&&vgb>=-8&&vgb<=7){ lumaPx++; lumaBytes+=2; }
            else { rawPx++; rawBytes+=4; }
          }
        }
        prev=v;
      }
    }
    res[0]=runPx; res[1]=indexPx; res[2]=diffPx; res[3]=lumaPx; res[4]=rawPx;
    res[5]=runBytes; res[6]=indexBytes; res[7]=diffBytes; res[8]=lumaBytes; res[9]=rawBytes;
    res[10]=22+runBytes+indexBytes+diffBytes+lumaBytes+rawBytes;
    // spatial diagnostics on the pixel sequence
    int x=0,y=0; int pv=0;
    int eqRun=0, nearRun=0;
    long eqPxIn4=0, nearIn4=0, nearIn8=0, nearPx=0, deltaLe1=0;
    int eqRuns=0, nearRuns=0, eqRunsOver62=0; long eqPxOver62=0;
    for(int i=0;i<w*h;i++){
      int r=p[3*i],g=p[3*i+1],b=p[3*i+2],v=(r<<16)|(g<<8)|b;
      bool rep=(v==pv);
      if(rep){
        eqRun++;
      } else {
        if(eqRun>0){ eqRuns++; if(eqRun>res[12])res[12]=eqRun; if(eqRun>62){eqRunsOver62++;eqPxOver62+=eqRun;} if(eqRun>=4)eqPxIn4+=eqRun; eqRun=0; }
      }
      int dr=r-(pv>>16),dg=g-((pv>>8)&255),db=b-(pv&255);
      bool isNear=!rep && Math.Abs(dr)<=3 && Math.Abs(dg)<=3 && Math.Abs(db)<=3;
      if(isNear){ nearRun++; nearPx++; if(x==0)res[21]++; if(Math.Abs(dr)<=1&&Math.Abs(dg)<=1&&Math.Abs(db)<=1)deltaLe1++; }
      else {
        if(nearRun>0){ nearRuns++; if(nearRun>res[14])res[14]=nearRun; if(nearRun>=4)nearIn4+=nearRun; if(nearRun>=8)nearIn8+=nearRun; nearRun=0; }
      }
      pv=v; x++; if(x==w){ x=0; y++; }
    }
    if(eqRun>0){ eqRuns++; if(eqRun>res[12])res[12]=eqRun; if(eqRun>62){eqRunsOver62++;eqPxOver62+=eqRun;} if(eqRun>=4)eqPxIn4+=eqRun; }
    if(nearRun>0){ nearRuns++; if(nearRun>res[14])res[14]=nearRun; if(nearRun>=4)nearIn4+=nearRun; if(nearRun>=8)nearIn8+=nearRun; }
    res[11]=eqRuns; res[13]=nearRuns; res[15]=nearIn4; res[16]=nearIn8; res[17]=deltaLe1;
    res[18]=eqRunsOver62; res[19]=eqPxOver62; res[20]=nearPx; res[22]=uniq.Count;
    res[23]=eqPxIn4;
    return res;
  }
  // ---- Verbatim reimplementation of CheckY7.Scan (review-rate7/i420.ps1) ----
  static int H(int m,int a,int b,int c,int d,int e,int f,int g){
     return 4+Math.Min(Math.Min(Math.Min(a+16,b+32),Math.Min(c+48,d+64)),Math.Min(Math.Min(e+80,f+96),Math.Min(g+112,16*W(m))));
  }
  static int RunLen(int n){return (n/256)*13+Math.Min((n%256)*4,13);}
  static int Span(int n){return 17*(n/256)+Math.Min(17,9*(n%256));}
  static void Plane(byte[] data,int pos,int w,int h,long[] res){
    for(int y=0;y<h;y++){
     int prev=0,n=0,above=0;
     for(int x=0;x<w;x+=16){
       int rem=Math.Min(w-x,16);
       int m=0,a=0,b=0,c=0,d=0,e=0,f=0,g=0;
       int M=0,A=0,B=0,C=0,D=0,E=0,F=0,G=0;
       for(int j=0;j<rem;j++){
         int s=data[pos],v=Z(s-prev),u=y>0?Z(s-data[pos-w]):v;
         pos++;prev=s;m|=v;a+=v;b+=v>>1;c+=v>>2;d+=v>>3;e+=v>>4;f+=v>>5;g+=v>>6;
         M|=u;A+=u;B+=u>>1;C+=u>>2;D+=u>>3;E+=u>>4;F+=u>>5;G+=u>>6;
       }
       int l=rem==16?H(m,a,b,c,d,e,f,g):8*rem;
       int up=rem==16?H(M,A,B,C,D,E,F,G):8*rem;
       res[0]+=l;
       if(rem==16&&m==0){res[4]+=Span(above);above=0;n++;continue;}
       int r=RunLen(n);n=0;
       res[4]+=r;
       if(rem==16&&M==0)above++;
       else{res[4]+=Span(above)+Math.Min(l,up+5);above=0;}
       res[1]+=r+l;
       res[2]+=r+Math.Min(l,up+5);
       res[3]+=r+Math.Min(l,rem==16&&M==0?5:l);
     }
     res[4]+=Span(above);
     for(int i=1;i<=4;i++)res[i]+=RunLen(n);
    }
  }
  public static long[] ScanYuv(byte[] p,int w,int h){
     long[] s=new long[5];int cw=(w+1)/2,ch=(h+1)/2;
     if(p.Length!=w*h+2*cw*ch)throw new Exception();
     Plane(p,0,w,h,s);Plane(p,w*h,cw,ch,s);Plane(p,w*h+cw*ch,cw,ch,s);
     for(int i=0;i<4;i++)s[i]=32+(s[i]+7)/8;
     return s;
  }
}
