#include "LivingSceneItem.h"
#include "LivingSceneController.h"
#include <QPainter>
#include <QQuickWindow>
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
  connect(this, &QQuickItem::windowChanged, this, &LivingSceneItem::updateClock);
}

void LivingSceneItem::setController(QObject *c) {
  if (m_controller == c)
    return;
  if (m_controller)
    disconnect(m_controller, nullptr, this, nullptr);
  m_controller = c;
  if (auto *ctrl = qobject_cast<LivingSceneController *>(m_controller)) {
    connect(ctrl, &LivingSceneController::settingsChanged, this, [this, ctrl] {
      m_localEngine.setSettings(ctrl->engine().settings());
      updateClock();
      update();
    });
    m_localEngine.setSettings(ctrl->engine().settings());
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
  emit activeChanged();
  updateClock();
}

void LivingSceneItem::syncPreset() {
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
                         (m_playing || m_localEngine.settings().touchInteraction);
  if (shouldRun) {
    const int fps = m_playing ? q.targetFps : std::min(q.targetFps, 30);
    const int interval = std::max(16, 1000 / std::max(1, fps));
    if (m_timer.interval() != interval)
      m_timer.setInterval(interval);
    if (!m_timer.isActive()) {
      m_lastTickMs = m_elapsed.elapsed();
      m_timer.start();
    }
  } else {
    m_timer.stop();
  }
}

void LivingSceneItem::onTick() {
  const qint64 now = m_elapsed.elapsed();
  const float dt = std::clamp(float(now - m_lastTickMs) / 1000.0f, 0.004f, 0.05f);
  m_lastTickMs = now;
  const qint64 t0 = m_elapsed.nsecsElapsed();
  if (auto *ctrl = qobject_cast<LivingSceneController *>(m_controller)) {
    ctrl->stepFrame(dt, 0.0f, false, m_sampleRate, m_sourcePermitted);
    m_localEngine.setSettings(ctrl->engine().settings());
  }
  m_localEngine.step(dt, now);
  update();
  const float workMs = float(m_elapsed.nsecsElapsed() - t0) / 1e6f;
  m_localEngine.reportFrameMetric(workMs, dt > 0.045f, now);
  updateClock();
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

void LivingSceneItem::paint(QPainter *painter) {
  const auto q = m_localEngine.quality();
  const size_t count = m_localEngine.activeParticleCount();
  if (count == 0 || m_localEngine.preset().style == ParticleStyle::None || width() <= 1 || height() <= 1)
    return;
  loadSprites();

  const auto &preset = m_localEngine.preset();
  const auto &parts = m_localEngine.particles();
  const qreal w = width(), h = height();
  const qreal baseDim = std::min(w, h) * 0.024 * double(q.renderScale);

  painter->setRenderHint(QPainter::SmoothPixmapTransform, q.allowBlur);
  painter->setRenderHint(QPainter::Antialiasing, true);

  // Renderização em lote por plano de profundidade (0 fundo -> 1 meio -> 2 frente).
  for (uint8_t plane = 0; plane < 3; ++plane) {
    for (size_t i = 0; i < count; ++i) {
      const auto &p = parts[i];
      if (p.plane != plane)
        continue;
      const qreal px = double(p.x) * w;
      const qreal py = double(p.y) * h;
      const qreal sz = std::max(3.0, baseDim * double(p.scale));
      const uint32_t argb = preset.paletteArgb[p.variant & 3u];
      QColor col = QColor::fromRgba(argb);
      col.setAlphaF(std::clamp(double(p.alpha), 0.05, 0.92));

      if (preset.style == ParticleStyle::Rain) {
        QPen pen(col, std::max(1.0, 0.9 + double(p.z) * 1.1));
        painter->setPen(pen);
        painter->drawLine(QPointF(px, py), QPointF(px - sz * 0.45, py + sz * 1.9));
        continue;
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
        painter->save();
        painter->setOpacity(col.alphaF());
        painter->translate(px, py);
        if (preset.style == ParticleStyle::Snow && plane == 2)
          painter->rotate(double(p.rotation) * 57.2957795);
        painter->drawImage(QRectF(-sz * 0.5, -sz * 0.5, sz, sz), *sprite);
        painter->restore();
      } else {
        painter->setPen(Qt::NoPen);
        painter->setBrush(col);
        painter->drawEllipse(QPointF(px, py), sz * 0.35, sz * 0.35);
      }
    }
  }
}
