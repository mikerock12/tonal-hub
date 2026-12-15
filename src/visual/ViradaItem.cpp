#include "ViradaItem.h"
#include "Virada.hpp"
#include <QFile>
#include <QPainter>
#include <QPainterPath>
#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <xaudio2.h>
#endif

// Uma voz curta, sem foco exclusivo, separada da fila, do DSP e do mixer de DJ.
class ViradaSound {
#ifdef Q_OS_WIN
  IXAudio2 *engine = nullptr;
  IXAudio2MasteringVoice *master = nullptr;
  IXAudio2SourceVoice *voice = nullptr;
  QByteArray wav;
  bool started = false;
public:
  ViradaSound() {
    QFile file(":/themes/android/app/src/main/res/raw/virada.wav");
    if (!file.open(QIODevice::ReadOnly)) return;
    wav = file.readAll();
    if (wav.size()!=44+15000*48 || !wav.startsWith("RIFF")) return;
    if (FAILED(XAudio2Create(&engine)) || FAILED(engine->CreateMasteringVoice(&master))) return;
    WAVEFORMATEX fmt{WAVE_FORMAT_PCM,1,24000,48000,2,16,0};
    engine->CreateSourceVoice(&voice,&fmt);
  }
  ~ViradaSound() {
    if (voice) voice->DestroyVoice();
    if (master) master->DestroyVoice();
    if (engine) engine->Release();
  }
  void cue(int ms,int volume) {
    if (!voice) return;
    // Mesma curva logarítmica do volume local do librespot.
    voice->SetVolume(float(std::pow(10.,(volume-100)*.03)));
    if (started || ms<0) return;
    XAUDIO2_BUFFER buffer{};
    buffer.AudioBytes=UINT32(wav.size()-44);
    buffer.pAudioData=reinterpret_cast<const BYTE *>(wav.constData()+44);
    buffer.PlayBegin=UINT32(ms*24);
    buffer.Flags=XAUDIO2_END_OF_STREAM;
    started=true;
    if (SUCCEEDED(voice->SubmitSourceBuffer(&buffer))) voice->Start();
  }
#else
public:
  void cue(int,int) {}
#endif
};

ViradaItem::ViradaItem(QQuickItem *parent) : QQuickPaintedItem(parent) {
  setAcceptedMouseButtons(Qt::NoButton);
  connect(this,&QQuickItem::visibleChanged,this,[this]{ if (!isVisible()) clear(); });
}
ViradaItem::~ViradaItem() = default;

void ViradaItem::clear() {
  sound.reset();
  if (elapsed != -10001) {
    elapsed=-10001;
    update();
  }
}
void ViradaItem::present(int ms,int year,bool particles,int volume) {
  if (ms < -10000 || ms >= 15000 || !isVisible()) return clear();
  if (ms<elapsed || ms-elapsed>1000 || volume<=0) sound.reset();
  elapsed=ms;
  newYear=year;
  fireworks=particles;
  if (ms>=-1500 && volume>0) {
    if (!sound) sound=std::make_unique<ViradaSound>();
    sound->cue(ms,std::min(volume,100));
  }
  update();
}

void ViradaItem::paint(QPainter *p) {
  using namespace tonal::virada;
  float f[capacity];
  if (!frame(f,elapsed,newYear,float(width()),float(height()),fireworks)) return;
  p->setRenderHint(QPainter::Antialiasing);
  p->setOpacity(ease((elapsed+10000)/200.f)*ease((15000-elapsed)/950.f));
  p->fillRect(boundingRect(),QColor(3,10,30,196));
  const int end=4+int(f[0])*points*2;
  constexpr unsigned colors[]={0xffda80,0x83eaff,0xff989c,0xcab2ff};
  for (int i=end;i<end+int(f[3])*6;i+=6) {
    QColor ink=QColor::fromRgb(colors[int(f[i+4])]);
    ink.setAlphaF(f[i+5]);
    p->setPen(QPen(ink,std::max(1.5,std::min(width(),height())*.004),Qt::SolidLine,Qt::RoundCap));
    p->drawLine(QPointF(f[i],f[i+1]),QPointF(f[i+2],f[i+3]));
  }
  QPainterPath path;
  for (int i=4;i<end;i+=2) {
    if ((i-4)%(points*2)==0) path.moveTo(f[i],f[i+1]);
    else path.lineTo(f[i],f[i+1]);
  }
  auto stroke=[&](QBrush brush,float scale) {
    p->strokePath(path,QPen(brush,f[1]*scale,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
  };
  stroke(QColor(255,165,43,36),2.3f);
  stroke(QColor(255,177,55,65),1.54f);
  QLinearGradient gold(0,height()*.32,0,height()*.68);
  gold.setColorAt(0,QColor("#fff9cf"));
  gold.setColorAt(.62,QColor("#ffca62"));
  gold.setColorAt(1,QColor("#fff1bd"));
  stroke(gold,1);
  if (elapsed>=0) {
    p->setOpacity(p->opacity()*ease((elapsed-340)/500.f));
    QFont font("Segoe UI");
    font.setBold(true);
    font.setPixelSize(std::max(1,int(f[2]*.198f)));
    font.setLetterSpacing(QFont::AbsoluteSpacing,f[2]*.044f);
    p->setFont(font);
    p->setPen(QColor("#fff3d1"));
    p->drawText(QRectF(0,height()*.5+f[2]*.49,width(),f[2]*.32),Qt::AlignCenter,
                QStringLiteral("HAPPY NEW YEAR"));
  }
}
