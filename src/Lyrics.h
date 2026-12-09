#pragma once

#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QStringList>
#include <QVariantList>

class Player;
class QNetworkAccessManager;
class QNetworkReply;

// Letra da faixa atual. Desde a 0.24.0 a busca é a do motor compartilhado (src/lyrics): LRCLIB com
// validação de artista (apelidos e grafia nativa), título, versão e duração, depois as fontes herdadas.
// Só busca enquanto a tela de letra está aberta (active), para não mandar o nome de cada música tocada.
// Guarda as últimas letras só em memória.
class Lyrics : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)
    Q_PROPERTY(Status status READ status NOTIFY changed)
    Q_PROPERTY(QString providerLabel READ providerLabel NOTIFY changed)
    Q_PROPERTY(QString providerId READ providerId NOTIFY changed)
    // Linhas como { time (ms, -1 na letra sem sincronia), text }. Texto vazio = trecho instrumental.
    Q_PROPERTY(QVariantList lines READ lines NOTIFY changed)

public:
    enum Status { Idle, Loading, Synced, Plain, Instrumental, NotFound, Error };
    Q_ENUM(Status)

    Lyrics(QNetworkAccessManager *nam, Player *player, QObject *parent = nullptr);

    bool active() const { return m_active; }
    void setActive(bool active);
    Status status() const { return m_status; }
    QString providerLabel() const { return m_providerLabel; }
    QString providerId() const { return m_providerId; }
    QVariantList lines() const { return m_lines; }

    // Índice da linha que está tocando em positionMs (-1 antes da primeira).
    Q_INVOKABLE int lineAt(int positionMs) const;
    // Início da linha em ms (-1 se não houver).
    Q_INVOKABLE int lineTime(int index) const;
    Q_INVOKABLE void retry();
    Q_INVOKABLE void reload();

signals:
    void activeChanged();
    void changed();

private:
    struct Entry
    {
        Status status = NotFound;
        QString providerLabel = QStringLiteral("LRCLIB");
        QString providerId = QStringLiteral("lrclib");
        QList<int> times;
        QStringList texts;
    };

    void load();
    Entry entryFromMatch(const QString &providerLabel, bool instrumental, const QString &synced, const QString &plain) const;
    void cacheAndShow(const Entry &entry);
    void show(const Entry &entry);

    QNetworkAccessManager *m_nam;
    Player *m_player;
    bool m_active = false;
    int m_serial = 0;
    int m_retries = 0;


    QString m_trackUri;   // faixa das linhas mostradas (ou da busca em andamento)
    Status m_status = Idle;
    QString m_providerLabel = QStringLiteral("LRCLIB");
    QString m_providerId = QStringLiteral("lrclib");
    QVariantList m_lines;
    QList<int> m_times;

    QHash<QString, Entry> m_cache;
    QStringList m_cacheOrder;
};
