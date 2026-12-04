#pragma once

#include <QHash>
#include <QJsonDocument>
#include <QObject>
#include <QSet>
#include <QStringList>
#include <QTimer>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>
#include <functional>

// 0.22.0: cidade, país e gêneros dos artistas da fila, para a pesquisa da fila.
// Fonte: MusicBrainz, um artista por vez pelo throttle comum (1,25 s). Identidade pelo link
// Spotify→MusicBrainz; sem link, busca por nome só quando há um único cadastro com esse nome
// (homônimos ficam sem origem). Cache privado e descartável, fora do backup: até 5.000
// artistas, 180 dias (30 dias para "não encontrado"). Nada disso roda no áudio.
class ArtistOrigins : public QObject {
  Q_OBJECT
  Q_PROPERTY(int revision READ revision NOTIFY changed)
  Q_PROPERTY(QString status READ status NOTIFY changed)
  Q_PROPERTY(bool busy READ busy NOTIFY changed)

public:
  using Fetch = std::function<void(const QUrl &, std::function<void(int, const QJsonDocument &)>, std::function<bool()>)>;
  ArtistOrigins(Fetch fetch, const QString &file, QObject *parent = nullptr);
  ~ArtistOrigins() override;

  // Artistas da fila na ordem da fila: [{id, name}]. Substitui o pedido anterior; o que já
  // estiver no cache não é consultado de novo.
  Q_INVOKABLE void request(const QVariantList &artists);
  // {genres, city, country (código ISO ou nome), countryName (português), known}
  Q_INVOKABLE QVariantMap origin(const QString &artistId) const;

  int revision() const { return m_revision; }
  QString status() const { return m_status; }
  bool busy() const { return !m_active.isEmpty(); }

  // Usado pelos testes e pela leitura das respostas.
  struct Record {
    QString name, genres, city, country;
    qint64 at = 0;
    bool found = false;
  };
  static Record fromArtist(const QJsonObject &artist, const QString &name);
  static QString uniqueByName(const QJsonDocument &search, const QString &name, QJsonObject *artist);

signals:
  void changed();

private:
  void next();
  void finish(const QString &id, const Record &record, bool cache);
  void updateStatus();
  void load();
  void scheduleSave();
  void saveNow(bool wait);

  Fetch m_fetch;
  QString m_file;
  QHash<QString, Record> m_cache;
  QStringList m_pending, m_wanted;
  QHash<QString, QString> m_names;
  QSet<QString> m_failed;
  QString m_active;
  int m_generation = 0;
  int m_revision = 0;
  QString m_status;
  QTimer m_save;
};
