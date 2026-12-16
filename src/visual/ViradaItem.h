#pragma once
#include <QQuickPaintedItem>
#include <memory>
#include <QElapsedTimer>
#include <QImage>

class ViradaSound;
class ViradaItem : public QQuickPaintedItem {
  Q_OBJECT
public:
  explicit ViradaItem(QQuickItem *parent = nullptr);
  ~ViradaItem() override;
  Q_INVOKABLE void present(int ms, int year, bool particles, int volume, bool christmas);
  Q_INVOKABLE int previewMs() {
    if (!clock.isValid()) clock.start();
    return int(clock.elapsed())-10000;
  }
  Q_INVOKABLE void clear();
  void paint(QPainter *painter) override;
private:
  std::unique_ptr<ViradaSound> sound;
  int elapsed = -10001, newYear = 2027;
  bool fireworks = false, natal = false;
  QElapsedTimer clock;
  QImage atlas;
  void paintChristmas(QPainter *painter);
};
