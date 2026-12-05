#pragma once

#include "queue/QueueSearch.hpp"

#include <QObject>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

class ArtistOrigins;

// 0.22.0: pesquisa instantânea da fila (Windows). O índice fica no núcleo C++ compartilhado
// (src/queue/QueueSearch) e é refeito só quando a fila ou a origem dos artistas muda; cada tecla
// percorre até 500 linhas já dobradas, sem rede, banco ou trabalho no áudio.
class QueueSearchModel : public QObject {
  Q_OBJECT
  Q_PROPERTY(int revision READ revision NOTIFY changed)
  Q_PROPERTY(QString originStatus READ originStatus NOTIFY changed)
  Q_PROPERTY(int size READ size NOTIFY changed)
  Q_PROPERTY(bool originsBusy READ originsBusy NOTIFY changed)

public:
  explicit QueueSearchModel(ArtistOrigins *origins, QObject *parent = nullptr);

  // Linhas da fila na ordem exibida: [{title, artists, album, artistId, artistIds, artistNames, genre}]
  // (artistIds/artistNames separados por quebra de linha: todos os artistas creditados, 0.22.1).
  // `fetchOrigins` pede ao MusicBrainz a origem dos artistas ainda desconhecidos (em lotes, em
  // segundo plano).
  Q_INVOKABLE void setEntries(const QVariantList &rows, bool fetchOrigins);
  // [{index, fields, detail}] na ordem da fila. fields: 1 música, 2 artista, 4 álbum, 8 gênero,
  // 16 cidade, 32 país. detail: cidade · país · gênero conhecidos do artista.
  Q_INVOKABLE QVariantList search(const QString &text, int limit = 500) const;
  Q_INVOKABLE QString countryName(const QString &codeOrName) const;

  int revision() const { return m_revision; }
  QString originStatus() const;
  bool originsBusy() const;
  int size() const { return int(m_index.size()); }

signals:
  void changed();

private:
  void rebuild();
  static QList<QPair<QString, QString>> artistCredits(const QVariantMap &row);

  ArtistOrigins *m_origins;
  QVariantList m_rows;
  QStringList m_details;
  tonal::queue::SearchIndex m_index;
  int m_revision = 0;
};
