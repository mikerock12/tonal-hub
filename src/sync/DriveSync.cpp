#include "sync/DriveSync.h"

#include "GoogleOAuthConfig.h"
#include "MusicCompanion.h"
#include "TokenStore.h"
#include "sync/SyncBackup.hpp"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLocale>
#include <QNetworkReply>
#include <QRandomGenerator>
#include <QSaveFile>
#include <QTcpServer>
#include <QTcpSocket>
#include <QThreadPool>
#include <QUrlQuery>
#include <QUuid>

#include <limits>
#include <memory>
#include <utility>

namespace {

const QString kAuthUrl = QStringLiteral("https://accounts.google.com/o/oauth2/v2/auth");
const QString kTokenUrl = QStringLiteral("https://oauth2.googleapis.com/token");
const QString kRevokeUrl = QStringLiteral("https://oauth2.googleapis.com/revoke");
const QString kFilesUrl = QStringLiteral("https://www.googleapis.com/drive/v3/files");
const QString kUploadUrl = QStringLiteral("https://www.googleapis.com/upload/drive/v3/files");
const QString kAboutUrl = QStringLiteral("https://www.googleapis.com/drive/v3/about");
const QString kScope = QStringLiteral("https://www.googleapis.com/auth/drive.appdata");

constexpr qint64 kDayMs = 24LL * 60 * 60 * 1000;
constexpr qint64 kMaxPacked = 64LL * 1024 * 1024;     // arquivo .z de um aparelho
constexpr qint64 kMaxText = 64LL * 1024 * 1024;       // limite do SyncCodec
constexpr int kMaxDevices = 32;

QString moduleName() {
    return QCoreApplication::applicationName() == QStringLiteral("IndieTonal") ? QStringLiteral("indie")
                                                                                 : QStringLiteral("tonalify");
}

QString secretName(const QString &module) { return QStringLiteral("GoogleDrive/") + module; }

QString randomToken(int length) {
    static const char alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-._~";
    QString out;
    out.reserve(length);
    for (int i = 0; i < length; ++i)
        out += QChar(alphabet[QRandomGenerator::system()->bounded(int(sizeof alphabet - 1))]);
    return out;
}

QString errorText(int status, const QByteArray &body) {
    const auto doc = QJsonDocument::fromJson(body).object();
    QString message = doc.value("error").isObject() ? doc.value("error").toObject().value("message").toString()
                                                    : doc.value("error_description").toString(doc.value("error").toString());
    if (status == 0) return QStringLiteral("Sem conexão com o Google");
    if (status == 403 && message.contains("storage", Qt::CaseInsensitive)) return QStringLiteral("Google Drive sem espaço");
    if (status == 429 || status == 503) return QStringLiteral("Google Drive ocupado; nova tentativa mais tarde");
    return message.isEmpty() ? QStringLiteral("Google Drive respondeu HTTP %1").arg(status)
                             : QStringLiteral("Google Drive: %1").arg(message.left(160));
}

QString hashOf(const QByteArray &data) {
    return QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex());
}

}  // namespace

DriveSync::DriveSync(MusicCompanion *music, QObject *parent)
    : QObject(parent), m_music(music), m_module(moduleName()) {
    loadState();
    m_status = connected() ? QStringLiteral("Backup ligado") : QStringLiteral("Backup no Google Drive desligado");
    if (m_music)
        connect(m_music, &MusicCompanion::manualRestoreFinished, this, [this] {
            // A biblioteca restaurada não conhece o que foi mesclado antes: sem base, nada vira exclusão.
            forgetBase();
            m_syncedThisLaunch = false;
            scheduleCheck();
        });
    m_timer.setInterval(60 * 1000);
    connect(&m_timer, &QTimer::timeout, this, [this] { if (due()) syncNow(); });
    m_timer.start();
    m_connectTimeout.setSingleShot(true);
    m_connectTimeout.setInterval(5 * 60 * 1000);
    connect(&m_connectTimeout, &QTimer::timeout, this, [this] { finishConnect(QStringLiteral("Tempo de confirmação esgotado")); });
    scheduleCheck();
}

DriveSync::~DriveSync() { ++m_generation; }

void DriveSync::useTestServer(const QString &base, const QString &email) {
    m_testBase = base;
    m_email = email;
    m_access = QStringLiteral("token-de-teste");
    m_accessExpiry = std::numeric_limits<qint64>::max();
    m_frequency = QStringLiteral("manual");
    emit changed();
}

QUrl DriveSync::endpoint(const QString &real) const {
    if (m_testBase.isEmpty()) return QUrl(real);
    return QUrl(m_testBase + QUrl(real).path());
}

bool DriveSync::available() const {
    if (!m_testBase.isEmpty()) return true;
#ifdef _WIN32
    return !QStringLiteral(TONAL_GOOGLE_CLIENT_ID).isEmpty();
#else
    return false;  // sem cofre de credenciais fora do Windows
#endif
}

QString DriveSync::filePrefix(const QString &module) { return QStringLiteral("tonal-sync-v1-%1-device-").arg(module); }

QByteArray DriveSync::pack(const QByteArray &data) { return qCompress(data, 9); }

bool DriveSync::unpack(const QByteArray &packed, QByteArray &data, qint64 limit) {
    if (packed.size() < 4) return false;
    const auto *p = reinterpret_cast<const unsigned char *>(packed.constData());
    const quint32 declared = (quint32(p[0]) << 24) | (quint32(p[1]) << 16) | (quint32(p[2]) << 8) | quint32(p[3]);
    if (declared == 0 || qint64(declared) > limit) return false;
    data = qUncompress(packed);
    return data.size() == qsizetype(declared);
}

QString DriveSync::folder() const {
    return m_music ? QDir(m_music->storageFolder()).filePath(QStringLiteral("drive-sync")) : QString();
}

void DriveSync::loadState() {
    QFile file(QDir(folder()).filePath(QStringLiteral("state.json")));
    QJsonObject state;
    if (file.open(QIODevice::ReadOnly) && file.size() < 1024 * 1024) state = QJsonDocument::fromJson(file.readAll()).object();
    m_origin = state.value("origin").toString();
    if (m_origin.size() < 8 || m_origin.size() > 64) m_origin = QUuid::createUuid().toString(QUuid::Id128).left(20);
    m_email = state.value("email").toString();
    const auto frequency = state.value("frequency").toString();
    if (QStringList{"open", "daily", "weekly", "manual"}.contains(frequency)) m_frequency = frequency;
    m_lastSyncAt = qint64(state.value("lastSyncAt").toDouble());
    m_lastHistoryEpoch = state.value("lastHistoryEpoch").toString();
    m_fileId = state.value("fileId").toString();
    m_uploadedHash = state.value("uploadedHash").toString();
    m_devices = state.value("devices").toInt();
    m_pendingApply = state.value("pendingApply").toBool();
    // Sem o refresh token no cofre (outro usuário do Windows, credencial apagada) o backup volta a desligado.
    if (!m_email.isEmpty() && !TokenStore::readSecret(secretName(m_module))) m_email.clear();
}

void DriveSync::saveState() {
    QDir().mkpath(folder());
    QJsonObject state{{"origin", m_origin},
                      {"email", m_email},
                      {"frequency", m_frequency},
                      {"lastSyncAt", double(m_lastSyncAt)},
                      {"lastHistoryEpoch", m_lastHistoryEpoch},
                      {"fileId", m_fileId},
                      {"uploadedHash", m_uploadedHash},
                      {"devices", m_devices},
                      {"pendingApply", m_pendingApply}};
    QSaveFile file(QDir(folder()).filePath(QStringLiteral("state.json")));
    if (file.open(QIODevice::WriteOnly)) {
        file.write(QJsonDocument(state).toJson(QJsonDocument::Compact));
        file.commit();
    }
}

void DriveSync::forgetBase() {
    QFile::remove(QDir(folder()).filePath(QStringLiteral("base.z")));
    m_lastHistoryEpoch.clear();
    m_uploadedHash.clear();
    saveState();
}

void DriveSync::setStatus(const QString &text) {
    m_status = text;
    emit changed();
}

void DriveSync::setFrequency(const QString &frequency) {
    if (!QStringList{"open", "daily", "weekly", "manual"}.contains(frequency) || frequency == m_frequency) return;
    m_frequency = frequency;
    saveState();
    emit changed();
}

QString DriveSync::lastSync() const {
    if (m_lastSyncAt <= 0) return {};
    const auto at = QDateTime::fromMSecsSinceEpoch(m_lastSyncAt).toLocalTime();
    return QLocale(QLocale::Portuguese, QLocale::Brazil).toString(at, QStringLiteral("dd/MM/yyyy HH:mm"));
}

void DriveSync::scheduleCheck() {
    QPointer<DriveSync> self(this);
    QTimer::singleShot(20 * 1000, this, [self] { if (self && self->due()) self->syncNow(); });
}

bool DriveSync::due() const {
    if (!connected() || m_busy || !available() || !m_music) return false;
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (now < m_retryAt) return false;
    if (m_pendingApply && !m_music->playing()) return true;  // falta aplicar o que veio de outros aparelhos
    if (m_frequency == QStringLiteral("manual")) return false;
    if (m_frequency == QStringLiteral("open")) return !m_syncedThisLaunch;
    const qint64 interval = m_frequency == QStringLiteral("weekly") ? 7 * kDayMs : kDayMs;
    return now - m_lastSyncAt >= interval || m_lastSyncAt > now;  // relógio voltou: sincroniza
}

// ---------- Autorização (OAuth 2.0 para apps instalados: PKCE + retorno em 127.0.0.1) ----------

void DriveSync::connectAccount(const QString &typed) {
    if (!available() || m_server || m_busy) return;
    const QString email = typed.trimmed();
    if (!email.contains('@') || email.size() > 254) {
        setStatus(QStringLiteral("Informe um e-mail do Google válido."));
        return;
    }
    m_server = new QTcpServer(this);
    if (!m_server->listen(QHostAddress::LocalHost, 0)) {
        m_server->deleteLater();
        m_server = nullptr;
        setStatus(QStringLiteral("Não foi possível abrir a confirmação local."));
        return;
    }
    connect(m_server, &QTcpServer::newConnection, this, [this] {
        while (m_server && m_server->hasPendingConnections()) {
            QTcpSocket *socket = m_server->nextPendingConnection();
            connect(socket, &QTcpSocket::readyRead, this, [this, socket] { handleCallback(socket); });
            connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
        }
    });
    m_typedEmail = email;
    m_verifier = randomToken(64);
    m_state = randomToken(24);
    m_redirect = QStringLiteral("http://127.0.0.1:%1").arg(m_server->serverPort());
    const QByteArray challenge = QCryptographicHash::hash(m_verifier.toLatin1(), QCryptographicHash::Sha256)
                                     .toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
    QUrlQuery query;
    query.addQueryItem("client_id", QStringLiteral(TONAL_GOOGLE_CLIENT_ID));
    query.addQueryItem("redirect_uri", m_redirect);
    query.addQueryItem("response_type", "code");
    query.addQueryItem("scope", kScope);
    query.addQueryItem("code_challenge", QString::fromLatin1(challenge));
    query.addQueryItem("code_challenge_method", "S256");
    query.addQueryItem("state", m_state);
    query.addQueryItem("login_hint", email);
    query.addQueryItem("access_type", "offline");
    query.addQueryItem("prompt", "consent");
    QUrl url(kAuthUrl);
    url.setQuery(query);
    m_connectTimeout.start();
    if (!QDesktopServices::openUrl(url)) {
        finishConnect(QStringLiteral("Não foi possível abrir o navegador"));
        return;
    }
    setStatus(QStringLiteral("Confirme no navegador o acesso de %1 ao Google Drive…").arg(email));
}

void DriveSync::cancelConnect() { if (m_server) finishConnect(QStringLiteral("Conexão cancelada")); }

void DriveSync::finishConnect(const QString &error) {
    m_connectTimeout.stop();
    if (m_server) {
        m_server->close();
        m_server->deleteLater();
        m_server = nullptr;
    }
    m_verifier.clear();
    m_state.clear();
    if (!error.isEmpty()) setStatus(error + QStringLiteral(". O backup no Google Drive continua desligado."));
    else emit changed();
}

void DriveSync::handleCallback(QTcpSocket *socket) {
    if (socket->bytesAvailable() > 16 * 1024) { socket->abort(); return; }
    if (!socket->canReadLine()) return;
    const QByteArray line = socket->readLine(8 * 1024).trimmed();
    const auto parts = line.split(' ');
    const QUrl target(QString::fromLatin1(parts.value(1)));
    const QUrlQuery query(target);
    auto reply = [socket](int code, const QString &title, const QString &text) {
        const QByteArray html = QStringLiteral(
            "<!doctype html><html lang=\"pt-BR\"><meta charset=\"utf-8\"><title>Tonal</title>"
            "<body style=\"font-family:sans-serif;background:#111;color:#eee;padding:48px\">"
            "<h2>%1</h2><p>%2</p></body></html>").arg(title, text).toUtf8();
        socket->write(QStringLiteral("HTTP/1.1 %1 OK\r\nContent-Type: text/html; charset=utf-8\r\nContent-Length: %2\r\n"
                                     "Connection: close\r\nCache-Control: no-store\r\n\r\n").arg(code).arg(html.size()).toLatin1());
        socket->write(html);
        socket->disconnectFromHost();
    };
    if (parts.value(0) != "GET" || target.path() != QStringLiteral("/") || !query.hasQueryItem("state")) {
        reply(404, QStringLiteral("Tonal"), QStringLiteral("Página não encontrada."));
        return;  // favicon e afins: continua esperando o retorno do Google
    }
    if (query.queryItemValue("state") != m_state || m_state.isEmpty()) {
        reply(400, QStringLiteral("Confirmação recusada"), QStringLiteral("Volte ao Tonal e tente de novo."));
        finishConnect(QStringLiteral("Resposta de autorização inválida"));
        return;
    }
    const QString code = query.queryItemValue("code", QUrl::FullyDecoded);
    if (code.isEmpty()) {
        reply(200, QStringLiteral("Acesso não concedido"), QStringLiteral("Você pode fechar esta aba e voltar ao Tonal."));
        finishConnect(QStringLiteral("Acesso ao Google Drive não concedido"));
        return;
    }
    reply(200, QStringLiteral("Tudo certo"), QStringLiteral("O Tonal recebeu a confirmação. Você pode fechar esta aba."));
    m_server->close();  // só um retorno por tentativa
    exchangeCode(code);
}

void DriveSync::exchangeCode(const QString &code) {
    setStatus(QStringLiteral("Confirmando o acesso ao Google Drive…"));
    QUrlQuery form;
    form.addQueryItem("code", code);
    form.addQueryItem("client_id", QStringLiteral(TONAL_GOOGLE_CLIENT_ID));
    form.addQueryItem("client_secret", QStringLiteral(TONAL_GOOGLE_CLIENT_SECRET));
    form.addQueryItem("redirect_uri", m_redirect);
    form.addQueryItem("grant_type", "authorization_code");
    form.addQueryItem("code_verifier", m_verifier);
    const QByteArray body = form.query(QUrl::FullyEncoded).replace("+", "%2B").toLatin1();
    send("POST", QUrl(kTokenUrl), body, {{"Content-Type", "application/x-www-form-urlencoded"}}, 30000,
         [this](int status, const QByteArray &reply, const QByteArray &) {
             const auto doc = QJsonDocument::fromJson(reply).object();
             const QString refresh = doc.value("refresh_token").toString();
             if (status != 200 || refresh.isEmpty()) {
                 finishConnect(errorText(status, reply));
                 return;
             }
             m_access = doc.value("access_token").toString();
             m_accessExpiry = QDateTime::currentMSecsSinceEpoch() + qint64(doc.value("expires_in").toInt(3600) - 120) * 1000;
             // O e-mail exibido é o da conta que o usuário escolheu no Google, não necessariamente o digitado.
             QUrl about(kAboutUrl);
             about.setQuery(QStringLiteral("fields=user(emailAddress)"));
             send("GET", about, {}, {{"Authorization", "Bearer " + m_access.toLatin1()}}, 30000,
                  [this, refresh](int aboutStatus, const QByteArray &aboutReply, const QByteArray &) {
                      QString email = QJsonDocument::fromJson(aboutReply).object().value("user").toObject()
                                          .value("emailAddress").toString();
                      if (aboutStatus != 200 || email.isEmpty()) email = m_typedEmail;
                      if (!TokenStore::writeSecret(secretName(m_module), refresh.toUtf8(), email,
                                                   QStringLiteral("Backup do Tonal no Google Drive"))) {
                          finishConnect(QStringLiteral("Não foi possível guardar o acesso no Gerenciador de Credenciais"));
                          return;
                      }
                      if (email.compare(m_email, Qt::CaseInsensitive) != 0) {
                          forgetBase();  // outra conta: o que foi combinado com a anterior não vale
                          m_fileId.clear();
                      }
                      m_email = email;
                      m_retryAt = 0;
                      saveState();
                      finishConnect({});
                      setStatus(QStringLiteral("Conectado como %1. Fazendo o primeiro backup…").arg(email));
                      syncNow();
                  });
         });
}

void DriveSync::disconnectAccount() {
    if (m_server) finishConnect(QStringLiteral("Conexão cancelada"));
    ++m_generation;  // descarta um ciclo em andamento
    m_busy = false;
    if (const auto refresh = TokenStore::readSecret(secretName(m_module)); refresh && !refresh->isEmpty()) {
        QUrlQuery form;
        form.addQueryItem("token", QString::fromUtf8(*refresh));
        send("POST", QUrl(kRevokeUrl), form.query(QUrl::FullyEncoded).toLatin1(),
             {{"Content-Type", "application/x-www-form-urlencoded"}}, 15000, [](int, const QByteArray &, const QByteArray &) {});
    }
    TokenStore::deleteSecret(secretName(m_module));
    m_email.clear();
    m_access.clear();
    m_accessExpiry = 0;
    m_fileId.clear();
    m_pendingApply = false;
    forgetBase();
    setStatus(QStringLiteral("Backup no Google Drive desligado. Os arquivos já enviados continuam no seu Drive."));
}

void DriveSync::withToken(std::function<void(const QString &, const QString &)> done) {
    if (!m_access.isEmpty() && QDateTime::currentMSecsSinceEpoch() < m_accessExpiry) { done(m_access, {}); return; }
    const auto refresh = TokenStore::readSecret(secretName(m_module));
    if (!refresh || refresh->isEmpty()) { done({}, QStringLiteral("Conecte a conta Google de novo")); return; }
    QUrlQuery form;
    form.addQueryItem("client_id", QStringLiteral(TONAL_GOOGLE_CLIENT_ID));
    form.addQueryItem("client_secret", QStringLiteral(TONAL_GOOGLE_CLIENT_SECRET));
    form.addQueryItem("refresh_token", QString::fromUtf8(*refresh));
    form.addQueryItem("grant_type", "refresh_token");
    const QByteArray body = form.query(QUrl::FullyEncoded).replace("+", "%2B").toLatin1();
    send("POST", endpoint(kTokenUrl), body, {{"Content-Type", "application/x-www-form-urlencoded"}}, 30000,
         [this, done](int status, const QByteArray &reply, const QByteArray &) {
             const auto doc = QJsonDocument::fromJson(reply).object();
             if (status == 200 && !doc.value("access_token").toString().isEmpty()) {
                 m_access = doc.value("access_token").toString();
                 m_accessExpiry = QDateTime::currentMSecsSinceEpoch() + qint64(doc.value("expires_in").toInt(3600) - 120) * 1000;
                 done(m_access, {});
                 return;
             }
             if (doc.value("error").toString() == QStringLiteral("invalid_grant")) {
                 // Acesso revogado na conta Google: desliga sem apagar nada local nem no Drive.
                 TokenStore::deleteSecret(secretName(m_module));
                 m_email.clear();
                 saveState();
                 done({}, QStringLiteral("O acesso ao Google Drive foi revogado. Conecte de novo"));
                 return;
             }
             done({}, errorText(status, reply));
         });
}

void DriveSync::send(const QByteArray &method, const QUrl &url, const QByteArray &body,
                     const QList<QPair<QByteArray, QByteArray>> &headers, int timeoutMs, Reply done) {
    QNetworkRequest request(url);
    for (const auto &[name, value] : headers) request.setRawHeader(name, value);
    request.setTransferTimeout(timeoutMs);
    request.setAttribute(QNetworkRequest::CacheLoadControlAttribute, QNetworkRequest::AlwaysNetwork);
    QNetworkReply *reply = m_net.sendCustomRequest(request, method, body);
    connect(reply, &QNetworkReply::finished, this, [reply, done] {
        reply->deleteLater();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        done(status, reply->readAll(), reply->rawHeader("Location"));
    });
}

// ---------- Ciclo: listar → baixar → exportar → mesclar → restaurar → enviar ----------

void DriveSync::syncNow() {
    if (!connected() || m_busy || !available() || !m_music) return;
    if (m_music->backupBusy() || m_music->syncBusy()) {
        m_retryAt = QDateTime::currentMSecsSinceEpoch() + 60 * 1000;
        setStatus(QStringLiteral("Aguardando o backup local terminar…"));
        return;
    }
    m_busy = true;
    m_remoteFiles.clear();
    m_remotes.clear();
    m_next = 0;
    setStatus(QStringLiteral("Sincronizando com o Google Drive…"));
    const quint64 generation = ++m_generation;
    withToken([this, generation](const QString &, const QString &error) {
        if (generation != m_generation) return;
        if (!error.isEmpty()) { finishCycle(error); return; }
        listFiles();
    });
}

void DriveSync::listFiles() {
    const quint64 generation = m_generation;
    QUrlQuery query;
    query.addQueryItem("spaces", "appDataFolder");
    query.addQueryItem("q", QStringLiteral("name contains '%1' and trashed = false").arg(filePrefix(m_module)));
    query.addQueryItem("fields", "files(id,name,size,modifiedTime)");
    query.addQueryItem("pageSize", "100");
    QUrl url = endpoint(kFilesUrl);
    url.setQuery(query);
    send("GET", url, {}, {{"Authorization", "Bearer " + m_access.toLatin1()}}, 30000,
         [this, generation](int status, const QByteArray &body, const QByteArray &) {
             if (generation != m_generation) return;
             if (status != 200) { finishCycle(errorText(status, body)); return; }
             const QString own = filePrefix(m_module) + m_origin + QStringLiteral(".z");
             for (const auto value : QJsonDocument::fromJson(body).object().value("files").toArray()) {
                 const auto file = value.toObject();
                 RemoteFile remote{file.value("id").toString(), file.value("name").toString(),
                                   file.value("size").toString().toLongLong()};
                 if (remote.id.isEmpty() || !remote.name.startsWith(filePrefix(m_module)) || !remote.name.endsWith(".z")) continue;
                 if (remote.name == own) { m_fileId = remote.id; continue; }  // o próprio arquivo é a base local
                 if (remote.size > kMaxPacked || m_remoteFiles.size() >= kMaxDevices) continue;
                 m_remoteFiles << remote;
             }
             downloadNext();
         });
}

void DriveSync::downloadNext() {
    if (m_next >= m_remoteFiles.size()) { mergeAndApply(); return; }
    const quint64 generation = m_generation;
    const auto file = m_remoteFiles.at(m_next++);
    setStatus(QStringLiteral("Baixando backup de outro aparelho (%1 de %2)…").arg(m_next).arg(m_remoteFiles.size()));
    QUrl url = endpoint(kFilesUrl + "/" + file.id);
    url.setQuery(QStringLiteral("alt=media"));
    send("GET", url, {}, {{"Authorization", "Bearer " + m_access.toLatin1()}}, 180000,
         [this, generation](int status, const QByteArray &body, const QByteArray &) {
             if (generation != m_generation) return;
             if (status != 200) { finishCycle(errorText(status, body)); return; }  // sem o remoto inteiro, não mescla
             QByteArray text;
             if (unpack(body, text, kMaxText)) m_remotes << text;
             else m_remotes << QByteArray("ilegível");  // contado como rejeitado; não interrompe os demais
             downloadNext();
         });
}

void DriveSync::mergeAndApply() {
    const quint64 generation = m_generation;
    setStatus(QStringLiteral("Mesclando com os outros aparelhos…"));
    const bool started = m_music->syncSnapshot([this, guard = QPointer<DriveSync>(this), generation](
                                                   bool ok, const QByteArray &backup, quint64 revision, const QString &error) {
        if (!guard || generation != m_generation) return;
        if (!ok) { finishCycle(error.isEmpty() ? QStringLiteral("Falha ao ler a biblioteca local") : error); return; }
        auto request = std::make_shared<tonal::sync::SyncRequest>();
        request->module = m_module.toStdString();
        request->origin = m_origin.toStdString();
        request->wallMs = QDateTime::currentMSecsSinceEpoch();
        request->localBackup = backup.toStdString();
        request->lastHistoryEpoch = m_lastHistoryEpoch.toStdString();
        QFile baseFile(QDir(folder()).filePath(QStringLiteral("base.z")));
        QByteArray baseText;
        if (baseFile.open(QIODevice::ReadOnly) && unpack(baseFile.readAll(), baseText, kMaxText)) request->base = baseText.toStdString();
        for (const auto &remote : std::as_const(m_remotes)) request->remotes.push_back(remote.toStdString());
        m_remotes.clear();
        const QString safety = QDir(folder()).filePath(QStringLiteral("antes-da-sincronizacao.tonal-backup"));
        QPointer<DriveSync> self(this);
        QThreadPool::globalInstance()->start([self, request, backup, safety, generation, revision] {
            auto report = std::make_shared<tonal::sync::SyncReport>(tonal::sync::synchronize(*request));
            bool safetyOk = true;
            if (report->ok && report->restore) {
                // Cópia do estado local antes de aplicar a mescla, restaurável pelo menu de backup.
                QDir().mkpath(QFileInfo(safety).absolutePath());
                QSaveFile copy(safety);
                safetyOk = copy.open(QIODevice::WriteOnly) && copy.write(backup) == backup.size() && copy.commit();
            }
            QMetaObject::invokeMethod(QCoreApplication::instance(), [self, report, generation, revision, safetyOk] {
                if (!self || generation != self->m_generation) return;
                if (!report->ok) { self->finishCycle(QStringLiteral("Mescla recusada: %1").arg(QString::fromStdString(report->error))); return; }
                self->m_devices = int(report->devices) + 1;
                const QByteArray upload = QByteArray::fromStdString(report->upload);
                const QByteArray packed = pack(upload);
                auto acceptBase = [self, packed, report] {
                    QDir().mkpath(self->folder());
                    QSaveFile baseOut(QDir(self->folder()).filePath(QStringLiteral("base.z")));
                    if (baseOut.open(QIODevice::WriteOnly) && baseOut.write(packed) == packed.size() && baseOut.commit()) {
                        self->m_lastHistoryEpoch = QString::fromStdString(report->historyEpoch);
                        self->m_pendingApply = false;
                    }
                    self->saveState();
                };
                if (!report->restore) {
                    acceptBase();
                    self->upload(packed);
                    return;
                }
                if (!safetyOk || self->m_music->playing()) {
                    // Envia a mescla para o Drive (nada se perde lá) e aplica localmente quando a música pausar.
                    self->m_pendingApply = true;
                    self->saveState();
                    self->upload(packed);
                    return;
                }
                self->setStatus(QStringLiteral("Aplicando o que veio dos outros aparelhos…"));
                const QByteArray merged = QByteArray::fromStdString(report->backup);
                const bool restoring = self->m_music->syncRestore(merged, revision, [self, packed, acceptBase, generation](bool ok, const QString &) {
                    if (!self || generation != self->m_generation) return;
                    if (ok) acceptBase();
                    else { self->m_pendingApply = true; self->saveState(); }  // a biblioteca mudou: tenta no próximo ciclo
                    self->upload(packed);
                });
                if (!restoring) { self->m_pendingApply = true; self->saveState(); self->upload(packed); }
            }, Qt::QueuedConnection);
        });
    });
    if (!started) finishCycle(QStringLiteral("Outro backup local em andamento"));
}

void DriveSync::upload(const QByteArray &packed) {
    const quint64 generation = m_generation;
    const QString hash = hashOf(packed);
    if (!m_fileId.isEmpty() && hash == m_uploadedHash) { finishCycle({}); return; }  // nada novo para enviar
    setStatus(QStringLiteral("Enviando o backup deste aparelho…"));
    const bool create = m_fileId.isEmpty();
    QUrl start = endpoint(create ? kUploadUrl : kUploadUrl + "/" + m_fileId);
    start.setQuery(QStringLiteral("uploadType=resumable"));
    QJsonObject metadata;
    if (create) {
        metadata["name"] = filePrefix(m_module) + m_origin + QStringLiteral(".z");
        metadata["parents"] = QJsonArray{QStringLiteral("appDataFolder")};
    }
    const QList<QPair<QByteArray, QByteArray>> headers{
        {"Authorization", "Bearer " + m_access.toLatin1()},
        {"Content-Type", "application/json; charset=UTF-8"},
        {"X-Upload-Content-Type", "application/octet-stream"},
        {"X-Upload-Content-Length", QByteArray::number(packed.size())}};
    send(create ? "POST" : "PATCH", start, QJsonDocument(metadata).toJson(QJsonDocument::Compact), headers, 30000,
         [this, generation, packed, hash, create](int status, const QByteArray &body, const QByteArray &location) {
             if (generation != m_generation) return;
             if (status == 404 && !create) { m_fileId.clear(); upload(packed); return; }  // apagado no Drive: recria
             if (status != 200 || location.isEmpty()) { finishCycle(errorText(status, body)); return; }
             send("PUT", QUrl(QString::fromLatin1(location)), packed, {{"Content-Type", "application/octet-stream"}}, 300000,
                  [this, generation, hash](int putStatus, const QByteArray &putBody, const QByteArray &) {
                      if (generation != m_generation) return;
                      if (putStatus != 200 && putStatus != 201) { finishCycle(errorText(putStatus, putBody)); return; }
                      const QString id = QJsonDocument::fromJson(putBody).object().value("id").toString();
                      if (!id.isEmpty()) m_fileId = id;
                      m_uploadedHash = hash;
                      finishCycle({});
                  });
         });
}

void DriveSync::finishCycle(const QString &error) {
    m_busy = false;
    m_remoteFiles.clear();
    m_remotes.clear();
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (!error.isEmpty()) {
        m_retryAt = now + 15 * 60 * 1000;
        saveState();
        setStatus(error + QStringLiteral(". Nova tentativa em 15 minutos."));
        return;
    }
    m_retryAt = 0;
    m_lastSyncAt = now;
    m_syncedThisLaunch = true;
    saveState();
    QString text = QStringLiteral("Backup em dia: %1").arg(lastSync());
    if (m_devices > 1) text += QStringLiteral(" • %1 aparelhos").arg(m_devices);
    if (m_pendingApply) text += QStringLiteral(" • o que veio de outros aparelhos entra quando a música pausar");
    setStatus(text);
}
