#include "LivingSceneItem.h"
#include "LivingSceneController.h"
#include <QPainter>
#include <QQuickWindow>
#include <QRadialGradient>
#include <algorithm>
#include <cmath>

using namespace tonal::visual;

LivingSceneItem::LivingSceneItem(QQuickItem *parent) : QQuickPaintedItem(parent) {
  setAntialiasing(true);
  setOpaquePainting(false);
  setAcceptedMouseButtons(Qt::NoButton); // overlay exclusivamente visual e não clicável
  m_elapsed.start();
  m_timer.setTimerType(Qt::PreciseTimer);
  connect(&m_timer, &QTimer::timeout, this, &LivingSceneItem::onTick);
  connect(this, &QQuickItem::visibleChanged, this, &LivingSceneItem::updateClock);
  connect(this, &QQuickItem::windowChanged, this, [this](QQuickWindow *w) {
    if (w)
      connect(w, &QWindow::activeChanged, this, &LivingSceneItem::updateClock, Qt::UniqueConnection);
    updateClock();
  });
}

void LivingSceneItem::setPlaneMask(int mask) {
  mask &= 7;
  if (m_planeMask == mask)
    return;
  m_planeMask = mask;
  emit modeChanged();
  update();
}

void LivingSceneItem::setController(QObject *c) {
  if (m_controller == c)
    return;
  if (auto *old = qobject_cast<LivingSceneController *>(m_controller)) {
    old->setSurfaceRunning(this, false);
    disconnect(m_controller, nullptr, this, nullptr);
  }
  m_controller = c;
  if (auto *ctrl = qobject_cast<LivingSceneController *>(m_controller)) {
    auto sync = [this, ctrl] {
      m_localEngine.setSettings(ctrl->engine().settings());
      const auto q = ctrl->engine().quality();
      m_localEngine.mirrorQuality(q.effective, q.degradeReason);
      updateClock();
      update();
    };
    connect(ctrl, &LivingSceneController::settingsChanged, this, sync);
    connect(ctrl, &LivingSceneController::qualityChanged, this, sync);
    sync();
  }
  emit controllerChanged();
  updateClock();
}

void LivingSceneItem::setThemeId(const QString &id) {
  if (m_themeId == id)
    return;
  m_themeId = id;
  syncPreset();
  emit modeChanged();
}

void LivingSceneItem::setLyricMode(const QString &mode) {
  if (m_lyricMode == mode)
    return;
  m_lyricMode = mode;
  syncPreset();
  emit modeChanged();
}

void LivingSceneItem::setActive(bool v) {
  if (m_active == v)
    return;
  m_active = v;
  emit activeChanged();
  updateClock();
}

void LivingSceneItem::setPlaying(bool v) {
  if (m_playing == v)
    return;
  m_playing = v;
  m_localEngine.onPlaybackState(1, v, false, false, m_elapsed.elapsed());
  emit activeChanged();
  updateClock();
}

void LivingSceneItem::syncPreset() {
  m_glowPaletteKey = 0;
  if (!m_lyricMode.isEmpty())
    m_localEngine.setLyricMode(m_lyricMode.toStdString(), m_themeId.toStdString());
  else
    m_localEngine.setTheme(m_themeId.toStdString());
  updateClock();
  update();
}

void LivingSceneItem::updateClock() {
  const auto q = m_localEngine.quality();
  const bool windowActive = !window() || window()->isActive();
  const bool shouldRun = isVisible() && m_active && windowActive && q.running && q.targetFps > 0 &&
                         q.maxParticles > 0 && (m_planeMask & 7) != 0;
  const bool wasRunning = m_timer.isActive();
  if (shouldRun) {
    // Em pausa o cenário continua leve (até 24 fps); tocando segue o perfil.
    const int fps = m_playing ? q.targetFps : std::min(q.targetFps, 24);
    const int interval = std::max(15, 1000 / std::max(1, fps));
    if (m_timer.interval() != interval)
      m_timer.setInterval(interval);
    if (!wasRunning) {
      m_lastTickMs = m_elapsed.elapsed();
      m_timer.start();
    }
  } else {
    m_timer.stop();
  }
  if (auto *ctrl = qobject_cast<LivingSceneController *>(m_controller))
    ctrl->setSurfaceRunning(this, m_timer.isActive());
  if (wasRunning != m_timer.isActive()) {
    emit runningChanged();
    update();
  }
}

void LivingSceneItem::onTick() {
  const qint64 now = m_elapsed.elapsed();
  const float elapsed = float(now - m_lastTickMs);
  const float dt = std::clamp(elapsed / 1000.0f, 0.004f, 0.05f);
  m_lastTickMs = now;
  const qint64 t0 = m_elapsed.nsecsElapsed();
  auto *ctrl = qobject_cast<LivingSceneController *>(m_controller);
  if (ctrl)
    m_localEngine.adoptBeat(ctrl->engine().beat());
  m_localEngine.step(dt, now);
  update();
  const float workMs = float(m_elapsed.nsecsElapsed() - t0) / 1e6f;
  const bool dropped = elapsed > 2.5f * float(m_timer.interval());
  if (ctrl)
    ctrl->reportSurfaceFrame(workMs, dropped);
  else
    m_localEngine.reportFrameMetric(workMs, dropped, now);
}

void LivingSceneItem::injectPointerDown(int id, qreal x, qreal y) {
  if (width() <= 1 || height() <= 1)
    return;
  m_lastPtrMs = m_elapsed.elapsed();
  m_localEngine.pointerDown(id, float(x / width()), float(y / height()));
  updateClock();
}

void LivingSceneItem::injectPointerMove(int id, qreal x, qreal y) {
  if (width() <= 1 || height() <= 1)
    return;
  const qint64 now = m_elapsed.elapsed();
  const float dt = std::clamp(float(now - m_lastPtrMs) / 1000.0f, 0.008f, 0.08f);
  m_lastPtrMs = now;
  m_localEngine.pointerMove(id, float(x / width()), float(y / height()), dt);
  updateClock();
}

void LivingSceneItem::injectPointerUp(int id) { m_localEngine.pointerUp(id); }
void LivingSceneItem::injectPointerCancel() { m_localEngine.cancelPointers(); }

void LivingSceneItem::loadSprites() {
  if (m_spritesLoaded)
    return;
  m_spritesLoaded = true;
  m_snowFar.load(QStringLiteral(":/companion/resources/living/particle_snow_far.webp"));
  m_snowMid.load(QStringLiteral(":/companion/resources/living/particle_snow_mid.webp"));
  m_snowNear.load(QStringLiteral(":/companion/resources/living/particle_snow_near.webp"));
  m_bokeh.load(QStringLiteral(":/companion/resources/living/particle_bokeh.webp"));
  m_spark.load(QStringLiteral(":/companion/resources/living/particle_spark.webp"));
  m_bubble.load(QStringLiteral(":/companion/resources/living/particle_bubble.webp"));
}

// Halo suave por cor da paleta: gerado uma vez por tema, reaproveitado em todo quadro.
void LivingSceneItem::buildGlow() {
  const auto &pal = m_localEngine.preset().paletteArgb;
  const uint32_t key = pal[0] ^ (pal[1] << 1) ^ (pal[2] << 2) ^ (pal[3] << 3);
  if (key == m_glowPaletteKey && !m_glow[0].isNull())
    return;
  m_glowPaletteKey = key;
  for (int i = 0; i < 4; ++i) {
    QImage img(64, 64, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainter g(&img);
    g.setRenderHint(QPainter::Antialiasing, true);
    QColor c = QColor::fromRgba(pal[size_t(i)]);
    QRadialGradient grad(32, 32, 32);
    QColor core = c.lighter(135);
    core.setAlphaF(1.0f);
    QColor mid = c;
    mid.setAlphaF(0.45f);
    QColor edge = c;
    edge.setAlphaF(0.0f);
    grad.setColorAt(0.0, core);
    grad.setColorAt(0.22, mid);
    grad.setColorAt(1.0, edge);
    g.setPen(Qt::NoPen);
    g.setBrush(grad);
    g.drawEllipse(QRectF(0, 0, 64, 64));
    m_glow[i] = img;
  }
}

void LivingSceneItem::paint(QPainter *painter) {
  const auto q = m_localEngine.quality();
  const size_t count = m_localEngine.activeParticleCount();
  if (!m_timer.isActive() || count == 0 || m_localEngine.preset().style == ParticleStyle::None ||
      width() <= 1 || height() <= 1)
    return;
  loadSprites();
  buildGlow();

  const auto &preset = m_localEngine.preset();
  const auto &parts = m_localEngine.particles();
  const qreal w = width(), h = height();
  const qreal baseDim = std::max(10.0, std::min(w, h) * 0.040) * std::max(0.7, double(q.renderScale));

  painter->setRenderHint(QPainter::SmoothPixmapTransform, true);
  painter->setRenderHint(QPainter::Antialiasing, true);

  // Renderização em lote por plano de profundidade (0 fundo -> 1 meio -> 2 frente).
  for (uint8_t plane = 0; plane < 3; ++plane) {
    if (!(m_planeMask & (1 << plane)))
      continue;
    for (size_t i = 0; i < count; ++i) {
      const auto &p = parts[i];
      if (p.plane != plane)
        continue;
      const double alpha = std::clamp(double(p.alpha), 0.0, 1.0);
      if (alpha < 0.02)
        continue;
      const qreal px = double(p.x) * w;
      const qreal py = double(p.y) * h;
      const qreal sz = std::max(4.0, baseDim * double(p.scale));
      const int variant = int(p.variant & 3u);

      if (preset.style == ParticleStyle::Rain) {
        QColor col = QColor::fromRgba(preset.paletteArgb[size_t(variant)]);
        col.setAlphaF(alpha * 0.85);
        painter->setPen(QPen(col, std::max(1.2, 0.9 + double(p.z) * 1.6)));
        painter->drawLine(QPointF(px, py), QPointF(px - sz * 0.35, py + sz * 2.4));
        continue;
      }

      // Halo de profundidade (só nos perfis que permitem brilho): mais forte na frente.
      if (q.allowGlow && plane > 0) {
        painter->setOpacity(alpha * (plane == 2 ? 0.34 : 0.20));
        const qreal gs = sz * (plane == 2 ? 2.6 : 2.0);
        painter->drawImage(QRectF(px - gs * 0.5, py - gs * 0.5, gs, gs), m_glow[variant]);
      }

      const QImage *sprite = nullptr;
      if (preset.style == ParticleStyle::Snow)
        sprite = plane == 0 ? &m_snowFar : (plane == 1 ? &m_snowMid : &m_snowNear);
      else if (preset.style == ParticleStyle::Bubble)
        sprite = &m_bubble;
      else if (preset.style == ParticleStyle::Bokeh)
        sprite = &m_bokeh;
      else if (preset.style == ParticleStyle::Spark)
        sprite = &m_spark;

      if (sprite && !sprite->isNull()) {
        // Núcleo colorido sempre visível sob o sprite (suave demais sozinho).
        painter->setOpacity(alpha * 0.8);
        const qreal cs = sz * 0.55;
        painter->drawImage(QRectF(px - cs * 0.5, py - cs * 0.5, cs, cs), m_glow[variant]);
      }
      painter->setOpacity(alpha);
      if (sprite && !sprite->isNull()) {
        if (preset.style == ParticleStyle::Snow && plane == 2) {
          painter->save();
          painter->translate(px, py);
          painter->rotate(double(p.rotation) * 57.2957795);
          painter->drawImage(QRectF(-sz * 0.5, -sz * 0.5, sz, sz), *sprite);
          painter->restore();
        } else {
          painter->drawImage(QRectF(px - sz * 0.5, py - sz * 0.5, sz, sz), *sprite);
        }
      } else {
        // Brasas e esporos: núcleo colorido com halo próprio da paleta.
        const qreal es = sz * 0.9;
        painter->drawImage(QRectF(px - es * 0.5, py - es * 0.5, es, es), m_glow[variant]);
      }
    }
  }
  painter->setOpacity(1.0);
}
