// Ciclo completo do backup no Google Drive contra um Drive falso em 127.0.0.1: dois aparelhos (duas
// bibliotecas em pastas temporárias) listam, baixam, mesclam, restauram e enviam pelo mesmo protocolo
// HTTP do Drive real (listagem do appDataFolder, alt=media e envio resumable). Sem conta Google.
#include "MusicCompanion.h"
#include "sync/DriveSync.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QThread>
#include <QUrl>
#include <QUrlQuery>

#include <functional>
#include <iostream>
#include <stdexcept>

namespace {

int failures = 0;
int checks = 0;

void expect(bool ok, const char *what) {
    ++checks;
    if (!ok) {
        ++failures;
        std::cerr << "FALHOU: " << what << '\n';
    }
}

bool waitFor(const std::function<bool()> &condition, int ms) {
    QElapsedTimer timer;
    timer.start();
    while (!condition() && timer.elapsed() < ms) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QThread::msleep(2);
    }
    return condition();
}

// Drive mínimo: arquivos do appDataFolder, sessões de envio resumable e contadores de pedidos.
class FakeDrive : public QObject {
public:
    struct File { QString name; QByteArray data; };
    QMap<QString, File> files;
    QMap<QString, QString> sessions;  // sessão → id do arquivo (vazio = criar)
    QMap<QString, QString> pendingNames;
    int puts = 0, lists = 0, downloads = 0, nextId = 1;
    bool failUploads = false;
    QTcpServer server;

    FakeDrive() {
        server.listen(QHostAddress::LocalHost, 0);
        connect(&server, &QTcpServer::newConnection, this, [this] {
            while (server.hasPendingConnections()) {
                QTcpSocket *socket = server.nextPendingConnection();
                auto buffer = std::make_shared<QByteArray>();
                connect(socket, &QTcpSocket::readyRead, this, [this, socket, buffer] {
                    buffer->append(socket->readAll());
                    const int end = buffer->indexOf("\r\n\r\n");
                    if (end < 0) return;
                    const QByteArray head = buffer->left(end);
                    qsizetype length = 0;
                    for (const auto &line : head.split('\n'))
                        if (line.toLower().startsWith("content-length:")) length = line.mid(15).trimmed().toLongLong();
                    if (buffer->size() < end + 4 + length) return;
                    const QByteArray body = buffer->mid(end + 4, length);
                    const auto first = head.left(head.indexOf('\r')).split(' ');
                    buffer->clear();
                    respond(socket, first.value(0), QUrl(QString::fromLatin1(first.value(1))), body);
                });
                connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
            }
        });
    }
    QString base() const { return QStringLiteral("http://127.0.0.1:%1").arg(server.serverPort()); }

    void reply(QTcpSocket *socket, int status, const QByteArray &body, const QByteArray &extra = {}) {
        socket->write("HTTP/1.1 " + QByteArray::number(status) + " X\r\nContent-Length: " + QByteArray::number(body.size()) +
                      "\r\nConnection: close\r\n" + extra + "\r\n" + body);
        socket->disconnectFromHost();
    }

    void respond(QTcpSocket *socket, const QByteArray &method, const QUrl &url, const QByteArray &body) {
        const QString path = url.path();
        const QUrlQuery query(url);
        if (method == "GET" && path == "/drive/v3/files") {
            ++lists;
            QJsonArray list;
            for (auto it = files.cbegin(); it != files.cend(); ++it)
                list.append(QJsonObject{{"id", it.key()}, {"name", it->name}, {"size", QString::number(it->data.size())}});
            reply(socket, 200, QJsonDocument(QJsonObject{{"files", list}}).toJson());
            return;
        }
        if (method == "GET" && path.startsWith("/drive/v3/files/") && query.queryItemValue("alt") == "media") {
            ++downloads;
            const QString id = path.mid(16);
            if (!files.contains(id)) { reply(socket, 404, "{}"); return; }
            reply(socket, 200, files.value(id).data);
            return;
        }
        if ((method == "POST" || method == "PATCH") && path.startsWith("/upload/drive/v3/files")) {
            if (failUploads) { reply(socket, 503, "{\"error\":{\"message\":\"indisponivel\"}}"); return; }
            const QString id = path.mid(QStringLiteral("/upload/drive/v3/files").size()).remove('/');
            if (method == "PATCH" && !files.contains(id)) { reply(socket, 404, "{}"); return; }
            const QString session = QString::number(nextId++);
            sessions[session] = id;
            if (method == "POST") pendingNames[session] = QJsonDocument::fromJson(body).object().value("name").toString();
            reply(socket, 200, "", "Location: " + base().toLatin1() + "/upload/session/" + session.toLatin1() + "\r\n");
            return;
        }
        if (method == "PUT" && path.startsWith("/upload/session/")) {
            ++puts;
            const QString session = path.mid(16);
            QString id = sessions.value(session);
            if (id.isEmpty()) {
                id = QStringLiteral("file-%1").arg(nextId++);
                files[id].name = pendingNames.value(session);
            }
            files[id].data = body;
            reply(socket, 200, QJsonDocument(QJsonObject{{"id", id}}).toJson());
            return;
        }
        reply(socket, 404, "{}");
    }
};

QVariantMap track(const QString &id, const QString &title) {
    return {{"provider", "Spotify"}, {"id", id}, {"uri", "spotify:track:" + id}, {"title", title}, {"artist", "Artista " + id}};
}

bool hasFavorite(MusicCompanion &music, const QString &id) {
    for (const auto &value : music.favorites())
        if (value.toMap().value("id").toString() == id) return true;
    return false;
}

QStringList playlistNames(MusicCompanion &music) {
    QStringList names;
    for (const auto &value : music.playlists()) names << value.toMap().value("name").toString();
    names.sort();
    return names;
}

bool cycle(DriveSync &sync, const char *what) {
    sync.syncNow();
    const bool done = waitFor([&] { return !sync.busy(); }, 30000);
    const bool ok = done && !sync.status().contains(QStringLiteral("Nova tentativa"));
    if (!ok) std::cerr << what << ": " << sync.status().toStdString() << '\n';
    // A restauração grava pela thread de disco; deixa os sinais pendentes chegarem.
    waitFor([] { return false; }, 150);
    return ok;
}

}  // namespace

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("Tonal"));
    FakeDrive drive;
    expect(drive.server.isListening(), "Drive falso escutando");

    // Formato .z compartilhado com o Android.
    QByteArray text = QByteArray("{\"format\":\"tonal-sync\"}\n").repeated(1000), back;
    const QByteArray packed = DriveSync::pack(text);
    expect(DriveSync::unpack(packed, back, 1 << 20) && back == text, ".z ida e volta");
    expect(!DriveSync::unpack(packed, back, 100), ".z acima do limite declarado é recusado");
    expect(!DriveSync::unpack(packed.left(packed.size() / 2), back, 1 << 20), ".z truncado é recusado");
    expect(!DriveSync::unpack(QByteArray("ab"), back, 1 << 20), ".z curto demais é recusado");
    expect(DriveSync::filePrefix("tonalify") == "tonal-sync-v1-tonalify-device-", "prefixo dos arquivos");

    QTemporaryDir pc, phone;
    expect(pc.isValid() && phone.isValid(), "pastas temporárias");
    MusicCompanion a(nullptr, pc.path()), b(nullptr, phone.path());
    DriveSync syncA(&a), syncB(&b);
    syncA.useTestServer(drive.base(), "teste@example.com");
    syncB.useTestServer(drive.base(), "teste@example.com");

    // Aparelho A: duas faixas, uma favorita, uma playlist e o fundo das letras.
    a.rememberTracks({track("t1", "Um"), track("t2", "Dois")});
    a.setFavorite(track("t1", "Um"), true);
    const QString mixA = a.createPlaylist("Mix do PC");
    a.addToPlaylist(mixA, track("t1", "Um"));
    a.addToPlaylist(mixA, track("t2", "Dois"));
    a.setLyricStyle("lyricColor", "#12AB34");
    expect(cycle(syncA, "primeiro backup do PC"), "primeiro backup do PC");
    expect(drive.files.size() == 1 && drive.puts == 1, "PC envia um arquivo próprio");
    expect(drive.files.first().name.startsWith("tonal-sync-v1-tonalify-device-") && drive.files.first().name.endsWith(".z"),
           "nome do arquivo no appDataFolder");

    // Aparelho B: outra favorita e outra playlist; recebe tudo do PC sem perder o que é dele.
    b.rememberTracks({track("t3", "Três")});
    b.setFavorite(track("t3", "Três"), true);
    const QString mixB = b.createPlaylist("Mix do celular");
    b.addToPlaylist(mixB, track("t3", "Três"));
    expect(cycle(syncB, "primeiro ciclo do celular"), "primeiro ciclo do celular");
    expect(drive.files.size() == 2, "cada aparelho tem o próprio arquivo");
    expect(hasFavorite(b, "t1") && hasFavorite(b, "t3"), "celular recebe a favorita do PC e mantém a dele");
    expect(playlistNames(b) == QStringList({"Mix do PC", "Mix do celular"}), "celular tem as duas playlists");
    expect(b.lyricStyle().value("lyricColor").toString().compare("#12AB34", Qt::CaseInsensitive) == 0, "preferência do PC chega ao celular");
    expect(b.playlistTracks(mixA).size() == 2, "playlist do PC chega com as músicas");

    // PC recebe o que veio do celular.
    expect(cycle(syncA, "segundo ciclo do PC"), "segundo ciclo do PC");
    expect(hasFavorite(a, "t1") && hasFavorite(a, "t3"), "PC recebe a favorita do celular");
    expect(playlistNames(a) == QStringList({"Mix do PC", "Mix do celular"}), "PC tem as duas playlists");

    // Sem mudanças: o ciclo não reenvia o mesmo arquivo.
    const int putsBefore = drive.puts;
    expect(cycle(syncA, "ciclo sem mudanças"), "ciclo sem mudanças");
    expect(drive.puts == putsBefore, "sem mudanças, nada é reenviado");

    // Exclusão explícita no PC chega ao celular (lápide), sem apagar o resto.
    a.setFavorite(track("t1", "Um"), false);
    expect(cycle(syncA, "PC envia a exclusão"), "PC envia a exclusão");
    expect(cycle(syncB, "celular recebe a exclusão"), "celular recebe a exclusão");
    expect(!hasFavorite(b, "t1") && hasFavorite(b, "t3"), "favorita removida no PC sai do celular; a outra fica");

    // Falha no envio: o ciclo termina com erro e a próxima tentativa conclui sem perder nada.
    b.setFavorite(track("t2", "Dois"), true);
    drive.failUploads = true;
    syncB.syncNow();
    waitFor([&] { return !syncB.busy(); }, 30000);
    expect(syncB.status().contains("Nova tentativa"), "falha do Drive vira erro com nova tentativa");
    drive.failUploads = false;
    expect(cycle(syncB, "nova tentativa do celular"), "nova tentativa do celular");
    expect(cycle(syncA, "PC depois da falha"), "PC depois da falha");
    expect(hasFavorite(a, "t2"), "favorita feita durante a falha chega ao PC");

    // Reinstalação: biblioteca nova, mesmo Drive. Recebe tudo, sem lápides apagando nada.
    QTemporaryDir fresh;
    MusicCompanion c(nullptr, fresh.path());
    DriveSync syncC(&c);
    syncC.useTestServer(drive.base(), "teste@example.com");
    expect(cycle(syncC, "aparelho reinstalado"), "aparelho reinstalado");
    expect(hasFavorite(c, "t2") && hasFavorite(c, "t3") && !hasFavorite(c, "t1"), "reinstalação recebe as favoritas atuais");
    expect(playlistNames(c) == QStringList({"Mix do PC", "Mix do celular"}), "reinstalação recebe as playlists");
    expect(c.lyricStyle().value("lyricColor").toString().compare("#12AB34", Qt::CaseInsensitive) == 0, "reinstalação recebe as preferências");
    expect(syncC.devices() == 3, "três aparelhos contados");

    std::cout << checks - failures << '/' << checks << " checagens do ciclo do Drive\n";
    return failures ? 1 : 0;
}
