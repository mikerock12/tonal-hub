#pragma once
// Item QML nativo para renderização em lote das partículas 3D e campo de vento
// (TH-FX-001/002/003) no Windows, sem criar 1 Item QML por partícula e sem
// capturar cliques/seek/scroll de controles subjacentes.

#include "LivingSceneEngine.hpp"
#include <QElapsedTimer>
#include <QImage>
#include <QQuickPaintedItem>
#include <QTimer>

class LivingSceneController;

class LivingSceneItem : public QQuickPaintedItem {
  Q_OBJECT
  Q_PROPERTY(QObject *controller READ controller WRITE setController NOTIFY controllerChanged)
  Q_PROPERTY(QString themeId READ themeId WRITE setThemeId NOTIFY modeChanged)
  Q_PROPERTY(QString lyricMode READ lyricMode WRITE setLyricMode NOTIFY modeChanged)
  Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)
  Q_PROPERTY(bool playing READ playing WRITE setPlaying NOTIFY activeChanged)
  Q_PROPERTY(int sampleRate READ sampleRate WRITE setSampleRate NOTIFY activeChanged)
  Q_PROPERTY(bool sourcePermitted READ sourcePermitted WRITE setSourcePermitted NOTIFY activeChanged)
  // Planos desenhados: 1=fundo, 2=meio, 4=frente. Atrás da capa usa 3; à frente, 4.
  Q_PROPERTY(int planeMask READ planeMask WRITE setPlaneMask NOTIFY modeChanged)
  Q_PROPERTY(bool running READ running NOTIFY runningChanged)

public:
  explicit LivingSceneItem(QQuickItem *parent = nullptr);

  QObject *controller() const { return m_controller; }
  void setController(QObject *c);
  QString themeId() const { return m_themeId; }
  void setThemeId(const QString &id);
  QString lyricMode() const { return m_lyricMode; }
  void setLyricMode(const QString &mode);
  bool active() const { return m_active; }
  void setActive(bool v);
  bool playing() const { return m_playing; }
  void setPlaying(bool v);
  int sampleRate() const { return m_sampleRate; }
  void setSampleRate(int r) { m_sampleRate = r; }
  bool sourcePermitted() const { return m_sourcePermitted; }
  void setSourcePermitted(bool p) { m_sourcePermitted = p; }
  int planeMask() const { return m_planeMask; }
  void setPlaneMask(int mask);
  bool running() const { return m_timer.isActive(); }

  // Passivo: o container/Overlay chama sem bloquear eventos dos controles.
  Q_INVOKABLE void injectPointerDown(int id, qreal x, qreal y);
  Q_INVOKABLE void injectPointerMove(int id, qreal x, qreal y);
  Q_INVOKABLE void injectPointerUp(int id);
  Q_INVOKABLE void injectPointerCancel();

  void paint(QPainter *painter) override;

signals:
  void controllerChanged();
  void modeChanged();
  void activeChanged();
  void runningChanged();

private:
  void syncPreset();
  void updateClock();
  void onTick();
  void loadSprites();
  void buildGlow();

  QObject *m_controller = nullptr;
  tonal::visual::LivingSceneEngine m_localEngine;
  QString m_themeId = QStringLiteral("tonal");
  QString m_lyricMode;
  bool m_active = false;
  bool m_playing = false;
  int m_sampleRate = 44100;
  bool m_sourcePermitted = false;
  QTimer m_timer;
  QElapsedTimer m_elapsed;
  qint64 m_lastTickMs = 0;
  qint64 m_lastPtrMs = 0;
  bool m_spritesLoaded = false;
  int m_planeMask = 7;
  uint32_t m_glowPaletteKey = 0;
  QImage m_snowFar, m_snowMid, m_snowNear, m_bokeh, m_spark, m_bubble;
  QImage m_glow[4];
};
