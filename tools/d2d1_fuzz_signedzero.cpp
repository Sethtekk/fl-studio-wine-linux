// Variant of d2d1_fuzz.cpp in which every zero coordinate is randomly
// -0.0 or 0.0. Each path is built as a command list first, so the same seed
// always gives the same path, and "dump" prints it in the format of
// d2d1_runpath.cpp instead of closing it.
// Usage: d2d1_fuzz_signedzero.exe <first seed> <count> [dump]
// With only the triangulation's duplicate check fixed, this finds paths
// that crash (NaN vertices, bsearch() returning NULL); the full patch
// closes seeds 0-100,000 without a failure.
#include <windows.h>
#include <d2d1.h>
#include <stdio.h>
#include <stdlib.h>
#include <vector>
#include <cmath>
static unsigned s=1; static int r(int n){ s=s*1103515245+12345; return (s>>16)%n; }
static float c(){ float v=(float)r(6); if(v==0.0f && r(2)) v=-0.0f; return v; }
struct Cmd{ char t; float v[6]; };
int main(int argc,char**argv){
  int seed0=atoi(argv[1]), cnt=atoi(argv[2]); bool dump=argc>3;
  ID2D1Factory *f; D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED,__uuidof(ID2D1Factory),0,(void**)&f);
  for(int seed=seed0; seed<seed0+cnt; seed++){
    s=seed; std::vector<Cmd> L; int mode=r(2);
    int nf=1+r(4);
    for(int a=0;a<nf;a++){
      Cmd m={'F'}; m.v[0]=c(); m.v[1]=c(); L.push_back(m);
      int nv=3+r(12);
      for(int b=0;b<nv;b++){ Cmd k={0}; if(r(5)==0){ k.t='B'; for(int i=0;i<6;i++) k.v[i]=c(); } else { k.t='L'; k.v[0]=c(); k.v[1]=c(); } L.push_back(k); }
      Cmd e={'E'}; L.push_back(e);
    }
    if(dump){ printf("M %d\n",mode); for(auto&k:L){ printf("%c",k.t); int n=k.t=='B'?6:k.t=='E'?0:2; for(int i=0;i<n;i++) printf(" %s%g", (k.v[i]==0.0f&&std::signbit(k.v[i]))?"-":"", k.v[i]==0.0f?0.0f:k.v[i]); printf("\n"); } continue; }
    printf("seed %d\n",seed); fflush(stdout);
    ID2D1PathGeometry *g; f->CreatePathGeometry(&g); ID2D1GeometrySink *k; g->Open(&k);
    k->SetFillMode(mode?D2D1_FILL_MODE_WINDING:D2D1_FILL_MODE_ALTERNATE);
    for(auto&q:L){
      if(q.t=='F') k->BeginFigure(D2D1::Point2F(q.v[0],q.v[1]),D2D1_FIGURE_BEGIN_FILLED);
      else if(q.t=='L') k->AddLine(D2D1::Point2F(q.v[0],q.v[1]));
      else if(q.t=='B') k->AddBezier(D2D1::BezierSegment(D2D1::Point2F(q.v[0],q.v[1]),D2D1::Point2F(q.v[2],q.v[3]),D2D1::Point2F(q.v[4],q.v[5])));
      else k->EndFigure(D2D1_FIGURE_END_CLOSED);
    }
    k->Close(); k->Release(); g->Release();
  }
  if(!dump) printf("DONE\n"); return 0;
}
