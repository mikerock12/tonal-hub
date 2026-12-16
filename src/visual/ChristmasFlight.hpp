#pragma once
#include <algorithm>
#include <cmath>

namespace tonal::christmas {
// Atlas: trenó, rena, presente. Coordenadas no WebP 1536 x 1024.
// Quadro compacto compartilhado com o Android: (x, y, largura com sinal,
// inclinação em graus, opacidade, índice da arte) por objeto.
constexpr int stride=6, capacity=16*stride;
constexpr int cell[][4]={{368,0,824,510},{112,511,676,505},{1000,580,384,400}};
inline float direction(int pass) { return pass==1 ? -1.f : 1.f; }

struct Ride {
  float x, y, width;
};
inline Ride position(float t, int pass, float w, float h) {
  const float width=std::min(w*.36f,h*.46f)*(pass==1 ? .81f : 1.f);
  const float u=t/4.35f, dir=direction(pass);
  const float x=-width*2.25f+(w+width*2.9f)*u;
  const float arc=std::sin(3.141593f*u);
  const float y=h*(.44f-.21f*arc+(pass==1 ? .095f : 0.f)) + .04f*width*std::sin(7.f*t);
  return {dir>0 ? x : w-x,y,width};
}
inline int frame(float *out,int ms,float w,float h) {
  if (ms<0 || ms>=15000 || w<=0 || h<=0) return 0;
  int n=0;
  auto add=[&](float x,float y,float width,float angle,float alpha,int id) {
    if (n+stride>capacity) return;
    out[n++]=x; out[n++]=y; out[n++]=width;
    out[n++]=angle; out[n++]=alpha; out[n++]=float(id);
  };
  const float time=ms*.001f;
  const int pass=std::min(2,ms/4350);
  const float dir=direction(pass), t=time-4.35f*pass;
  const Ride r=position(t,pass,w,h);
  add(r.x,r.y,dir*r.width,dir*(4*std::sin(4*t)-3),1,0);
  for (int i=0;i<2;++i) {
    const float phase=8*t+i*1.8f;
    add(r.x+dir*r.width*(.85f+.62f*i),r.y-r.width*(.07f+.06f*i+.056f*std::sin(phase)),
        dir*r.width*.62f,dir*(-6+7*std::cos(phase)),1,1);
  }
  // Cada presente parte da mão na posição do lançamento, sem seguir o trenó.
  // Impulso para cima, aceleração constante para baixo e giro próprio.
  for (int s=0;s<=pass;++s) {
    const float d=direction(s);
    for (int i=0;i<12;++i) {
      const float launch=1.72f+.165f*i;
      const float age=time-s*4.35f-launch;
      if (age<0 || age>1.95f) continue;
      const Ride start=position(launch,s,w,h);
      const float x0=start.x-d*.105f*start.width;
      const float y0=start.y-.09f*start.width;
      const float v=age/(1.48f+.1f*(i%4));
      const float target=w*(.07f+.86f*((i*7+s*5)%12)/11);
      const float x=x0+(target-x0)*v;
      const float lift=h*(.42f+.13f*(i%3));
      const float y=y0-lift*v+(h*1.13f-y0+lift)*v*v;
      const float size=std::min(w,h)*(.052f+.012f*(i%4))*(.72f+.72f*v);
      if (y<h+size) add(x,y,size,(i%2 ? -1.f : 1.f)*age*(80+21*(i%5)),std::min(1.f,age*9),2);
    }
  }
  return n;
}
} // namespace tonal::christmas
