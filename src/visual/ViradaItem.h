#pragma once
#include <QQuickPaintedItem>
#include <memory>

class ViradaSound;
class ViradaItem : public QQuickPaintedItem {
  Q_OBJECT
public:
  explicit ViradaItem(QQuickItem *parent = nullptr);
  ~ViradaItem() override;
  Q_INVOKABLE void present(int ms, int year, bool particles, int volume);
  Q_INVOKABLE void clear();
  void paint(QPainter *painter) override;
private:
  std::unique_ptr<ViradaSound> sound;
  int elapsed = -10001, newYear = 2027;
  bool fireworks = false;
};
