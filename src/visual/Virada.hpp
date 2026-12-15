#pragma once
#include <algorithm>
#include <array>
#include <cmath>

// Geometria em pixels. Mesma trajetória no QPainter e no Canvas do Android.
// O relógio civil vem da UI. Nenhum estado a acumular se um quadro atrasar.
namespace tonal::virada {
constexpr int points = 49, digits = 4, sparks = 144;
constexpr int capacity = 4 + digits * points * 2 + sparks * 6;
struct Point { float x, y; };
inline Point blend(Point a, Point b, float k) {
  return {a.x+(b.x-a.x)*k, a.y+(b.y-a.y)*k};
}
inline float ease(float v) {
  v = std::clamp(v, 0.f, 1.f);
  return v*v*(3-2*v);
}
// Seis curvas quadráticas por algarismo, no mesmo sentido de escrita.
constexpr Point glyphs[10][13] = {
  {{30,0},{60,0},{60,32},{60,50},{60,68},{60,100},{30,100},{0,100},{0,68},{0,50},{0,32},{0,0},{30,0}},
  {{9,20},{19,10},{31,0},{31,20},{31,40},{31,70},{31,100},{20,100},{9,100},{20,100},{31,100},{42,100},{54,100}},
  {{0,26},{3,0},{30,0},{60,0},{60,26},{60,40},{43,57},{22,78},{0,100},{15,100},{30,100},{45,100},{60,100}},
  {{2,0},{30,0},{56,0},{42,19},{24,43},{60,41},{60,69},{60,100},{30,100},{9,100},{1,82},{0,79},{0,77}},
  {{44,0},{22,35},{0,69},{15,69},{30,69},{45,69},{60,69},{52,69},{45,69},{45,42},{45,24},{45,62},{45,100}},
  {{58,0},{29,0},{4,0},{3,22},{2,46},{13,37},{29,37},{60,37},{60,68},{60,100},{30,100},{9,100},{0,81}},
  {{51,0},{0,15},{0,65},{0,100},{30,100},{60,100},{60,69},{60,39},{30,39},{9,39},{2,56},{0,61},{0,65}},
  {{0,0},{14,0},{30,0},{46,0},{60,0},{50,16},{41,33},{32,50},{27,61},{23,72},{20,82},{18,91},{17,100}},
  {{30,48},{57,42},{57,23},{57,0},{30,0},{3,0},{3,23},{3,42},{30,48},{90,100},{30,100},{-30,100},{30,48}},
  {{8,100},{60,89},{60,32},{60,0},{30,0},{0,0},{0,30},{0,61},{30,61},{50,61},{58,44},{60,38},{60,32}}
};

inline Point sample(int number, int count, int index, int j, float w, float h) {
  const float scale = std::min(w/(82*count), h*.0042f);
  for (int n=index+1; n<count; ++n) number/=10;
  const int part = std::min(5, j/8);
  const Point *p = glyphs[number%10] + part*2;
  const float t = (j-part*8)/8.f;
  Point v = blend(blend(p[0],p[1],t), blend(p[1],p[2],t), t);
  return {w*.5f + (v.x-30+(index-(count-1)*.5f)*79)*scale,
          h*.5f + (v.y-50-(count==4 ? 11 : 0))*scale};
}

// Cabeçalho: dígitos, espessura, altura de referência, faíscas.
// Depois vêm as polilinhas e os rastros (x0,y0,x1,y1,cor,opacidade).
inline int frame(float *out, int ms, int year, float w, float h, bool particles) {
  if (ms < -10000 || ms >= 15000 || year<1000 || year>9999 || w<=0 || h<=0) return 0;
  const int n = ms < 0 ? (999-ms)/1000 : year;
  const int prev = ms<0 ? std::min(10,n+1) : 1;
  const int a = prev==10 ? 2 : 1, b = ms>=0 ? 4 : (n==10 ? 2 : 1);
  const float k = ease(ms<0 ? ((ms+10000)%1000)/345.f : ms/580.f);
  const int count = k==1 ? b : std::max(a,b);
  const float size = std::min(w/(.82f*b),h*.42f);
  out[0]=float(count);
  out[1]=.088f*(size*k+std::min(w/(.82f*a),h*.42f)*(1-k));
  out[2]=size;
  int cursor=4, total=0;
  for (int i=0; i<count; ++i) {
    for (int j=0; j<points; ++j) {
      const auto p = blend(sample(prev,a,i%a,j,w,h), sample(n,b,i%b,j,w,h), k);
      out[cursor++]=p.x;
      out[cursor++]=p.y;
    }
  }
  // Quatro salvas sobrepostas, com desaceleração, queda e caudas cintilantes.
  if (ms>=0 && particles) {
    for (int s=ms/480; s>=0 && s>ms/480-4; --s) {
      const float age=(ms-s*480)/1900.f;
      if (age>=1) continue;
      const float x=w*(.13f+((s*71)%113)/150.f), y=h*(.12f+((s*43)%89)/122.f);
      for (int r=0;r<36;++r) {
        const float angle=r*2.39996f+s*.93f;
        const float radius=std::min(w,h)*(.12f+.12f*((r*7)%13)/12.f);
        for (float t : {std::max(0.f,age-.065f),age}) {
          const float d=radius*(1-std::exp(-4*t));
          out[cursor++]=x+d*std::cos(angle);
          out[cursor++]=y+d*std::sin(angle)+radius*t*t*.85f;
        }
        out[cursor++]=float((s+(r%5==0))%4);
        out[cursor++]=(1-age*age)*(.76f+.24f*std::cos(r+age*38));
        ++total;
      }
    }
  }
  out[3]=float(total);
  return cursor;
}
} // namespace tonal::virada
