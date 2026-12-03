#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QList>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPair>
#include <QPointer>
#include <QTimer>
#include <QUrl>

#include <functional>

class MusicCompanion;
class QTcpServer;
class QTcpSocket;

// Backup no Google Drive do próprio usuário, no estilo do WhatsApp: o usuário informa o e-mail, confirma no
// navegador e o app mantém um arquivo por aparelho na pasta oculta do app (appDataFolder). Cada ciclo mescla
// os arquivos dos outros aparelhos com a biblioteca local (src/sync/SyncBackup) e envia o resultado.
// Desenho e garantias: docs/GOOGLE_DRIVE_SYNC_DESIGN.md.
class DriveSync : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool available READ available CONSTANT)
    Q_PROPERTY(bool connected READ connected NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(bool waitingBrowser READ waitingBrowser NOTIFY changed)
    Q_PROPERTY(QString email READ email NOTIFY changed)
    Q_PROPERTY(QString frequency READ frequency WRITE setFrequency NOTIFY changed)
    Q_PROPERTY(QString status READ status NOTIFY changed)
    Q_PROPERTY(QString lastSync READ lastSync NOTIFY changed)
    Q_PROPERTY(int devices READ devices NOTIFY changed)
public:
    explicit DriveSync(MusicCompanion *music, QObject *parent = nullptr);
    ~DriveSync() override;

    bool available() const;
    bool connected() const { return !m_email.isEmpty(); }
    bool busy() const { return m_busy; }
    bool waitingBrowser() const { return m_server != nullptr; }
    QString email() const { return m_email; }
    QString frequency() const { return m_frequency; }
    void setFrequency(const QString &frequency);
    QString status() const { return m_status; }
    QString lastSync() const;
    int devices() const { return m_devices; }

    Q_INVOKABLE void connectAccount(const QString &email);
    Q_INVOKABLE void cancelConnect();
    Q_INVOKABLE void syncNow();
    Q_INVOKABLE void disconnectAccount();

    // Nome do arquivo deste aparelho no Drive; o Android usa o mesmo formato.
    static QString filePrefix(const QString &module);
    // Formato .z: 4 bytes big-endian com o tamanho original + zlib (o mesmo do qCompress).
    static QByteArray pack(const QByteArray &data);
    static bool unpack(const QByteArray &packed, QByteArray &data, qint64 limit);
    // Testes: servidor falso do Drive em 127.0.0.1 e token fixo, sem navegador nem cofre de credenciais.
    void useTestServer(const QString &base, const QString &email);

signals:
    void changed();

private:
    using Reply = std::function<void(int status, const QByteArray &body, const QByteArray &location)>;
    void setStatus(const QString &text);
    QUrl endpoint(const QString &real) const;
    void loadState();
    void saveState();
    void forgetBase();
    QString folder() const;
    void scheduleCheck();
    bool due() const;

    void finishConnect(const QString &error);
    void handleCallback(QTcpSocket *socket);
    void exchangeCode(const QString &code);

    void withToken(std::function<void(const QString &token, const QString &error)> done);
    void send(const QByteArray &method, const QUrl &url, const QByteArray &body,
              const QList<QPair<QByteArray, QByteArray>> &headers, int timeoutMs, Reply done);

    void listFiles();
    void downloadNext();
    void mergeAndApply();
    void upload(const QByteArray &packed);
    void finishCycle(const QString &error);

    QPointer<MusicCompanion> m_music;
    QNetworkAccessManager m_net;
    QTimer m_timer;
    QString m_module, m_origin, m_email, m_frequency = QStringLiteral("daily"), m_status;
    QString m_lastHistoryEpoch, m_fileId, m_uploadedHash;
    qint64 m_lastSyncAt = 0, m_retryAt = 0;
    int m_devices = 0;
    bool m_busy = false, m_syncedThisLaunch = false, m_pendingApply = false;

    // Autorização em andamento.
    QTcpServer *m_server = nullptr;
    QTimer m_connectTimeout;
    QString m_verifier, m_state, m_redirect, m_typedEmail;

    QString m_access, m_testBase;
    qint64 m_accessExpiry = 0;

    // Ciclo em andamento.
    struct RemoteFile { QString id, name; qint64 size = 0; };
    QList<RemoteFile> m_remoteFiles;
    QList<QByteArray> m_remotes;
    int m_next = 0;
    quint64 m_generation = 0;
};
