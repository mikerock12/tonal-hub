#include "AuthManager.h"
#include "LibrespotProcess.h"
#include "Player.h"
#include "DesktopUpdate.h"
#include "SpotifyApi.h"
#include "SpotifyRequestPolicy.h"
#include "playback/ListeningMix.hpp"
#include "playlist/TextPlaylistImport.hpp"
#include <QElapsedTimer>
#include "companion/MusicCompanion.h"
#include "audio/AudioEngine.hpp"
#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QUrlQuery>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QThread>
#include <QTimer>
#include <algorithm>
#include <cstring>
#include <iostream>
#include <limits>
#include <stdexcept>
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif

struct Response {
  int status = 204;
  QByteArray body;
  bool hang = false;
  int delay = 0;
  QByteArray retryAfter = "1";
};
class FakeReply : public QNetworkReply {
public:
  FakeReply(const QNetworkRequest &request, Response response, QObject *parent)
      : QNetworkReply(parent), m_body(response.body) {
    setRequest(request);
    setUrl(request.url());
    setAttribute(QNetworkRequest::HttpStatusCodeAttribute, response.status);
    if (response.status == 429) setRawHeader("Retry-After", response.retryAfter);
    if (response.status >= 400 || response.status == 0)
      setError(ConnectionRefusedError, "simulated response");
    open(QIODevice::ReadOnly);
    if (!response.hang)
      QTimer::singleShot(response.delay, this, [this] { finish(); });
  }
  void abort() override {
    if (isFinished())
      return;
    setAttribute(QNetworkRequest::HttpStatusCodeAttribute, 0);
    setError(OperationCanceledError, "simulated deadline abort");
    finish();
  }
  qint64 bytesAvailable() const override {
    return m_body.size() - m_offset + QIODevice::bytesAvailable();
  }
  bool isSequential() const override { return true; }

protected:
  qint64 readData(char *data, qint64 max) override {
    const qint64 n = std::min(max, qint64(m_body.size()) - m_offset);
    if (n <= 0)
      return -1;
    std::memcpy(data, m_body.constData() + m_offset, size_t(n));
    m_offset += n;
    return n;
  }

private:
  void finish() {
    if (isFinished())
      return;
    setFinished(true);
    emit readyRead();
    emit finished();
  }
  QByteArray m_body;
  qint64 m_offset = 0;
};
class FakeNetwork : public QNetworkAccessManager {
public:
  struct Sent {
    QUrl url;
    QByteArray body;
  };
  QList<Sent> sent;
  std::function<Response(const QNetworkRequest &, const QByteArray &)> respond;

protected:
  QNetworkReply *createRequest(Operation, const QNetworkRequest &request,
                               QIODevice *outgoing) override {
    auto body = outgoing ? outgoing->readAll() : QByteArray();
    sent.append({request.url(), body});
    return new FakeReply(request, respond ? respond(request, body) : Response{},
                         this);
  }
};

class CatalogReadNetwork : public QNetworkAccessManager {
public:
  int requests = 0;
protected:
  QNetworkReply *createRequest(Operation op, const QNetworkRequest &request, QIODevice *body) override {
    if (request.url().host() == "api.spotify.com") ++requests;
    return QNetworkAccessManager::createRequest(op,request,body);
  }
};

class SpotifyRecoveryTests {
public:
  // One request per route for diagnosis. No engine, playback commands, names,
  // playlist IDs, response bodies or credentials are written to the report.
  // Diagnóstico só de leitura: visibilidade e descrição das playlists da própria conta (nada é gravado).
  static QJsonObject playlistDetailsReadOnly() {
    QJsonObject report{{"read_only",true},{"playback_commands",0},{"credentials_logged",false}};
    CatalogReadNetwork network;
    AuthManager auth(&network);
    if (!auth.isAuthenticated()) { report["skipped"]="No saved Web API session"; return report; }
    if (!spin([&]{return auth.hasValidAccessToken() || !auth.isRefreshing();},25000) || !auth.hasValidAccessToken()) {
      report["skipped"]="Saved session could not be refreshed"; return report;
    }
    auto read=[&](const QString &path,int &status){
      QNetworkRequest request(QUrl("https://api.spotify.com/v1/"+path));
      request.setRawHeader("Authorization","Bearer "+auth.accessToken().toUtf8());
      request.setTransferTimeout(12000);
      auto *reply=network.get(request);bool done=false;
      QObject::connect(reply,&QNetworkReply::finished,&network,[&]{done=true;});
      spin([&]{return done;},16000);
      status=reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
      const auto doc=QJsonDocument::fromJson(reply->readAll()).object();reply->deleteLater();return doc;
    };
    int status=0;
    const auto me=read("me",status);report["me_http"]=status;
    const auto lists=read("me/playlists?limit=50",status);report["playlists_http"]=status;
    QJsonArray owned;int details=0;
    for(const auto value:lists["items"].toArray()){
      const auto p=value.toObject();
      if(p["owner"].toObject()["id"].toString()!=me["id"].toString())continue;
      QJsonObject row{{"index",owned.size()},{"list_public",p["public"]},{"list_collaborative",p["collaborative"]}};
      if(details<4){
        ++details;int s=0;
        const auto d=read("playlists/"+p["id"].toString()+"?fields=public,collaborative,description",s);
        const auto text=d["description"].toString();
        row["detail_http"]=s;row["detail_public"]=d["public"];row["detail_collaborative"]=d["collaborative"];
        row["description_length"]=text.size();row["description_has_newline"]=text.contains(QChar(10))||text.contains(QChar(13));
        row["description_has_entity"]=text.contains('&');row["description_has_tag"]=text.contains('<');
      }
      owned.append(row);
    }
    report["owned"]=owned;
    return report;
  }
  static QJsonObject catalogReadOnly() {
    QJsonObject report{{"read_only",true},{"playback_commands",0},{"credentials_logged",false}};
    CatalogReadNetwork network;
    AuthManager auth(&network);
    if (!auth.isAuthenticated()) { report["skipped"]="No saved Web API session"; return report; }
    if (!spin([&]{return auth.hasValidAccessToken() || !auth.isRefreshing();},25000) || !auth.hasValidAccessToken()) {
      report["skipped"]="Saved session could not be refreshed"; return report;
    }
    QJsonArray probes;
    SpotifyApi api(&network,&auth);
    const bool scoped=QCoreApplication::arguments().contains("--seed-discography-limit");
    if(scoped)api.m_cooldowns.insert("GET /v1/artists/:id/albums",QDeadlineTimer(17848000,Qt::PreciseTimer));
    bool albumOk=false,playlistOk=false,artistLocal=false;
    auto read = [&](const QString &path,const QVariantMap &query,const QString &family) {
      if(scoped) {
        int status=-1;QJsonObject result;const int before=network.requests;
        api.get("/"+path,query,[&](int s,const QJsonDocument &d){status=s;result=d.object();});
        spin([&]{return status>=0;},20000);
        probes.append(QJsonObject{{"endpoint_family",family},{"http",status},
          {"rate_limit_source",result["rate_limit_source"].toString("spotify")},
          {"retry_after",result["retry_after"]},{"requests_sent",network.requests-before}});
        if(family=="album_detail")albumOk=status==200;
        if(family=="playlist_detail")playlistOk=status==200;
        if(family=="artist_albums")artistLocal=status==429&&network.requests==before&&result["rate_limit_source"]=="local";
        return result;
      }
      QUrl url("https://api.spotify.com/v1/"+path);QUrlQuery q;
      for(auto it=query.cbegin();it!=query.cend();++it)q.addQueryItem(it.key(),it.value().toString());
      url.setQuery(q);QNetworkRequest request(url);
      request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::ManualRedirectPolicy);
      request.setRawHeader("Authorization","Bearer "+auth.accessToken().toUtf8());
      request.setTransferTimeout(12000);
      auto *reply=network.get(request);bool done=false;
      QObject::connect(reply,&QNetworkReply::finished,&network,[&]{done=true;});
      QTimer::singleShot(15000,reply,&QNetworkReply::abort);
      QObject::connect(reply,&QNetworkReply::readyRead,reply,[reply]{if(reply->bytesAvailable()>1024*1024)reply->abort();});
      spin([&]{return done;},16000);
      const int status=reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
      probes.append(QJsonObject{{"endpoint_family",family},{"http",status},{"retry_after",QString::fromLatin1(reply->rawHeader("Retry-After"))}});
      const auto doc=QJsonDocument::fromJson(reply->readAll()).object();reply->deleteLater();return doc;
    };
    const auto search=read("search",{{"q","artist:Hole"},{"type","track"},{"limit",1}},"search");
    const auto lists=read("me/playlists",{{"limit",1}},"my_playlists");
    const auto tracks=search["tracks"].toObject()["items"].toArray();
    if(!tracks.isEmpty()) {
      const auto track=tracks.first().toObject();
      const auto album=track["album"].toObject()["id"].toString();
      if(album.size()==22) {
        read("albums/"+album,{},"album_detail");
        if(scoped)read("albums/"+album+"/tracks",{{"limit",50}},"album_tracks");
      }
    }
    const auto playlists=lists["items"].toArray();
    if(!playlists.isEmpty()) {
      const auto id=playlists.first().toObject()["id"].toString();
      if(id.size()==22) {
        read("playlists/"+id,{},"playlist_detail");
        if(scoped)read("playlists/"+id+"/items",{{"limit",50}},"playlist_items");
      }
    }
    if(!tracks.isEmpty()) {
      const auto artists=tracks.first().toObject()["artists"].toArray();
      if(!artists.isEmpty()) {
        const auto id=artists.first().toObject()["id"].toString();
        if(id.size()==22)read("artists/"+id+"/albums",{{"include_groups","album"},{"limit",1}},"artist_albums");
      }
    }
    report["probes"]=probes;report["completed"]=true;
    report["production_client_with_replayed_artist_wait"]=scoped;
    if(scoped){report["collections_opened"]=albumOk&&playlistOk;report["artist_blocked_locally_without_request"]=artistLocal;}
    return report;
  }
  // Catalog and queue reads only. Never starts an engine or changes playback.
  // 0.18.2: the production Text to Tonalify lookup against the real catalog. GET only; any other method is refused
  // locally and counted. No playback, no playlist writes, no credentials or tokens in the report.
  static QJsonObject textLookupReadOnly() {
    QJsonObject report{{"read_only", true}, {"playback_commands", 0}, {"credentials_logged", false}};
    QNetworkAccessManager network;
    AuthManager auth(&network);
    if (!auth.isAuthenticated()) { report["skipped"] = "No saved Web API session"; return report; }
    if (!spin([&] { return auth.hasValidAccessToken() || !auth.isRefreshing(); }, 25000) || !auth.hasValidAccessToken()) {
      report["skipped"] = "Saved session could not be refreshed"; return report;
    }
    SpotifyApi api(&network, &auth);
    const bool quotaSmoke=QCoreApplication::arguments().contains("--quota-smoke");
    if(quotaSmoke)api.setRequestPolicyFile(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)+"/spotify-request-policy.json");
    QTemporaryDir storage;
    MusicCompanion music(nullptr, storage.path());
    int requests = 0, refused = 0;
    QMap<QString, int> families;
    QJsonArray trace;   // AUD-01: every real request (path, filters, offset, HTTP status, items) per reference
    TextPlaylistImport *self = nullptr;
    TextPlaylistImport importer(&music, [&](const QByteArray &method, const QString &path, const QVariantMap &query, const QByteArray &body,
                                            const QByteArray &mime, TextPlaylistImport::Reply cb, std::function<bool()> current) {
      if (method != "GET") { ++refused; cb(400, {}); return; }
      const QString family = path.startsWith("/search") ? "search:" + query.value("type").toString() : path.startsWith("/artists/") ? "artist_albums" : "album_tracks";
      QString reference;
      if (self) for (const auto &v : self->rows()) if (v.toMap()["lookup"].toString() == "searching") { reference = v.toMap()["artist"].toString() + " - " + v.toMap()["title"].toString(); break; }
      QJsonObject entry{{"reference", reference}, {"family", family}, {"path", path.startsWith("/search") ? QString("/search") : path.section('/', 0, 1) + "/:id/" + path.section('/', 3)},
        {"q", query.value("q").toString()}, {"include_groups", query.value("include_groups").toString()}, {"offset", query.value("offset", 0).toInt()},
        {"limit", query.value("limit").toInt()}, {"market", query.value("market").toString()}};
      const int index = int(trace.size());
      trace.append(entry);
      const auto finish=[&, index, cb, family](int status, const QJsonDocument &doc) {
        auto e = trace[index].toObject();
        e["http"] = status;
        const auto o = doc.object();
        const auto items = family == "search:track" ? o["tracks"].toObject() : family == "search:artist" ? o["artists"].toObject() : o;
        e["items"] = int(items["items"].toArray().size());
        e["total"] = items["total"];
        e["next"] = !items["next"].toString().isEmpty();
        if(status==429){e["reason"]=o["error"].toObject()["reason"];e["retry_after_s"]=o["retry_after_original"];e["source"]=o["rate_limit_source"];}
        trace[index] = e;
        cb(status, doc);
      };
      if(quotaSmoke)
        api.importLookup(path,query,finish,std::move(current),[&,family]{++requests;++families[family];},false);
      else {
        ++requests;++families[family];
        api.raw(method,path,query,body,mime,finish,std::move(current));
      }
    });
    self = &importer;
    // The 15 references of the user's prints (TONALIFY spec section 11), or --text-file <UTF-8 list>.
    QString text = QString::fromUtf8(
        "Remember Sports - Get Bummed Out\nDr. Dog - Heart It Races\nThe Wonder Years - Passing Through a Screen Door\n"
        "Thin Lips - Non-Monogamy Nightmares\nCayetana - Age of Consent\nKurt Vile - Baby\xE2\x80\x99s Arms\nAlgernon Cadwallader - Look Down\n"
        "The Superweaks - Glutton\nFree Energy - Dream City\nFree Energy - Hope Child\nThe Superweaks - Call Me Away\n"
        "Free Energy - Dance All Night\nFree Energy - All I Know\nFree Energy - Something In Common\nFree Energy - Girls Want Rock");
    const int textArg = QCoreApplication::arguments().indexOf("--text-file");
    if (textArg > 0 && textArg + 1 < QCoreApplication::arguments().size()) {
      QFile file(QCoreApplication::arguments()[textArg + 1]);
      if (file.open(QIODevice::ReadOnly)) text = QString::fromUtf8(file.readAll());
    }
    if(quotaSmoke)text=QStringLiteral("Nirvana - About a Girl\nNirvana - Come as You Are\nVeruca Salt - Seether");
    QElapsedTimer timer;
    timer.start();
    importer.parse(text);
    importer.search(false);
    const bool finished = spin([&] { return !importer.busy(); }, quotaSmoke?45000:900000);
    QJsonArray rows;
    for (const auto &value : importer.rows()) {
      const auto row = value.toMap();
      const auto candidates = row["candidates"].toList();
      const int choice = row["choice"].toInt();
      QJsonObject out{{"requested", row["artist"].toString() + " - " + row["title"].toString()}, {"match", row["match"].toString()},
        {"selected", row["selected"].toBool()}, {"section", row["section"].toString()}, {"reason", row["reason"].toString()},
        {"requests", row["requests"].toInt()}, {"candidates", int(candidates.size())}};
      if (choice >= 0 && choice < candidates.size()) {
        const auto chosen = candidates[choice].toMap();
        out["chosen"] = QJsonObject{{"title", chosen["title"].toString()}, {"artist", chosen["artist"].toString()}, {"album", chosen["album"].toString()},
          {"match", chosen["match"].toString()}, {"reason", chosen["reason"].toString()}, {"playable", chosen["playable"].toBool()}};
      }
      int otherArtists = 0;
      for (const auto &c : candidates) otherArtists += !c.toMap()["requestedArtist"].toBool();
      out["other_artist_results"] = otherArtists;
      rows.append(out);
    }
    QJsonObject perFamily;
    for (auto it = families.cbegin(); it != families.cend(); ++it) perFamily[it.key()] = it.value();
    const auto summary = importer.summary();
    report["finished"] = finished;
    report["elapsed_ms"] = timer.elapsed();
    report["requests"] = requests;
    report["requests_by_family"] = perFamily;
    report["non_get_refused"] = refused;
    report["selected"] = summary["selectedTotal"].toInt();
    report["pending"] = summary["pending"].toInt();
    report["status"] = importer.status();
    report["rows"] = rows;
    report["trace"] = trace;
    if(quotaSmoke){
      report["passed"]=finished&&refused==0&&requests<=6;
      return report;
    }
    // Why the prints showed only homonyms for some Free Energy songs: compare the discography with and without
    // the account market (a user token applies the account country either way, per the Web API reference).
    QJsonObject probe;
    bool received = false;
    QString artistId;
    api.get("/search", {{"q", "artist:\"Free Energy\""}, {"type", "artist"}, {"limit", 5}}, [&](int s, const QJsonDocument &d) {
      probe["artist_search_http"] = s;
      for (const auto &v : d.object()["artists"].toObject()["items"].toArray())
        if (v.toObject()["name"].toString() == "Free Energy" && artistId.isEmpty()) artistId = v.toObject()["id"].toString();
      received = true;
    });
    spin([&] { return received; }, 20000);
    for (const bool market : {false, true}) {
      if (artistId.isEmpty()) break;
      received = false;
      QVariantMap query{{"include_groups", "album,single"}, {"limit", 10}};
      if (market) query["market"] = "from_token";
      api.get("/artists/" + artistId + "/albums", query, [&](int s, const QJsonDocument &d) {
        QJsonArray names;
        for (const auto &v : d.object()["items"].toArray()) names.append(v.toObject()["name"]);
        probe[market ? "albums_market_from_token" : "albums_without_market"] = QJsonObject{{"http", s}, {"total", d.object()["total"]}, {"names", names}};
        received = true;
      });
      spin([&] { return received; }, 20000);
    }
    report["free_energy_discography_probe"] = probe;
    report["passed"] = finished && refused == 0;
    return report;
  }
  static QJsonObject discoveryReadOnly() {
    QJsonObject report{{"passed", false}, {"read_only", true},
                       {"credentials_logged", false}};
    try {
      QNetworkAccessManager network;
      AuthManager auth(&network);
      SpotifyApi api(&network, &auth);
      if (!auth.isAuthenticated()) {
        report["skipped"] = "No saved Web API session";
        return report;
      }
      require(spin([&] { return auth.hasValidAccessToken() || !auth.isRefreshing(); }, 25000)
                  && auth.hasValidAccessToken(), "Cannot refresh saved catalog session");
      bool received = false;
      int status = 0;
      QJsonObject queue;
      api.get("/me/player/queue", {}, [&](int s, const QJsonDocument &d) {
        status = s; queue = d.object(); received = true;
      });
      require(spin([&] { return received; }, 15000), "Queue read timed out");
      report["queue_http"] = status;
      // Exercise the production queue resolver, including partial Connect queues.
      received = false;
      QJsonObject playerState;
      api.get("/me/player", {}, [&](int s, const QJsonDocument &d) {
        if (s == 200) playerState = d.object(); received = true;
      });
      require(spin([&] { return received; }, 15000), "Playback state read timed out");
      if (!playerState.isEmpty()) {
        QTemporaryDir processStorage;
        LibrespotProcess engine(nullptr, processStorage.path());
        Player player(&api, &engine, &auth);
        player.m_trackUri = playerState["item"].toObject()["uri"].toString();
        player.m_contextUri = playerState["context"].toObject()["uri"].toString();
        int resolved = -1;
        QObject::connect(&player, &Player::queueRefreshFinished, &player, [&](int s) { resolved = s; });
        player.refreshQueue();
        require(spin([&] { return resolved >= 0; }, 25000), "Resolved queue read timed out");
        report["resolved_queue_http"] = resolved;
        report["resolved_queue_count"] = player.queue().size();
        report["context_type"] = player.m_contextUri.section(':', 1, 1);
        if (resolved == 200) {
          QJsonArray items;
          for (const auto &v : player.queue()) {
            const auto t = v.toMap();
            items.append(QJsonObject{{"uri", t["uri"].toString()}, {"name", t["name"].toString()},
              {"artists", QJsonArray{QJsonObject{{"name", t["artists"].toString()}, {"id", t["artistId"].toString()}}}},
              {"album", QJsonObject{{"id", t["albumId"].toString()}, {"name", t["album"].toString()}, {"release_date", QString::number(t["year"].toInt())}}}});
          }
          queue["queue"] = items;
          queue["currently_playing"] = playerState["item"];
        }
      }
      QJsonArray probes;
      for (const QString q : {QString("genre:\"grunge\""), QString("grunge"), QString("genre:\"alternative rock\"")}) {
        received = false;
        api.get("/search", {{"q", q}, {"type", "track"}, {"limit", 10}},
          [&](int s, const QJsonDocument &d) {
            const auto tracks = d.object()["tracks"].toObject();
            QJsonArray titles;
            for (const auto &v : tracks["items"].toArray()) titles.append(v.toObject()["name"]);
            probes.append(QJsonObject{{"query", q}, {"http", s}, {"total", tracks["total"]}, {"titles", titles}});
            received = true;
          });
        require(spin([&] { return received; }, 15000), "Catalog probe timed out");
      }
      report["catalog_probes"] = probes;
      // What the service gives Discovery for well-known artists: genre counts only.
      if (QCoreApplication::arguments().contains("--artist-genres")) {
        QJsonArray rows;
        for (const QString name : {QString("The Muffs"), QString("Sonic Youth"), QString("PJ Harvey"), QString("The Breeders"),
                                   QString("Lush"), QString("Garbage"), QString("Elastica"), QString("Skunk Anansie"), QString("Hole")}) {
          QJsonObject row{{"artist", name}};
          received = false;
          QString id;
          api.get("/search", {{"q", "artist:\"" + name + "\""}, {"type", "artist"}, {"limit", 1}},
            [&](int s, const QJsonDocument &d) {
              const auto items = d.object()["artists"].toObject()["items"].toArray();
              row["search_http"] = s;
              if (!items.isEmpty()) {
                id = items.first().toObject()["id"].toString();
                row["search_genres"] = items.first().toObject()["genres"];
                row["search_has_genres_field"] = items.first().toObject().contains("genres");
              }
              received = true;
            });
          require(spin([&] { return received; }, 15000), "Artist search timed out");
          if (!id.isEmpty()) {
            received = false;
            api.get("/artists/" + id, {}, [&](int s, const QJsonDocument &d) {
              row["artist_http"] = s;
              row["artist_has_genres_field"] = d.object().contains("genres");
              row["artist_genres"] = d.object()["genres"];
              received = true;
            });
            require(spin([&] { return received; }, 35000), "Artist lookup timed out");
          }
          rows.append(row);
        }
        report["artist_genres"] = rows;
      }
      QJsonArray cases;
      auto check = [&](QVariantList source, const QString &name) {
        QTemporaryDir storage;
        MusicCompanion music(nullptr, storage.path());
        ListeningMix mix(&api, &music);
        mix.preview(source, 0, false, true);
        require(spin([&] { return !mix.busy(); }, 30000), "Discovery preview timed out");
        int outside = 0;
        for (const auto &row : mix.previewQueue())
          outside += row.toMap()["mixExternal"].toBool();
        cases.append(QJsonObject{{"case", name}, {"source_count", source.size()},
          {"queue_count", mix.previewQueue().size()}, {"outside_count", outside},
          {"status", mix.status()}});
      };
      if (status == 200) {
        QVariantList source;
        auto items = queue["queue"].toArray();
        items.prepend(queue["currently_playing"]);
        for (const auto &v : items) {
          const auto t = v.toObject(), album = t["album"].toObject();
          const auto artists = t["artists"].toArray();
          if (!t["uri"].toString().startsWith("spotify:track:")) continue;
          QStringList names;
          for (const auto &a : artists) names << a.toObject()["name"].toString();
          source << QVariantMap{{"provider", "Spotify"}, {"id", t["uri"].toString()},
            {"uri", t["uri"].toString()}, {"title", t["name"].toString()},
            {"artist", names.join(", ")}, {"artistId", artists.first().toObject()["id"].toString()},
            {"albumId", album["id"].toString()}, {"album", album["name"].toString()},
            {"year", album["release_date"].toString().left(4).toInt()}};
          if (source.size() == 6) break;
        }
        if (!source.isEmpty()) check(source, "current_queue");
      }
      // An anchor outside the editorial rules, as in the reported queue.
      if (QCoreApplication::arguments().contains("--artist-genres")) {
        auto rowsFor = [&](const QString &artist, int limit) {
          QVariantList rows; received = false;
          api.get("/search", {{"q", "artist:\"" + artist + "\""}, {"type", "track"}, {"limit", limit}},
            [&](int, const QJsonDocument &d) {
              for (const auto &v : d.object()["tracks"].toObject()["items"].toArray()) {
                const auto t = v.toObject(), album = t["album"].toObject(); const auto people = t["artists"].toArray();
                if (people.first().toObject()["name"].toString().compare(artist, Qt::CaseInsensitive) != 0) continue;
                rows << QVariantMap{{"provider", "Spotify"}, {"id", t["uri"].toString()}, {"uri", t["uri"].toString()}, {"title", t["name"].toString()},
                  {"artist", artist}, {"artistId", people.first().toObject()["id"].toString()}, {"albumId", album["id"].toString()},
                  {"album", album["name"].toString()}, {"year", album["release_date"].toString().left(4).toInt()}};
              }
              received = true;
            });
          require(spin([&] { return received; }, 20000), "Track search timed out");
          return rows;
        };
        auto muffs = rowsFor("The Muffs", 4);
        if (muffs.size() >= 2) {
          check(muffs, "unknown_anchor_only");
          auto mixed = muffs.mid(0, 2); mixed += rowsFor("Sonic Youth", 3); mixed += rowsFor("Garbage", 3);
          check(mixed, "unknown_anchor_known_neighbours");
        }
      }
      // Stable user-requested artist; inspect the same catalog path used by the UI.
      received = false;
      QVariantList source;
      api.get("/search", {{"q", "artist:Hole"}, {"type", "track"}, {"limit", 6}},
        [&](int s, const QJsonDocument &doc) {
          status = s;
          for (const auto &v : doc.object()["tracks"].toObject()["items"].toArray()) {
            const auto t = v.toObject(), album = t["album"].toObject();
            source << QVariantMap{{"provider", "Spotify"}, {"id", t["uri"].toString()},
              {"uri", t["uri"].toString()}, {"artist", "Hole"}, {"title", t["name"].toString()},
              {"artistId", t["artists"].toArray().first().toObject()["id"].toString()},
              {"albumId", album["id"].toString()},
              {"year", album["release_date"].toString().left(4).toInt()}};
          }
          received = true;
        });
      require(spin([&] { return received; }, 15000) && status == 200, "Cannot read test artist tracks");
      check(source, "Hole_catalog");
      report["cases"] = cases;
      report["passed"] = std::all_of(cases.begin(), cases.end(), [](const auto &v) {
        return v.toObject()["source_count"].toInt() < 2 || v.toObject()["outside_count"].toInt() > 0;
      });
    } catch (const std::exception &e) { report["error"] = QString::fromUtf8(e.what()); }
    return report;
  }
  // Real Connect session on the isolated diagnostic device (null audio
  // driver): the ordered mix, a reapplied order and the repeat modes must be
  // what Spotify reports back, not only what the UI shows.
  static QStringList liveQueue(SpotifyApi &api) {
    bool received = false;
    QStringList uris;
    api.get("/me/player/queue", {}, [&](int code, const QJsonDocument &doc) {
      if (code == 200)
        for (const auto value : doc.object()["queue"].toArray())
          uris << value.toObject()["uri"].toString();
      received = true;
    });
    spin([&] { return received; }, 15000);
    return uris;
  }
  static QJsonObject liveState(SpotifyApi &api) {
    bool received = false;
    QJsonObject state;
    api.get("/me/player", {}, [&](int, const QJsonDocument &doc) {
      state = doc.object();
      received = true;
    });
    spin([&] { return received; }, 15000);
    return state;
  }
  static QJsonArray toJson(const QStringList &list) {
    QJsonArray out;
    for (const auto &s : list)
      out.append(s);
    return out;
  }
  static void verifyMixLive(SpotifyApi &api, Player &player,
                            tonal::audio::AudioEngine &audio,
                            const QStringList &tracks, QJsonObject &report) {
    require(tracks.size() >= 4, "Need four recent tracks for the mix check");
    const QStringList order = tracks.mid(0, 4);
    player.playOrderedUris(order);
    require(spin([&] { return player.trackUri() == order[0] && player.isPlaying(); }, 20000),
            "Ordered mix did not start on its first track");
    wait(2500);
    const auto first = liveQueue(api);
    report["ordered_queue"] = toJson(first.mid(0, 3));
    report["ordered_queue_expected"] = toJson(order.mid(1, 3));
    report["ordered_shuffle_state"] = liveState(api)["shuffle_state"].toBool();
    require(first.mid(0, 3) == order.mid(1, 3), "Ordered mix not reflected in the Spotify queue");
    const QStringList shaken{order[0], order[3], order[1], order[2]};
    auto frames = audio.spotifyFramesRead();
    QVariantList edited;
    for (const auto &uri : shaken) edited << QVariantMap{{"uri", uri}};
    require(player.applyQueueEdit(edited), "Queue-only command was unavailable");
    wait(3000);
    const auto second = liveQueue(api);
    report["requeue_queue"] = toJson(second.mid(0, 3));
    report["requeue_expected"] = toJson(shaken.mid(1, 3));
    report["requeue_kept_track"] = player.trackUri() == order[0];
    report["requeue_pcm_frames_3s"] = qint64(audio.spotifyFramesRead() - frames);
    require(second.mid(0, 3) == shaken.mid(1, 3), "Reapplied order not reflected in the Spotify queue");
    QJsonArray repeats;
    for (const char *expected : {"context", "track", "off"}) {
      player.cycleRepeat();
      wait(2500);
      const auto state = liveState(api);
      repeats.append(QJsonObject{{"expected", expected},
                                 {"spotify", state["repeat_state"].toString()},
                                 {"ui", player.repeatMode()}});
      require(state["repeat_state"].toString() == QLatin1String(expected) &&
                  player.repeatMode() == QLatin1String(expected),
              "Repeat mode not applied by the real session");
      if (QLatin1String(expected) == QLatin1String("track")) {
        // Track repeat: after the end, the same track starts again.
        const int duration = player.durationMs();
        player.seek(qMax(0, duration - 4000));
        wait(9000);
        const auto after = liveState(api);
        const bool same = after["item"].toObject()["uri"].toString() == order[0];
        report["repeat_track_restarted_same"] = same;
        report["repeat_track_progress_after_end"] = after["progress_ms"].toInt();
        require(same && after["progress_ms"].toInt() < 9000, "Repeat track did not restart the same track");
      }
    }
    report["repeat_cycle"] = repeats;
  }
  // Transições naturais reais: A termina sozinha e o motor mescla B. Mede pelo
  // trace do mixer (quadros de A e de B na mesma mescla), sem gravar áudio. A
  // saída é o OpenAL nulo (nada soa nas caixas); preferências só em memória.
  static void verifyNaturalTransitionsLive(Player &player, tonal::audio::AudioEngine &audio,
                                           const QStringList &order, QJsonObject &report) {
    player.m_transitionsEnabled = true;
    player.m_transitionSeconds = 6;
    player.m_transitionIntroSeconds = 6;
    const QStringList effects{"fade", "echo", "brake"};
    QJsonArray runs;
    int verified = 0;
    for (int i = 0; i + 1 < order.size() && i < effects.size(); ++i) {
      player.m_transitionEffect = effects[i];
      if (i == 1) player.m_transitionIntroSeconds = 9;  // outra forma: entrada maior que a saída
      if (i == 2) { player.m_transitionSeconds = 9; player.m_transitionIntroSeconds = 4; }
      require(spin([&] { return player.trackUri() == order[i] && player.durationMs() > 60000 && player.isPlaying(); },
                   30000),
              "Live transition: track did not start");
      wait(1500);
      const auto before = audio.metrics().value("underruns").toInt();
      const auto previous = audio.transitionTrace().value("id").toLongLong();
      player.seek(player.durationMs() - 22000);
      QElapsedTimer clock;
      clock.start();
      QJsonArray timeline;
      QString lastPhase;
      bool finished = spin([&] {
        const auto trace = audio.transitionTrace();
        const auto phase = trace.value("phase").toString();
        if (trace.value("id").toLongLong() != previous && phase != lastPhase) {
          lastPhase = phase;
          timeline.append(QJsonObject{{"ms", qint64(clock.elapsed())}, {"phase", phase},
                                      {"engineState", audio.transitionState()}});
        }
        return trace.value("id").toLongLong() != previous &&
               (phase == QLatin1String("completed") || phase == QLatin1String("aborted"));
      }, 45000);
      const auto trace = audio.transitionTrace();
      const bool advanced = spin([&] { return player.trackUri() == order[i + 1]; }, 15000);
      wait(3000);  // B segue sozinha depois da mescla
      QJsonObject run = QJsonObject::fromVariantMap(trace);
      run["effectRequested"] = effects[i];
      run["timeline"] = timeline;
      run["finished"] = finished;
      run["advancedToNext"] = advanced;
      run["underrunsDelta"] = audio.metrics().value("underruns").toInt() - before;
      run["status"] = player.transitionStatus();
      run["markersSeen"] = audio.spotifyTrackMarkers();
      runs.append(run);
      if (finished && trace.value("phase").toString() == QLatin1String("completed") &&
          trace.value("overlapVerified").toBool() && trace.value("missingBFrames").toLongLong() == 0 &&
          run["underrunsDelta"].toInt() == 0 && advanced)
        ++verified;
    }
    report["natural_transitions"] = runs;
    report["natural_transitions_verified"] = verified;
    report["output"] = "OpenAL null device (no physical/acoustic output)";
    require(verified == runs.size() && runs.size() == 3, "Live natural transitions did not all mix A and B");
  }
  static QJsonObject liveSession(bool readyOnly = false) {
    QJsonObject report{{"passed", false},
                       {"real_spotify_session", true},
                       {"physical_audio_tested", false},
                       {"credentials_logged", false}};
    report["readiness_only"] = readyOnly;
    QTemporaryDir storage;
    try {
      QNetworkAccessManager network;
      AuthManager auth(&network);
      SpotifyApi api(&network, &auth);
      if (!auth.isAuthenticated()) {
        report["skipped"] = "No saved Web API session";
        return report;
      }
      require(spin(
                  [&] {
                    return auth.hasValidAccessToken() || !auth.isRefreshing();
                  },
                  25000) &&
                  auth.hasValidAccessToken(),
              "Saved API session could not be refreshed");
      bool received = false;
      int status = 0;
      QJsonObject state;
      api.get("/me/player", {}, [&](int code, const QJsonDocument &doc) {
        status = code;
        state = doc.object();
        received = true;
      });
      require(spin([&] { return received; }, 15000) &&
                  (status == 200 || status == 204),
              "Could not inspect existing playback before live test");
      if (state["is_playing"].toBool() && !readyOnly) {
        report["skipped"] =
            "Playback already active; left the user's session untouched";
        return report;
      }
      QStringList tracks;
      if (!readyOnly) {
        received = false;
        api.get("/me/player/recently-played", {{"limit", 50}},
                [&](int code, const QJsonDocument &doc) {
                  status = code;
                  for (const auto value : doc.object()["items"].toArray()) {
                    auto uri =
                        value.toObject()["track"].toObject()["uri"].toString();
                    if (uri.startsWith("spotify:track:") &&
                        !tracks.contains(uri))
                      tracks << uri;
                  }
                  received = true;
                });
        require(spin([&] { return received; }, 15000) && status == 200,
                "Could not read recently played tracks");
        if (tracks.size() < 4) {
          // Reserva só de leitura: músicas curtidas, sem alterar a biblioteca.
          received = false;
          api.get("/me/tracks", {{"limit", 20}}, [&](int code, const QJsonDocument &doc) {
            if (code == 200)
              for (const auto value : doc.object()["items"].toArray()) {
                const auto uri = value.toObject()["track"].toObject()["uri"].toString();
                if (uri.startsWith("spotify:track:") && !tracks.contains(uri))
                  tracks << uri;
              }
            received = true;
          });
          spin([&] { return received; }, 15000);
        }
        report["candidate_tracks"] = int(tracks.size());
        require(tracks.size() >= 2, "Could not obtain two tracks for the live playback test");
      }
      const auto saved = QStandardPaths::writableLocation(
                             QStandardPaths::AppLocalDataLocation) +
                         "/librespot/credentials.json";
      if (!QFileInfo::exists(saved)) {
        report["skipped"] =
            "No cached librespot session; interactive login was not started";
        return report;
      }
      QDir().mkpath(storage.path() + "/librespot");
      require(
          QFile::copy(saved, storage.path() + "/librespot/credentials.json"),
          "Could not prepare isolated live-session cache");
      const bool verifyTransitions = QCoreApplication::arguments().contains("--verify-transitions");
      if (verifyTransitions) {
        // Exercise a COPY of the user's cache/settings; never remove or change
        // production cached audio, saved login, or DSP preferences.
        const auto root = QFileInfo(saved).absolutePath();
        QDirIterator files(root + "/files", QDir::Files, QDirIterator::Subdirectories);
        qint64 bytes = 0;
        int count = 0;
        while (files.hasNext()) {
          const auto input = files.next();
          bytes += QFileInfo(input).size();
          require(++count <= 128 && bytes <= 128 * 1024 * 1024,
                  "Diagnostic cache copy exceeds its safety bound");
          const auto output = storage.path() + "/librespot/" + QDir(root).relativeFilePath(input);
          require(QDir().mkpath(QFileInfo(output).absolutePath()) && QFile::copy(input, output),
                  "Could not copy isolated cached audio");
        }
        report["copied_cache_files"] = count;
        report["copied_cache_bytes"] = bytes;
        const auto settings = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation) + "/audio.json";
        if (QFileInfo::exists(settings)) {
          QDir().mkpath(storage.path() + "/audio");
          require(QFile::copy(settings, storage.path() + "/audio/audio.json"), "DSP settings copy failed");
        }
      }
      // The temporary cache is deleted after child shutdown. Nothing is copied
      // into the build, portable package, report, console, or repository.
      tonal::audio::AudioEngine audio(nullptr, storage.path() + "/audio");
      LibrespotProcess engine(nullptr, storage.path());
      engine.m_deviceName = "Tonalify diagnostico local";
      engine.setAudioEngine(&audio);
      int recoveries = 0;
      QObject::connect(&engine, &LibrespotProcess::sessionLost, &engine,
                       [&] { ++recoveries; });
      engine.start();
      const bool ready = spin(
          [&] { return engine.state() == LibrespotProcess::Ready; }, 25000);
      if (!ready) {
        report["engine_state"] = int(engine.state());
        report["engine_status"] = engine.statusText();
        report["engine_log"] = engine.recentLog();
      }
      require(ready, "Live engine/device did not become ready");
      if (readyOnly) {
        bool found = false;
        for (int attempt = 0; attempt < 8 && !found; ++attempt) {
          received = false;
          api.get("/me/player/devices", {},
                  [&](int code, const QJsonDocument &doc) {
                    if (code == 200)
                      for (const auto value : doc.object()["devices"].toArray())
                        if (value.toObject()["name"].toString() ==
                            engine.deviceName())
                          found = true;
                    received = true;
                  });
          require(spin([&] { return received; }, 10000),
                  "Device query timed out");
          if (!found)
            wait(1000);
        }
        report["engine_ready"] = true;
        report["device_discovered"] = found;
        report["playback_commands_sent"] = 0;
        report["passed"] = found;
        engine.stop();
        return report;
      }
      Player player(&api, &engine, &auth);
      player.setAudioEngine(&audio);
      player.findLocalDevice(8);
      require(spin([&] { return !player.localDeviceId().isEmpty(); }, 20000),
              "Live device not discovered");
      player.m_activeDeviceId.clear();
      const bool naturalTransitions = QCoreApplication::arguments().contains("--verify-natural-transitions");
      if (naturalTransitions)
        require(tracks.size() >= 4, "Need four recent tracks for the natural transition check");
      // Transições naturais: um álbum tocado pelo contexto (como uma coleção no
      // app), com as faixas em ordem. Só leitura do catálogo.
      QStringList natural;
      QString albumUri;
      if (naturalTransitions) {
        for (const auto &uri : tracks.mid(0, 12)) {
          QJsonObject track;
          received = false;
          api.get("/tracks/" + uri.section(':', 2), {}, [&](int code, const QJsonDocument &doc) {
            if (code == 200) track = doc.object();
            received = true;
          });
          spin([&] { return received; }, 15000);
          const auto album = track["album"].toObject();
          if (album["total_tracks"].toInt() < 5)
            continue;
          QJsonObject page;
          received = false;
          api.get("/albums/" + album["id"].toString() + "/tracks", {{"limit", 5}},
                  [&](int code, const QJsonDocument &doc) {
                    if (code == 200) page = doc.object();
                    received = true;
                  });
          spin([&] { return received; }, 15000);
          natural.clear();
          for (const auto value : page["items"].toArray())
            if (value.toObject()["duration_ms"].toInt() > 70000 && value.toObject()["is_playable"].toBool(true))
              natural << value.toObject()["uri"].toString();
          if (natural.size() >= 4) {
            albumUri = album["uri"].toString();
            break;
          }
        }
        require(!albumUri.isEmpty() && natural.size() >= 4, "No album with four playable tracks found");
        natural = natural.mid(0, 4);
        player.playContext(albumUri, natural[0]);
      } else {
        player.playUris(tracks.mid(0, 2));
      }
      const bool initialPcm = spin(
          [&] {
            return audio.spotifyFramesRead() > 96000 &&
                   player.isPlaying() && player.playingHere();
          },
          20000);
      if (!initialPcm) {
        report["initial_frames"] = qint64(audio.spotifyFramesRead());
        report["initial_playing"] = player.isPlaying();
        report["initial_playing_here"] = player.playingHere();
        report["engine_status"] = engine.statusText();
        report["engine_log"] = engine.recentLog();
      }
      require(initialPcm, "Initial real Spotify PCM did not advance");
      if (naturalTransitions) {
        verifyNaturalTransitionsLive(player, audio, natural, report);
        player.cancelResume();
        player.m_isPlaying = false;
        received = false;
        api.put("/me/player/pause", {{"device_id", player.localDeviceId()}}, {},
                [&](int code, const QJsonDocument &) { status = code; received = true; });
        spin([&] { return received; }, 15000);
        engine.stop();
        report["passed"] = true;
        return report;
      }
      if (QCoreApplication::arguments().contains("--verify-mix")) {
        verifyMixLive(api, player, audio, tracks, report);
        player.cancelResume();
        player.m_isPlaying = false;
        received = false;
        api.put("/me/player/pause", {{"device_id", player.localDeviceId()}}, {},
                [&](int code, const QJsonDocument &) { status = code; received = true; });
        spin([&] { return received; }, 15000);
        engine.stop();
        report["passed"] = true;
        return report;
      }
      const auto firstPid = engine.m_process.processId();
      engine.m_process.kill();
      require(spin(
                  [&] {
                    return engine.state() == LibrespotProcess::Ready &&
                           engine.m_process.processId() != firstPid &&
                           audio.spotifyFramesRead() > 96000 &&
                           player.playingHere() && player.isPlaying();
                  },
                  30000),
              "Real Spotify playback did not resume after killing librespot");
      report["unexpected_exit_resumed"] = true;
      const auto secondPid = engine.m_process.processId();
      engine.m_process.kill();
      require(spin([&] { return engine.state() == LibrespotProcess::Starting; },
                   3000),
              "Second injected exit was not detected");
      player.playUris({tracks[1]});
      require(
          spin(
              [&] {
                return engine.state() == LibrespotProcess::Ready &&
                       engine.m_process.processId() != secondPid &&
                       audio.spotifyFramesRead() > 96000 &&
                       player.trackUri() == tracks[1] && player.playingHere() &&
                       player.isPlaying();
              },
              30000),
          "New track selected during recovery did not play on the real engine");
      report["new_track_during_recovery_played"] = true;
      if (verifyTransitions) {
        const int before = recoveries;
        int transitions = 0;
        for (int n = 0; n < 4; ++n) {
          const auto uri = tracks[n % 2];
          auto frames = audio.spotifyFramesRead();
          player.playUris({uri});
          require(spin([&] { return player.trackUri() == uri &&
                       audio.spotifyFramesRead() > frames + 96000 &&
                       player.isPlaying() && player.playingHere(); }, 20000),
                  "Real track change/return did not produce PCM");
          frames = audio.spotifyFramesRead();
          player.seek(30000 + n * 1000);
          require(spin([&] { return audio.spotifyFramesRead() > frames + 96000; }, 15000),
                  "Real seek stopped PCM");
          require(audio.metrics().value("invalidSamples").toDouble() == 0 &&
                      audio.metrics().value("peakDbfs", -120).toDouble() > -100,
                  "Real PCM was invalid or remained silent");
          ++transitions;
        }
        require(recoveries == before, "Unexpected recovery during track/seek verification");
        report["track_returns_and_seeks"] = transitions;
        report["metrics"] = QJsonObject::fromVariantMap(audio.metrics());
        report["unexpected_recoveries_during_transitions"] = recoveries - before;
        wait(2000); // exclude deliberate seeks/restarts from the steady phase
        const auto steadyFrames = audio.spotifyFramesRead();
        const int steadyUnderruns = audio.metrics().value("underruns").toInt();
        wait(15000);
        const auto steadyAdvanced = audio.spotifyFramesRead() - steadyFrames;
        const int underrunDelta = audio.metrics().value("underruns").toInt() - steadyUnderruns;
        report["steady_seconds"] = 15;
        report["steady_pcm_frames"] = qint64(steadyAdvanced);
        report["steady_underruns"] = underrunDelta;
        require(steadyAdvanced > 44100 * 14 && underrunDelta == 0 &&
                    recoveries == before && audio.metrics().value("invalidSamples").toDouble() == 0,
                "Steady playback stalled, underrun, or produced invalid PCM");
      }
      report["recovery_events"] = recoveries;
      report["final_pcm_frames"] = qint64(audio.spotifyFramesRead());
      // End only this diagnostic device's playback, with no changes to volume,
      // playlists, library, or other devices.
      player.cancelResume();
      player.m_isPlaying = false;
      received = false;
      api.put("/me/player/pause", {{"device_id", player.localDeviceId()}}, {},
              [&](int code, const QJsonDocument &) {
                status = code;
                received = true;
              });
      require(spin([&] { return received; }, 15000) && status >= 200 &&
                  status < 300,
              "Diagnostic device did not acknowledge pause");
      engine.stop();
      report["passed"] = true;
    } catch (const std::exception &error) {
      report["error"] = QString::fromUtf8(error.what());
    }
    return report;
  }
  static void require(bool ok, const char *message) {
    if (!ok)
      throw std::runtime_error(message);
  }
  static bool spin(const std::function<bool()> &done, int timeout = 5000) {
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < timeout) {
      QCoreApplication::processEvents();
      if (done())
        return true;
      QThread::msleep(5);
    }
    return done();
  }
  static void wait(int ms) {
    QElapsedTimer timer;
    timer.start();
    spin([&] { return timer.elapsed() >= ms; }, ms + 1000);
  }
  static void fakeAuth(AuthManager &auth) {
    auth.m_clientId = "local-test-client";
    auth.m_refreshToken = "local-test-refresh";
    auth.m_accessToken = "local-test-access";
    auth.m_expiresAt = QDateTime::currentDateTimeUtc().addSecs(600);
  }
  static void catalogRateLimit() {
    FakeNetwork network; AuthManager auth(&network); SpotifyApi api(&network, &auth); fakeAuth(auth);
    const QString path = "/artists/test/albums";
    const QVariantMap albums{{"include_groups", "album"}, {"limit", 10}};
    int status = -1; QJsonDocument result;
    auto done = [&](int s, const QJsonDocument &d) { status = s; result = d; };
    network.respond = [](const auto &, const auto &) { return Response{200, R"({"items":[{"id":"album"}],"next":null})"}; };
    api.get(path, albums, done); require(spin([&]{return status == 200;}), "discography response missing");
    status = -1; api.get(path, albums, done);
    require(status == 200 && network.sent.size() == 1, "discography revisit did not use cache");
    network.respond = [](const auto &, const auto &) { return Response{429, R"({"error":{"reason":"ENDPOINT_LIMIT"}})", false, 0, "7200"}; };
    status = -1; api.get(path, {{"include_groups", "single"}}, done);
    require(spin([&]{return status == 429;}), "long rate limit callback stuck");
    require(result.object()["retry_after"].toInteger() == 7200 && api.m_cooldowns.cbegin().value().remainingTime() > 7190000,
            "Retry-After was shortened");
    const int sent = network.sent.size();
    network.respond = [](const auto &,const auto &){return Response{200,R"({"items":[]})"};};
    for(const auto *route : {"/search","/albums/record","/playlists/list","/me/player"}) {
      status=-1;api.get(route,{},done);
      require(spin([&]{return status==200;}),"artist 429 blocked an unrelated endpoint");
    }
    require(network.sent.size()==sent+4 && api.isRateLimited(),"successful other routes cleared artist cooldown");
    const int sentAfterOthers=network.sent.size();
    status=-1;api.get("/artists/another/albums",{{"include_groups","compilation"},{"offset",10}},done);
    require(status==429 && network.sent.size()==sentAfterOthers && result.object()["rate_limit_source"]=="local","artist ID/category/page bypassed wait");
    status = -1; api.get(path, albums, done);
    require(status == 200 && network.sent.size() == sentAfterOthers && api.isRateLimited(), "cached album lost during cooldown");
    api.m_cooldowns.clear();
    api.m_limits.clear();
    api.m_catalogPages.first().expires = QDeadlineTimer(0);
    int attempts = 0;
    network.respond = [&](const auto &, const auto &) { return ++attempts == 1 ? Response{429, "{}"} : Response{200, R"({"items":[]})"}; };
    status = -1; api.get(path, albums, done);
    const bool recovered = spin([&]{return status == 200;}, 2000);
    if (!recovered || attempts != 2)
      std::cerr << "catalog short retry: status=" << status << " attempts=" << attempts
                << " wait_ms=" << (api.m_cooldowns.isEmpty()?0:api.m_cooldowns.cbegin().value().remainingTime()) << '\n';
    require(recovered && attempts == 2, "short 429 did not recover after wait / cache did not expire");
    require(!api.isRateLimited(), "cooldown remained active after expiration");
    emit auth.authenticatedChanged();
    require(api.m_catalogPages.isEmpty(), "discography cache survived account change");
    QTemporaryDir quotaFiles;
    const auto policyFile=quotaFiles.filePath("policy.json");
    api.setRequestPolicyFile(policyFile);
    network.respond=[](const auto &,const auto &){return Response{429,R"({"error":{"reason":"QUOTA_EXCEEDED"}})",false,0,"63367"};};
    status=-1;api.importLookup("/search",{},done,{}, {},false);
    require(spin([&]{return status==429;}),"quota response absent");
    const auto block=result.object();
    require(block["retry_after_original"].toInteger()==63367&&block["error"].toObject()["reason"]=="QUOTA_EXCEEDED"&&
        block["error"].toObject()["message"].toString().contains("17 h 36 min 07 s")&&
        block["spoken"].toString().contains("17 horas, 36 minutos e 7 segundos"),"typed quota and visual/spoken duration lost");
    SpotifyApi restarted(&network,&auth);
    restarted.setRequestPolicyFile(policyFile);
    const int before=network.sent.size();
    status=-1;restarted.get("/playlists/other/items",{},done);
    require(status==429&&network.sent.size()==before&&result.object()["rate_limit_source"]=="local","restart sent a call during quota");
    require(restarted.importBlock()["retry_after"].toLongLong()>63360,"restart lost long wait");
    QFile savedPolicy(policyFile);require(savedPolicy.open(QIODevice::ReadOnly),"policy file missing");
    auto persisted=QJsonDocument::fromJson(savedPolicy.readAll()).object();savedPolicy.close();
    auto entries=persisted["limits"].toArray();
    for(qsizetype i=0;i<entries.size();++i){
      auto item=entries[i].toObject();
      if(item["reason"]!="QUOTA_EXCEEDED")continue;
      for(const auto *key:{"received","deadline"})item[key]=item[key].toInteger()-3600000;
      item["monotonic"]=std::numeric_limits<qint64>::max()-1; // reboot: previous uptime exceeds the current uptime
      entries[i]=item;
    }
    persisted["limits"]=entries;
    require(savedPolicy.open(QIODevice::WriteOnly|QIODevice::Truncate),"test policy is unwritable");
    savedPolicy.write(QJsonDocument(persisted).toJson());savedPolicy.close();
    SpotifyApi oneHourLater(&network,&auth);oneHourLater.setRequestPolicyFile(policyFile);
    const auto remaining=oneHourLater.importBlock()["retry_after"].toLongLong();
    require(remaining>=59766&&remaining<=59767,"wait was not recalculated on restart");
    require(spotify_request::retryAfter("Wed, 21 Oct 2015 07:28:10 GMT","Wed, 21 Oct 2015 07:28:00 GMT",0)==10,"HTTP date parser ignored service clock");
    require(spotify_request::retryAfter("999999999999999999999999999999",{},0)==std::numeric_limits<qint64>::max(),"Retry-After overflow reduced wait");
    require(spotify_request::retryAfter("-1",{},0)==-1&&spotify_request::retryAfter({}, {},0)==-1,"invalid Retry-After invented a deadline");
    // A legacy /search limit could reappear weeks later when the new
    // uptime overtook the original sample. No live requests for migration.
    {
      const auto path = quotaFiles.filePath("legacy.json");
      const auto now = QDateTime::currentMSecsSinceEpoch();
      const int sentBefore = network.sent.size();
      auto legacy = [&](int version, qint64 age, qint64 retry, QString boot = {}) {
        const qint64 received = now - age;
        QJsonObject limit{{"family","GET /v1/search"},{"reason","QUOTA_EXCEEDED"},
                          {"received",received},{"deadline",received + qMax<qint64>(retry,0)*1000},
                          {"retryAfter",retry},{"monotonic",api.steadyNowMs()},{"bootId",boot}};
        QFile file(path);
        require(file.open(QIODevice::WriteOnly | QIODevice::Truncate),"legacy fixture");
        file.write(QJsonDocument(QJsonObject{{"version",version},{"limits",QJsonArray{limit}}}).toJson());
      };
      for (int version : {1,2}) {
        legacy(version,17LL*86400000,54474);
        SpotifyApi expired(&network,&auth);
        expired.setRequestPolicyFile(path);
        require(expired.importBlock().isEmpty() && expired.rateLimitMessage().isEmpty(),"expired 429 revived");
        QFile file(path);
        require(file.open(QIODevice::ReadOnly),"migration unreadable");
        const auto state=QJsonDocument::fromJson(file.readAll()).object();
        require(state["version"]==2 && state["limits"].toArray().isEmpty(),"expired 429 left on disk");
      }
      legacy(1,3600000,54474);
      for (int i=0;i<2;++i) {
        SpotifyApi active(&network,&auth);
        active.setRequestPolicyFile(path);
        auto left=active.importBlock()["retry_after"].toLongLong();
        require(left>=50864 && left<=50874,"migration changed active wait");
      }
      legacy(1,17LL*86400000,-1);
      SpotifyApi manual(&network,&auth);
      manual.setRequestPolicyFile(path);
      require(manual.importBlock()["retry_after"].toLongLong()==-1,"unknown 429 lost on migration");
      if (!api.currentBootId().isEmpty()) {
        legacy(2,17LL*86400000,54474,api.currentBootId());
        SpotifyApi jumped(&network,&auth);
        jumped.setRequestPolicyFile(path);
        require(jumped.importBlock()["retry_after"].toLongLong()>54464,"same-boot clock jump bypassed 429");
      }
      require(network.sent.size()==sentBefore,"migration sent requests");
    }
    QFile durations(":/spotify-test/retry-durations.tsv");require(durations.open(QIODevice::ReadOnly),"duration fixtures missing");
    while(!durations.atEnd()){
      const auto parts=durations.readLine().trimmed().split('\t');
      require(parts.size()==2&&spotify_request::duration(parts[0].toLongLong())==QString::fromUtf8(parts[1]),"duration fixture mismatch");
    }
    SpotifyApi unknown(&network,&auth);
    network.respond=[](const auto &,const auto &){return Response{429,"{}",false,0,""};};
    status=-1;unknown.importLookup("/search",{},done,{}, {},false);
    require(spin([&]{return status==429;})&&result.object()["error"].toObject()["reason"]=="UNKNOWN_429"&&
        result.object()["retry_after"].toInteger()==-1,"missing reason or wait was invented");
    const int blockedRequests=network.sent.size();
    unknown.m_cooldowns["*"]=QDeadlineTimer(0);
    status=-1;unknown.importLookup("/search",{},done,{}, {},false);
    require(status==429&&network.sent.size()==blockedRequests&&unknown.importBlock()["retry_allowed"].toBool(),"unknown wait tried automatically");
    network.respond=[](const auto &,const auto &){return Response{200,R"({"tracks":{"items":[]}})"};};
    status=-1;unknown.importLookup("/search",{},done,{}, {},true);
    require(spin([&]{return status==200;})&&network.sent.size()==blockedRequests+1&&unknown.importBlock().isEmpty(),"explicit probe did not clear unknown wait");

    // 0.19.1: session cache (hit, uncacheable player/queue, mutation invalidation, stale-while-429),
    // reboot bootId elapsed math, and Client ID switch reset.
    {
      QTemporaryDir sessionDir;
      FakeNetwork sNet;
      AuthManager sAuth(&sNet);
      fakeAuth(sAuth);
      SpotifyApi sApi(&sNet, &sAuth);
      const QString policyPath = sessionDir.filePath("policy.json");
      const QString cachePath = sessionDir.filePath("session-cache.json");
      sApi.setRequestPolicyFile(policyPath);
      sApi.setSessionCacheFile(cachePath);
      sNet.respond = [](const QNetworkRequest &req, const QByteArray &) {
        if (req.url().path() == "/v1/me/playlists")
          return Response{200, R"({"items":[{"id":"p1"}]})"};
        if (req.url().path() == "/v1/albums/cached123")
          return Response{200, R"({"id":"cached123","tracks":{"items":[]}})"};
        if (req.url().path() == "/v1/me/player")
          return Response{200, R"({"is_playing":false})"};
        return Response{200, "{}"};
      };
      int st = -1; QJsonDocument out;
      auto cb = [&](int s, const QJsonDocument &d) { st = s; out = d; };
      sApi.get("/me/playlists", {{"limit", 20}}, cb);
      require(spin([&]{ return st == 200; }), "playlists GET failed");
      const int sentAfterFirst = sNet.sent.size();
      st = -1; sApi.get("/me/playlists", {{"limit", 20}}, cb);
      require(st == 200 && sNet.sent.size() == sentAfterFirst, "session cache did not serve repeated playlists GET");
      st = -1; sApi.get("/me/player", {}, cb);
      require(spin([&]{ return st == 200; }), "player GET failed");
      st = -1; sApi.get("/me/player", {}, cb);
      require(spin([&]{ return st == 200; }) && sNet.sent.size() == sentAfterFirst + 2, "real-time me/player must never be cached");
      sApi.post("/me/playlists", {}, QJsonDocument::fromJson(R"({"name":"Nova"})"), cb);
      require(spin([&]{ return st == 200; }), "playlist POST failed");
      const int beforeReload = sNet.sent.size();
      st = -1; sApi.get("/me/playlists", {{"limit", 20}}, cb);
      require(spin([&]{ return st == 200; }) && sNet.sent.size() == beforeReload + 1, "POST did not invalidate playlists cache");
      st = -1; sApi.get("/albums/cached123", {}, cb);
      require(spin([&]{ return st == 200; }), "album seed failed");
      sNet.respond = [](const auto &, const auto &) { return Response{429, R"({"error":{"reason":"QUOTA_EXCEEDED"}})", false, 0, "7200"}; };
      st = -1; sApi.get("/me/player", {}, cb);
      require(spin([&]{ return st == 429; }) && sApi.isRateLimited(), "429 quota did not activate");
      const int duringBlockSent = sNet.sent.size();
      sApi.m_sessionCache[0].savedAt -= 700000; // expire playlists? check album stale fallback specifically:
      for (auto &entry : sApi.m_sessionCache)
        if (entry.url.path() == "/v1/albums/cached123") entry.savedAt -= 700000;
      st = -1; sApi.get("/albums/cached123", {}, cb);
      require(st == 200 && sNet.sent.size() == duringBlockSent && out.object()["id"] == "cached123",
              "stale-while-429 fallback did not return cached album");

      // Reboot detection via changed bootId even when monotonic == 0 (new boot uptime >= old uptime):
      QFile pf(policyPath);
      require(pf.open(QIODevice::ReadOnly), "policy v2 missing");
      auto pObj = QJsonDocument::fromJson(pf.readAll()).object();
      pf.close();
      auto pArr = pObj["limits"].toArray();
      require(!pArr.isEmpty(), "saved limits missing");
      for (qsizetype i = 0; i < pArr.size(); ++i) {
        auto it = pArr[i].toObject();
        it["bootId"] = QStringLiteral("00000000-0000-4000-8000-previousboot");
        it["monotonic"] = 0;
        it["received"] = it["received"].toInteger() - 3600000;
        it["deadline"] = it["deadline"].toInteger() - 3600000;
        pArr[i] = it;
      }
      pObj["limits"] = pArr;
      require(pf.open(QIODevice::WriteOnly | QIODevice::Truncate), "policy rewrite failed");
      pf.write(QJsonDocument(pObj).toJson());
      pf.close();
      SpotifyApi afterBoot(&sNet, &sAuth);
      afterBoot.setRequestPolicyFile(policyPath);
      const qint64 remAfterBoot = afterBoot.importBlock()["retry_after"].toLongLong();
      require(remAfterBoot >= 3598 && remAfterBoot <= 3602, "changed bootId failed to subtract wall clock time");

      // Switching Client ID must clear old client's cooldown, whereas logout with same Client ID preserves it.
      SpotifyApi sameClient(&sNet, &sAuth);
      sameClient.setRequestPolicyFile(policyPath);
      sAuth.logout();
      require(sameClient.isRateLimited(), "logout with same Client ID must preserve cooldown");
      sAuth.setClientId(QStringLiteral("0123456789abcdef0123456789abcdef"));
      require(!sameClient.isRateLimited() && sameClient.importBlock().isEmpty(),
              "switching Client ID retained old app quota block");
    }
    std::cout << "PASS catalog cache, full Retry-After, independent endpoint waits, short recovery and account clear\n";
  }
  static void networkAndResume() {
    QTemporaryDir storage;
    FakeNetwork network;
    AuthManager auth(&network); // --local-only disables all credential reads.
    SpotifyApi api(&network, &auth);
    LibrespotProcess engine(nullptr, storage.path());
    Player player(&api, &engine, &auth);
    fakeAuth(auth);
    engine.m_state = LibrespotProcess::Ready;
    player.m_trackUri = "spotify:track:old";
    player.m_durationMs = 200000;
    player.m_positionBase = 12345;
    player.m_isPlaying = true;
    player.m_localDeviceId = player.m_activeDeviceId = "local-device";
    player.m_lastUris = {"spotify:track:first", "spotify:track:old",
                         "spotify:track:last"};
    player.rememberForResume();
    const auto resume = player.m_resumeBody;
    require(resume["uris"].toArray().size() == 3 &&
                resume["position_ms"].toInt() == 12345,
            "lost position or queue during engine restart");
    int playStatus = 0, plays = 0;
    network.respond = [&](const QNetworkRequest &req, const QByteArray &) {
      if (req.url().path().endsWith("/play")) {
        ++plays;
        return Response{playStatus};
      }
      if (req.url().path().endsWith("/devices"))
        return Response{
            200,
            QJsonDocument(
                QJsonObject{{"devices", QJsonArray{QJsonObject{
                                            {"id", "local-device"},
                                            {"name", engine.deviceName()}}}}})
                .toJson()};
      return Response{};
    };
    player.resumeAfterEngineRestart();
    require(spin([&] { return !player.m_resumeInFlight; }),
            "failed resume callback stuck");
    require(player.m_resumeBody == resume && player.m_resumeAttempts == 1,
            "network status zero discarded resume intent");
    playStatus = 204;
    player.resumeAfterEngineRestart();
    require(spin([&] { return player.m_resumeBody.isEmpty(); }),
            "successful resume retained stale intent");
    require(plays == 2, "resume retry missing");

    engine.m_state = LibrespotProcess::Starting;
    player.m_localDeviceId.clear();
    player.m_activeDeviceId.clear();
    player.playUris({"spotify:track:new-choice"});
    require(plays == 2 && !player.m_resumeBody.isEmpty(),
            "new selection lost while engine reconnecting");
    engine.m_state = LibrespotProcess::Ready;
    player.findLocalDevice(2);
    require(spin([&] { return player.m_resumeBody.isEmpty() && plays == 3; }),
            "new selection did not play after rediscovery");
    require(network.sent.last().body.contains("new-choice"),
            "old track overwrote new selection");

    // A scheduled API retry for the OLD play must not run after a new choice.
    player.m_resumeBody = resume;
    player.m_resumeInFlight = false;
    int oldPlays = 0, newPlays = 0;
    network.respond = [&](const QNetworkRequest &req, const QByteArray &body) {
      if (req.url().path().endsWith("/play")) {
        if (body.contains("old")) {
          ++oldPlays;
          return Response{503};
        }
        ++newPlays;
      }
      return Response{};
    };
    player.resumeAfterEngineRestart();
    require(spin([&] { return oldPlays == 1; }), "old request not issued");
    wait(20); // Let SpotifyApi schedule the transient retry.
    player.playUris({"spotify:track:newer-choice"});
    wait(1000);
    require(oldPlays == 1 && newPlays == 1 && player.m_resumeBody.isEmpty(),
            "cancelled resume reissued an old track");
    player.m_resumeBody = resume;
    player.m_isPlaying = true;
    player.togglePlay();
    require(player.m_resumeBody.isEmpty() && !engine.m_expectedPlayback,
            "pause did not cancel resume/watchdog intent");
    player.m_resumeBody = resume;
    player.m_isPlaying = false;
    player.pause();
    require(player.m_resumeBody.isEmpty(),
            "hub pause retained a pending resume while already stopped");
    std::cout << "PASS resume position/queue, failed request retained, new "
                 "choice during reconnect, cancelled API retries, pause\n";
  }
  // Chaves de áudio que deixam de chegar fazem o librespot pular a fila inteira.
  static void skipCascade() {
    QTemporaryDir storage;
    FakeNetwork network;
    AuthManager auth(&network);
    SpotifyApi api(&network, &auth);
    LibrespotProcess engine(nullptr, storage.path());
    Player player(&api, &engine, &auth);
    fakeAuth(auth);
    engine.m_state = LibrespotProcess::Ready;
    engine.m_restartBaseMs = 600000;
    int lost = 0;
    QObject::connect(&engine, &LibrespotProcess::sessionLost, &engine, [&] { ++lost; });
    const QString first = "spotify:track:" + QString(22, 'a'), second = "spotify:track:" + QString(22, 'b');
    player.m_trackUri = "spotify:track:" + QString(22, 'c');
    player.m_contextUri = "spotify:album:" + QString(22, 'd');
    player.m_isPlaying = true;
    player.m_durationMs = 200000;
    player.m_positionBase = 9000;
    player.m_localDeviceId = player.m_activeDeviceId = "local-device";
    auto feed = [&](const QString &line) { engine.m_buffer += line.toUtf8() + '\n'; engine.onReadyRead(); };
    auto skip = [&](const QString &uri) {
      feed("[2026-10-27T01:49:40Z ERROR librespot_playback::player] Skipping to next track, unable to load track <SpotifyUri(\"" + uri + "\")>: ()");
    };
    // Faixa de fato indisponível (sem timeout de chave): o librespot segue, sem reinício.
    skip(first); skip(second);
    require(lost == 0 && engine.state() == LibrespotProcess::Ready, "really unavailable tracks restarted the engine");
    feed("[2026-10-27T01:49:35Z ERROR librespot_core::audio_key] Audio key response timeout");
    skip(first);
    require(lost == 0, "a single key timeout restarted the engine");
    skip(first);
    require(lost == 0, "the second try of the same track restarted the engine");
    feed("[2026-10-27T01:49:42Z ERROR librespot_core::audio_key] Audio key response timeout");
    skip(second);
    require(lost == 1 && engine.state() == LibrespotProcess::Starting, "key-timeout cascade was not stopped");
    const auto resume = player.m_resumeBody;
    require(resume["offset"].toObject()["uri"].toString() == first && resume["position_ms"].toInt() == 0 &&
                resume["context_uri"].toString() == player.m_contextUri,
            "resume did not return to the first skipped track");
    require(engine.takeFailedTrack().isEmpty(), "failed track was reused by a later recovery");
    engine.stop();
    std::cout << "PASS skip cascade: key timeouts restart once and resume from the first skipped track\n";
  }
  static void volumeControl() {
    QTemporaryDir storage;
    FakeNetwork network;
    AuthManager auth(&network);
    SpotifyApi api(&network, &auth);
    LibrespotProcess engine(nullptr, storage.path());
    Player player(&api, &engine, &auth);
    fakeAuth(auth);
    player.m_trackUri = "spotify:track:volume-fixture";
    QJsonObject state{{"is_playing",false},{"progress_ms",0},
      {"device",QJsonObject{{"id","volume-device"},{"volume_percent",60}}},
      {"item",QJsonObject{{"uri",player.m_trackUri},{"duration_ms",200000}}}};
    player.applyState(state);
    QList<int> values;
    QList<QString> devices;
    int responseDelay = 320, responseStatus = 204, pollDelay = 0;
    network.respond = [&](const QNetworkRequest &req, const QByteArray &) {
      if (req.url().path().endsWith("/volume")) {
        QUrlQuery query(req.url());
        values << query.queryItemValue("volume_percent").toInt();
        devices << query.queryItemValue("device_id");
        return Response{responseStatus,{},false,responseDelay};
      }
      if (req.url().path() == "/v1/me/player")
        return Response{200,QJsonDocument(state).toJson(),false,pollDelay};
      return Response{};
    };
    // A long gesture must send while still moving, without overlapping PUTs.
    for (int i=0;i<24;++i) {
      player.setVolume(65+i%18);
      spin([]{return false;},30);
      player.applyState(state);
      require(player.volume()==65+i%18,"stale volume changed a live drag");
    }
    require(values.size()>=2 && values.size()<=3,"volume is debounced until release or requests overlap");
    player.setVolume(23);
    require(spin([&]{return !player.m_volumeInFlight && player.m_pendingVolume<0;},1800),"latest volume never dispatched");
    require(values.last()==23 && player.volume()==23,"last drag value was lost");
    require(std::all_of(devices.begin(),devices.end(),[](const auto &d){return d=="volume-device";}),"volume targeted another device");
    player.applyState(state);
    require(player.volume()==23,"post-ACK stale poll pulled volume back");
    player.m_pollTimer.stop();

    // A GET created before the write must remain obsolete even after the guard.
    responseDelay=20;pollDelay=450;
    player.refresh();player.setVolume(41);
    require(spin([&]{return !player.m_volumeInFlight && player.m_pendingVolume<0;},700),"second volume write stuck");
    player.m_volumeIntentClock.invalidate();
    require(spin([&]{return !player.m_requestInFlight;},700),"delayed volume GET stuck");
    require(player.volume()==41,"pre-write GET applied after the settle window");
    player.m_pollTimer.stop();
    state["device"]=QJsonObject{{"id","volume-device"},{"volume_percent",52}};
    player.applyState(state);
    require(player.volume()==52,"external Connect volume never reconciled");

    // Coalesce zero/100 endpoints, and do not leak a pending write on transfer.
    player.setVolume(-500);player.setVolume(500);
    require(player.volume()==100,"volume endpoints not clamped");
    require(spin([&]{return !player.m_volumeInFlight && player.m_pendingVolume<0;},800),"clamped volume write stuck");
    require(values.last()==100,"clamped target changed in transport");
    player.setVolume(0);
    require(spin([&]{return !player.m_volumeInFlight && player.m_pendingVolume<0;},800)&&values.last()==0,"mute not exact zero");
    int before=values.size();
    player.setVolume(61);
    state["device"]=QJsonObject{{"id","other-device"},{"volume_percent",17}};
    player.applyState(state);spin([]{return false;},180);
    require(values.size()==before && player.volume()==17,"pending volume leaked across devices");

    responseDelay=320;player.setVolume(44);
    require(spin([&]{return values.size()>before;},600),"old route request missing");
    state["device"]=QJsonObject{{"id","third-device"},{"volume_percent",15}};
    player.applyState(state);responseDelay=20;player.setVolume(42);
    require(spin([&]{return !player.m_volumeInFlight && player.m_pendingVolume<0;},800),"new route volume stuck");
    spin([]{return false;},350);
    require(player.volume()==42 && values.last()==42 && devices.last()=="third-device",
            "old route ACK affected the new route");
    before=values.size();player.m_pollTimer.stop();

    // A superseded 429 must release the serialized slot, not retry old loudness.
    responseStatus=429;responseDelay=20;pollDelay=0;
    player.setVolume(67);
    require(spin([&]{return values.size()>before;},600),"rate-limited write missing");
    spin([]{return false;},60);responseStatus=204;player.setVolume(29);
    require(spin([&]{return !player.m_volumeInFlight && player.m_pendingVolume<0;},1800),"superseded retry blocked latest volume");
    require(values.size()==before+2 && values.last()==29,"obsolete volume retried after supersession");
    player.m_pollTimer.stop();
    responseStatus=403;QString notice;
    QObject::connect(&player,&Player::message,&player,[&](const auto &s){notice=s;});
    player.setVolume(30);
    require(spin([&]{return !notice.isEmpty();},800),"refused volume failed silently");
    require(!player.m_volumeInFlight && !player.m_volumeIntentClock.isValid(),"refused volume left reconciliation blocked");
    player.cancelVolume();player.m_pollTimer.stop();

    // O motor recém-reiniciado informa o próprio volume inicial: um salto grande
    // não substitui a escolha do usuário; pequenas diferenças e outros aparelhos sim.
    responseStatus=204;responseDelay=20;pollDelay=0;
    player.m_localDeviceId="local-volume";player.m_volumeIntentClock.invalidate();
    state["device"]=QJsonObject{{"id","local-volume"},{"volume_percent",30}};
    player.applyState(state);
    require(player.volume()==30&&player.playingHere(),"local route fixture");
    before=values.size();player.m_engineReadyClock.start();
    state["device"]=QJsonObject{{"id","local-volume"},{"volume_percent",100}};
    player.applyState(state);
    require(player.volume()==30,"engine initial volume replaced the user's volume");
    require(spin([&]{return values.size()>before&&!player.m_volumeInFlight;},800)&&values.last()==30&&devices.last()=="local-volume","user volume was not reasserted on the new engine");
    player.m_volumeIntentClock.invalidate();player.m_pollTimer.stop();
    player.applyState(state);
    require(player.volume()==100,"reassert must be one-shot; later remote changes are reconciled");
    player.m_engineReadyClock.start();player.m_volumeIntentClock.invalidate();
    state["device"]=QJsonObject{{"id","local-volume"},{"volume_percent",95}};
    player.applyState(state);
    require(player.volume()==95,"small differences after a restart are accepted");
    player.m_engineReadyClock.invalidate();player.m_pollTimer.stop();

    // Mudo volta ao volume anterior, não a um valor fixo.
    player.setVolume(45);
    require(spin([&]{return !player.m_volumeInFlight && player.m_pendingVolume<0;},800),"pre-mute volume stuck");
    player.toggleMute();
    require(spin([&]{return !player.m_volumeInFlight && player.m_pendingVolume<0;},800)&&player.volume()==0&&values.last()==0,"mute did not reach zero");
    player.toggleMute();
    require(spin([&]{return !player.m_volumeInFlight && player.m_pendingVolume<0;},800)&&player.volume()==45&&values.last()==45,"unmute did not restore the previous volume");
    player.cancelVolume();player.m_pollTimer.stop();
    std::cout << "PASS volume: throttle, serialized latest value, stale GETs, endpoints, device transfer, retry supersession and refusal\n";
  }
  static void remoteTransport() {
    QTemporaryDir storage;
    FakeNetwork network;
    AuthManager auth(&network);
    SpotifyApi api(&network, &auth);
    tonal::audio::AudioEngine audio(nullptr, storage.path()+"/audio");
    LibrespotProcess engine(nullptr, storage.path());
    Player player(&api, &engine, &auth);
    player.setAudioEngine(&audio);
    fakeAuth(auth);
    player.m_localDeviceId="local-device";
    player.m_trackUri="spotify:track:fixture";
    QJsonObject state{{"is_playing",true},{"progress_ms",30000},
      {"device",QJsonObject{{"id","local-device"}}},
      {"item",QJsonObject{{"uri","spotify:track:fixture"}}}};
    audio.setSpotifyPaused(true);
    player.applyState(state);
    require(!audio.spotifyPaused(),"remote resume left the native sink paused");
    state["is_playing"]=false;player.applyState(state);
    require(audio.spotifyPaused(),"remote pause left the native sink running");
    state["is_playing"]=true;state["device"]=QJsonObject{{"id","other-device"}};
    player.applyState(state);
    require(audio.spotifyPaused(),"foreign device resumed the local sink");
    state["device"]=QJsonObject{{"id","local-device"}};
    player.applyState(state);player.pause();player.applyState(state);
    require(audio.spotifyPaused(),"eventually consistent state undid a recent pause");
    player.m_transportIntentClock.invalidate();player.applyState(state);
    require(!audio.spotifyPaused(),"confirmed remote resume failed after intent guard");
    const auto oldState=QJsonDocument(state).toJson();
    network.respond=[oldState](const QNetworkRequest &req,const QByteArray &){
      return req.url().path().endsWith("/player") ? Response{200,oldState,false,100} : Response{};
    };
    player.refresh();player.pause();
    require(spin([&]{return !player.m_requestInFlight;}),"stale state request stuck");
    require(!player.m_isPlaying&&audio.spotifyPaused(),"in-flight GET overrode explicit pause");
    int plays=0,shuffles=0;QByteArray played;network.respond=[&](const QNetworkRequest&req,const QByteArray&body){if(req.url().path().endsWith("/shuffle")){++shuffles;return Response{};}if(req.url().path().endsWith("/play")){++plays;played=body;return Response{204,{},false,65};}return Response{};};
    player.playOrderedUris({"spotify:track:old-mix"});player.pause();spin([]{return false;},120);require(plays==1&&shuffles==0&&audio.spotifyPaused(),"pending mix overrode explicit pause");
    plays=0;player.playOrderedUris({"spotify:track:old-mix"});player.playUris({"spotify:track:new-selection"});spin([]{return false;},120);require(plays==2&&shuffles==0&&played.contains("new-selection"),"late ordered response changed new selection");
    std::cout<<"PASS remote Connect pause/resume, foreign device and stale poll guards\n";
  }
  // 0.13.0: drag seeks become one request, a late GET cannot pull the bar
  // back, a pending seek never reaches the next track, and reapplying the
  // queue at the current track uses "now + measured latency".
  static void seekAndRequeue() {
    QTemporaryDir storage;
    FakeNetwork network;
    AuthManager auth(&network);
    SpotifyApi api(&network, &auth);
    tonal::audio::AudioEngine audio(nullptr, storage.path()+"/audio");
    LibrespotProcess engine(nullptr, storage.path());
    Player player(&api, &engine, &auth);
    player.setAudioEngine(&audio);
    fakeAuth(auth);
    player.m_localDeviceId="local-device";
    QJsonObject state{{"is_playing",true},{"progress_ms",30000},
      {"device",QJsonObject{{"id","local-device"}}},
      {"item",QJsonObject{{"uri","spotify:track:fixture"},{"duration_ms",200000}}}};
    player.applyState(state);
    const int beforeStale=player.positionMs();
    state["progress_ms"]=29500;player.applyState(state);
    require(player.positionMs()>=beforeStale,"small stale poll rewound a playing track");
    state["progress_ms"]=20000;player.applyState(state);
    require(qAbs(player.positionMs()-20000)<250,"large external backward seek was ignored");
    state["progress_ms"]=30000;player.applyState(state);
    QList<int> seeks;QByteArray playBody;
    network.respond=[&](const QNetworkRequest &req,const QByteArray &body){
      if(req.url().path().endsWith("/seek"))seeks<<QUrlQuery(req.url()).queryItemValue("position_ms").toInt();
      if(req.url().path().endsWith("/play"))playBody=body;
      return Response{};
    };
    player.seek(60000);player.seek(90000);player.seek(120000);
    require(qAbs(player.positionMs()-120000)<250,"seek target not shown immediately");
    require(spin([&]{return seeks.size()==1;},800)&&seeks.first()==120000,"drag seeks were not coalesced into the last position");
    spin([]{return false;},150);
    require(seeks.size()==1,"extra seek request after release");
    player.applyState(state);
    require(qAbs(player.positionMs()-120000)<1000,"stale GET pulled the bar back after seek");
    state["progress_ms"]=120400;player.applyState(state);
    require(qAbs(player.positionMs()-120400)<250,"confirmed remote position ignored");
    player.seek(150000);player.next();spin([]{return false;},150);
    require(seeks.size()==1,"pending seek leaked into the next track");
    require(playBody.isEmpty(), "seeking unexpectedly sent a play request");
    std::cout<<"PASS seek coalescing and stale poll guard\n";
  }
  // 0.13.1: repeat survives new selections and stale polls, a failed change
  // is reverted and explained, skipping leaves track repeat, the applied mix
  // is the queue shown, and the player buttons apply modes directly.
  static void repeatAndMixQueue() {
    QTemporaryDir storage;
    FakeNetwork network;
    AuthManager auth(&network);
    SpotifyApi api(&network, &auth);
    tonal::audio::AudioEngine audio(nullptr, storage.path()+"/audio");
    LibrespotProcess engine(nullptr, storage.path());
    Player player(&api, &engine, &auth);
    player.setAudioEngine(&audio);
    fakeAuth(auth);
    player.m_localDeviceId="local-device";
    QJsonObject state{{"is_playing",true},{"progress_ms",30000},{"repeat_state","off"},
      {"device",QJsonObject{{"id","local-device"}}},
      {"item",QJsonObject{{"uri","spotify:track:a"},{"duration_ms",200000}}}};
    player.applyState(state);
    QStringList repeats;int plays=0,queueGets=0,repeatStatus=204;
    network.respond=[&](const QNetworkRequest &req,const QByteArray &){
      const auto path=req.url().path();
      if(path.endsWith("/repeat")){repeats<<QUrlQuery(req.url()).queryItemValue("state");return Response{repeatStatus};}
      if(path.endsWith("/play"))++plays;
      if(path.endsWith("/queue"))++queueGets;
      return Response{};
    };
    player.cycleRepeat();
    require(player.repeatMode()=="context"&&spin([&]{return repeats.size()==1;},800)&&repeats[0]=="context","repeat change not sent");
    player.applyState(state);
    require(player.repeatMode()=="context","stale GET undid the repeat change");
    player.m_repeatClock.invalidate();
    player.playUris({"spotify:track:b"});
    require(spin([&]{return plays==1&&repeats.size()==2;},800)&&repeats[1]=="context","repeat not reapplied after a new selection");
    player.applyState(state);
    require(player.repeatMode()=="context","selection reset shown as repeat off");
    player.m_repeatClock.invalidate();player.m_selectionClock.invalidate();
    state["repeat_state"]="context";player.applyState(state);
    player.cycleRepeat();
    require(player.repeatMode()=="track"&&spin([&]{return repeats.size()==3;},800)&&repeats[2]=="track","track repeat not sent");
    player.next();
    require(player.repeatMode()=="context","skipping ahead must leave track repeat");
    QString notice;QObject::connect(&player,&Player::message,&player,[&](const QString &m){notice=m;});
    repeatStatus=403;player.cycleRepeat();
    require(spin([&]{return !notice.isEmpty();},800)&&player.repeatMode()=="context","failed repeat change not reverted and explained");
    repeatStatus=204;
    player.m_trackUri="spotify:track:a";
    auto row=[](const QString &id,bool external){return QVariant(QVariantMap{{"provider","Spotify"},{"uri","spotify:track:"+id},{"title","Title "+id},{"artist","Artist "+id},{"image","https://i/"+id},{"durationMs",180000},{"mixExternal",external}});};
    player.setOrderedQueue({row("a",false),row("x",true),row("c",false)});
    int finished=-1;QObject::connect(&player,&Player::queueRefreshFinished,&player,[&](int s){finished=s;});
    queueGets=0;player.refreshQueue();
    require(finished==200&&queueGets==0&&player.queue().size()==2&&player.queue()[0].toMap()["mixExternal"].toBool()&&player.queue()[0].toMap()["name"]=="Title x","applied mix not shown as the queue");
    bool replaced=false;QObject::connect(&player,&Player::selectionReplaced,&player,[&]{replaced=true;});
    player.playOrderedUris({"spotify:track:a","spotify:track:c"});
    require(!replaced&&!player.m_orderedRows.isEmpty(),"an applied mix was treated as a plain selection");
    player.playUris({"spotify:track:z"});
    require(replaced&&player.m_orderedRows.isEmpty(),"a plain selection kept the old mix queue");

    MusicCompanion music(nullptr, storage.path()+"/companion");
    ListeningMix mix(&api,&music);
    QVariantList source;for(int i=0;i<6;++i)source<<QVariantMap{{"provider","Spotify"},{"id",QString("spotify:track:s%1").arg(i)},{"uri",QString("spotify:track:s%1").arg(i)},{"title",QString("Song %1").arg(i)},{"artist","Hole"},{"albumId","album"},{"year",1994}};
    int resumed=0;QVariantList applied;QObject::connect(&mix,&ListeningMix::resumeReady,&mix,[&](const QVariantList &rows,int){++resumed;applied=rows;});
    bool reordered=false;
    for(int attempt=0;attempt<6&&!reordered;++attempt){
      mix.applyModes(source,true,false,false);
      require(resumed==attempt+1&&applied.size()==6&&applied[0]==source[0],"shake must apply now and keep the current song first");
      reordered=applied!=source;
    }
    require(reordered&&mix.queueFor("spotify:track:s0").size()==6,"shake did not change the applied queue");
    mix.applyModes(source,false,true,false);
    require(mix.randomEnabled()&&applied[0]==source[0],"random mode not applied from the current song");
    mix.forgetApplied();
    require(!mix.randomEnabled()&&mix.queueFor("spotify:track:s0").isEmpty(),"a plain selection kept the mix modes");
    network.respond=[](const QNetworkRequest &,const QByteArray &){return Response{200,{},true};};
    const int before=resumed;
    mix.applyModes(source,false,false,true);mix.cancel();spin([]{return false;},150);
    require(resumed==before&&!mix.busy(),"cancelled discovery still replaced the queue");
    std::cout<<"PASS repeat persistence, ordered mix queue and direct mode buttons\n";
  }
  static void queueInsertion(){
    QTemporaryDir storage;FakeNetwork network;AuthManager auth(&network);SpotifyApi api(&network,&auth);
    class QueueEngine : public LibrespotProcess {
    public:
      using LibrespotProcess::LibrespotProcess;
      bool available=true;
      QList<QPair<quint64,QStringList>> commands;
      bool queueEditingAvailable() const override {return available;}
      bool writeQueueEdit(quint64 serial,const QStringList &uris) override {
        commands.append({serial,uris});
        return true;
      }
      void confirm() {emit queueEditFinished(commands.last().first,true);}
    };
    QueueEngine engine(nullptr,storage.path());Player player(&api,&engine,&auth);fakeAuth(auth);
    player.m_localDeviceId=player.m_activeDeviceId="local-device";player.m_trackUri="spotify:track:AAAAAAAAAAAAAAAAAAAAAA";
    auto row=[](const QString &id,bool external=false){return QVariantMap{{"uri","spotify:track:"+id},{"title",id},{"mixExternal",external}};};
    player.setOrderedQueue({row("AAAAAAAAAAAAAAAAAAAAAA"),row("BBBBBBBBBBBBBBBBBBBBBB",true),row("CCCCCCCCCCCCCCCCCCCCCC")});
    int transportWrites=0;
    network.respond=[&](const QNetworkRequest &r,const QByteArray &){
      if(r.url().path().endsWith("/play") || r.url().path().endsWith("/seek") || r.url().path().endsWith("/repeat") || r.url().path().endsWith("/shuffle"))++transportWrites;
      return Response{};
    };
    player.insertInQueue(row("DDDDDDDDDDDDDDDDDDDDDD"),true);
    require(player.queueEditPending()&&!player.m_isPlaying&&transportWrites==0&&player.queue().size()==3,"queue insertion must preserve a pause");
    require(player.queue()[0].toMap()["uri"]=="spotify:track:DDDDDDDDDDDDDDDDDDDDDD"&&player.m_orderedRows[2].toMap()["mixExternal"].toBool(),"next insertion lost order or discovery");
    player.insertInQueue(row("DDDDDDDDDDDDDDDDDDDDDD"),false);
    require(player.m_orderedRows.size()==5&&player.m_orderedRows.last().toMap()["uri"]=="spotify:track:DDDDDDDDDDDDDDDDDDDDDD","last insertion must preserve duplicate occurrences");
    require(engine.commands.size()==1,"rapid queue edits must be coalesced while waiting for confirmation");
    engine.confirm();
    require(engine.commands.size()==2&&engine.commands.last().second.size()==5,"the engine did not receive the latest order");
    engine.confirm();
    require(!player.queueEditPending()&&!player.m_isPlaying&&transportWrites==0,"queue acknowledgement changed paused transport");
    player.m_isPlaying=true;
    auto letters=[&]{QStringList result;for(const auto &v:player.queue())result<<v.toMap()["name"].toString().left(1);return result.join("");};
    player.setOrderedQueue({row("AAAAAAAAAAAAAAAAAAAAAA"),row("BBBBBBBBBBBBBBBBBBBBBB")});
    player.insertInQueue(row("CCCCCCCCCCCCCCCCCCCCCC"),1);
    player.insertInQueue(row("DDDDDDDDDDDDDDDDDDDDDD"),2);
    require(letters()=="CDB","an addition must play after the track placed as next");
    player.insertInQueue(row("EEEEEEEEEEEEEEEEEEEEEE"),1);
    player.insertInQueue(row("FFFFFFFFFFFFFFFFFFFFFF"),2);
    require(letters()=="ECDFB","the latest next must lead and additions must follow the next block");
    for(int i=0;i<6&&player.queueEditPending();++i)engine.confirm();
    require(!player.queueEditPending(),"next/add edits were not confirmed");
    player.setOrderedQueue({row("AAAAAAAAAAAAAAAAAAAAAA"),row("BBBBBBBBBBBBBBBBBBBBBB",true)});
    player.insertInQueue(row("CCCCCCCCCCCCCCCCCCCCCC"),2);
    player.insertInQueue(row("DDDDDDDDDDDDDDDDDDDDDD"),2);
    player.insertInQueue(row("CCCCCCCCCCCCCCCCCCCCCC"),2);
    auto ids=[&]{QStringList result;for(const auto &v:player.queue())result<<v.toMap()["name"].toString().left(1);return result.join("");};
    require(ids()=="CDCB","manual additions must remain FIFO before the original selection");
    auto token=player.queueEditToken();
    require(!player.editQueue(token,{0,0}),"same occurrence submitted twice must be rejected");
    require(player.editQueue(token,{3,2,0})&&ids()=="BCC","edit must move and remove individual occurrences");
    require(!player.editQueue(token,{}),"a stale snapshot must not clear a newer queue");
    require(player.editQueue(player.queueEditToken(),{1,0,2}),"reorder the last manual addition");
    player.insertInQueue(row("DDDDDDDDDDDDDDDDDDDDDD"),2);
    require(ids()=="CDBC","add after the most recent surviving addition even after drag");
    require(player.editQueue(player.queueEditToken(),{})&&player.queue().isEmpty()&&
            player.m_orderedRows.size()==1&&player.queueEditPending()&&transportWrites==0,
            "clear must keep the current track without replaying it");
    engine.confirm();
    require(engine.commands.last().second==QStringList{player.m_trackUri},"clear must send only the current track anchor");
    engine.confirm();
    require(player.m_isPlaying&&transportWrites==0,"editing while playing sent a playback command");
    player.setOrderedQueue({row("AAAAAAAAAAAAAAAAAAAAAA"),row("BBBBBBBBBBBBBBBBBBBBBB")});
    player.insertTracksInQueue({row("CCCCCCCCCCCCCCCCCCCCCC"),row("DDDDDDDDDDDDDDDDDDDDDD"),row("CCCCCCCCCCCCCCCCCCCCCC"),QVariantMap{{"uri","spotify:episode:invalid"}}},2);
    require(ids()=="CDCB"&&transportWrites==0,"playlist insertion lost order, repeated occurrences or touched transport");
    for(int i=0;i<6&&player.queueEditPending();++i)engine.confirm();
    engine.available=false;
    require(player.queueEditToken().isEmpty()&&!player.applyQueueEdit({row("AAAAAAAAAAAAAAAAAAAAAA")}),
            "a stock or remote engine must not fall back to Web API play");
    engine.available=true;
    player.m_isPlaying=false;QVariantList full;for(int i=0;i<500;++i)full<<row("AAAAAAAAAAAAAAAAAAAAAA");player.setOrderedQueue(full);player.insertInQueue(row("BBBBBBBBBBBBBBBBBBBBBB"),true);
    require(player.m_orderedRows.size()==500,"queue limit discarded original songs");
    player.setOrderedQueue({row("AAAAAAAAAAAAAAAAAAAAAA"),row("BBBBBBBBBBBBBBBBBBBBBB"),
      row("CCCCCCCCCCCCCCCCCCCCCC"),row("BBBBBBBBBBBBBBBBBBBBBB",true),row("DDDDDDDDDDDDDDDDDDDDDD")});
    player.refreshQueue();
    const auto playbackToken=player.queueEditToken();
    require(player.playQueueEntry(playbackToken,2)&&player.m_lastUris==
      QStringList{"spotify:track:BBBBBBBBBBBBBBBBBBBBBB","spotify:track:BBBBBBBBBBBBBBBBBBBBBB",
                  "spotify:track:CCCCCCCCCCCCCCCCCCCCCC","spotify:track:DDDDDDDDDDDDDDDDDDDDDD"}&&
      player.preparedQueue().first().toMap()["mixExternal"].toBool()&&
      !player.preparedQueue()[1].toMap()["mixExternal"].toBool(),
      "double click must promote the selected occurrence and preserve all other upcoming entries");
    require(!player.playQueueEntry(playbackToken,0),"a stale queue row started another selection");
    std::cout<<"PASS queue-only transport while playing and paused, coalescing, duplicates and discoveries\n";
  }
  static void pollPolicy() {
    QTemporaryDir storage;
    FakeNetwork network;
    AuthManager auth(&network);
    SpotifyApi api(&network, &auth);
    LibrespotProcess engine(nullptr, storage.path());
    Player player(&api, &engine, &auth);
    fakeAuth(auth);
    player.m_pollTimer.stop();
    player.m_isPlaying = false;
    player.scheduleNextPoll();
    require(!player.m_pollTimer.isActive(), "paused desktop kept polling me/player");
    player.m_isPlaying = true;
    player.m_localDeviceId = player.m_activeDeviceId = "local-device";
    player.scheduleNextPoll();
    require(player.m_pollTimer.isActive() && player.m_pollTimer.remainingTime() > 59000 &&
                player.m_pollTimer.remainingTime() <= 60000,
            "local playback did not use the native-event-friendly poll interval");
    player.m_activeDeviceId = "remote-device";
    player.scheduleNextPoll();
    require(player.m_pollTimer.remainingTime() > 29000 && player.m_pollTimer.remainingTime() <= 30000,
            "remote playback did not use the bounded poll interval");
    player.m_isPlaying = false;
    network.respond = [](const auto &, const auto &) {
      return Response{200, R"({"is_playing":false,"item":{}})"};
    };
    player.refresh();
    require(spin([&] { return !player.m_requestInFlight; }), "paused refresh did not finish");
    require(!player.m_pollTimer.isActive(), "paused refresh rearmed periodic API calls");
    player.refreshSoon(100);
    require(player.m_pollTimer.isActive() && player.m_pollTimer.remainingTime() <= 100,
            "explicit playback event no longer reconciles a paused player");
    player.m_pollTimer.stop();
    std::cout << "PASS desktop polling: zero while paused, 60 s local, 30 s remote, explicit reconciliation\n";
  }
  static void deadlines() {
    QTemporaryDir storage;
    FakeNetwork network;
    AuthManager auth(&network);
    SpotifyApi api(&network, &auth);
    LibrespotProcess engine(nullptr, storage.path());
    Player player(&api, &engine, &auth);
    fakeAuth(auth);
    api.m_requestDeadlineMs = 80;
    network.respond = [](const auto &, const auto &) {
      return Response{0, {}, true};
    };
    player.refresh();
    require(player.m_requestInFlight, "hung GET not started");
    require(spin([&] { return !player.m_requestInFlight; }, 1000),
            "API deadline did not release Player");
    auth.m_tokenDeadlineMs = 80;
    auth.m_expiresAt = QDateTime::currentDateTimeUtc().addSecs(-1);
    player.refresh();
    require(auth.isRefreshing() && player.m_requestInFlight,
            "hung refresh not started");
    require(
        spin([&] { return !auth.isRefreshing() && !player.m_requestInFlight; },
             1000),
        "token deadline left all player commands waiting");
    fakeAuth(auth);
    network.respond = [](const auto &, const auto &) { return Response{}; };
    player.refresh();
    require(spin([&] { return !player.m_requestInFlight; }, 1000),
            "player did not recover after token timeout");
    std::cout << "PASS total deadlines for API/token; pending Player requests "
                 "recover\n";
  }
  static void listeningMix() {
    FakeNetwork network;AuthManager auth(&network);SpotifyApi api(&network,&auth);fakeAuth(auth);QTemporaryDir storage;MusicCompanion music(nullptr,storage.path());ListeningMix mix(&api,&music);int mutations=0,requests=0;bool hang=false,blocked=false;
    network.respond=[&](const QNetworkRequest&req,const QByteArray&body){++requests;if(!body.isEmpty())++mutations;if(hang)return Response{200,{},true};if(blocked)return Response{403,{}};require(req.url().path()=="/v1/search","mix used unsupported recommendation endpoint");QJsonArray candidates;for(int i=0;i<8;++i)candidates<<QJsonObject{{"uri",QString("spotify:track:external%1").arg(i)},{"name",QString("External song %1").arg(i)},{"artists",QJsonArray{QJsonObject{{"name",QString("New Band %1").arg(i)}}}},{"album",QJsonObject{{"id","other-album"},{"release_date","1994"}}}};return Response{200,QJsonDocument(QJsonObject{{"tracks",QJsonObject{{"total",80},{"items",candidates}}}}).toJson()};};
    QVariantList source;for(int i=0;i<6;++i)source<<QVariantMap{{"provider","Spotify"},{"id",QString("spotify:track:source%1").arg(i)},{"uri",QString("spotify:track:source%1").arg(i)},{"artist","Hole"},{"albumId","source-album"},{"genre","grunge"},{"year",1994}};int completions=0;QVariantList result;QObject::connect(&mix,&ListeningMix::ready,&mix,[&](const auto&v){result=v;++completions;});
    mix.play(source,0,false,true,true);require(spin([&]{return !mix.busy();},8000),"mix failed to complete");require(completions==1&&result.size()==9&&result[0]==source[0]&&result[1]==source[1]&&result[2].toMap()["uri"].toString().contains("external"),"2+1 queue cadence failed");require(mutations==0&&requests<=12,"mix changed remote playlist or exceeded query budget");
    const auto accepted=result;const int catalogBefore=requests;
    mix.preview(accepted,0,true,true,true);require(!mix.busy()&&mix.previewQueue().size()==9&&requests==catalogBefore,"random mode replaced accepted discoveries or fetched again");
    QSet<QString> expectedOutside,actualOutside;for(auto v:accepted)if(v.toMap()["mixExternal"].toBool())expectedOutside.insert(v.toMap()["uri"].toString());for(auto v:mix.previewQueue())if(v.toMap()["mixExternal"].toBool())actualOutside.insert(v.toMap()["uri"].toString());require(actualOutside==expectedOutside,"accepted discovery identities changed");
    auto shaken=source;std::reverse(shaken.begin(),shaken.end());mix.preview(shaken,0,false,true,true);require(!mix.busy()&&mix.previewQueue().size()==9&&requests==catalogBefore,"collection shake lost discoveries");
    mix.preview(accepted,0,true,false,true);require(mix.previewQueue().size()==6,"discovery toggle did not remove future extras");
    QVariantList longList;for(int i=0;i<650;++i){auto t=source[0].toMap();t["uri"]=QString("spotify:track:long%1").arg(i);t["id"]=t["uri"];longList<<t;}mix.play(longList,600,false,false,false);require(completions==2&&result.size()==50&&result.first().toMap()["uri"]=="spotify:track:long600","long personal playlist lost selected track");
    hang=true;mix.play(source,0,false,true,true);mix.cancel();spin([]{return false;},150);require(!mix.busy()&&completions==2,"cancelled discovery stole playback");hang=false;blocked=true;mix.play(source,0,false,true,true);require(spin([&]{return !mix.busy();})&&result==source&&completions==3,"API failure did not preserve source selection");
    const int beforePreview=completions;mix.preview(source,0,true,false);require(!mix.busy()&&completions==beforePreview&&mix.previewQueue().size()==6,"queue preview started playback");
    int applied=0,resume=-1;QObject::connect(&mix,&ListeningMix::resumeReady,&mix,[&](const auto& rows,int p){require(rows==mix.previewQueue(),"applied queue differs from preview");++applied;resume=p;});mix.applyPreview(12345);require(applied==1&&resume==12345,"queue position not preserved");
    blocked=false;
    auto single=source.mid(0,1);const int prior=requests;mix.preview(single,0,false,true);
    require(!mix.busy()&&requests==prior&&mix.status().contains("pelo menos duas"),"single-song queue silently failed discovery");
    mix.preview(source,0,false,true);require(spin([&]{return !mix.busy();},8000)&&mix.previewQueue().size()==9,"preview discovery failed");
    require(completions==beforePreview,"preview changed current playback");
    std::cout<<"PASS listening mix: 2+1, readonly bounded discovery, stale callbacks and offline fallback\n";
  }
  static void desktopUpdate() {
    const QString filename = "Tonal-Hub-0.15.16.0-Windows-x64-Setup.exe";
    QJsonObject metadata{{"version","v0.15.16"},{"name",filename},{"sha256",QString(64,'a')},{"size",1000},
                         {"url","https://github.com/mikerock12/tonal-hub/releases/download/v0.15.16/"+filename}};
    auto parse = [&]{ return DesktopUpdate::parseRelease(QJsonDocument(metadata).toJson()); };
    metadata["notes"]="Fila de até 500 músicas.";
    require(parse().version=="0.15.16"&&parse().size==1000&&parse().sha256.size()==32&&
            parse().notes=="Fila de até 500 músicas.","portal installer metadata rejected");
    require(DesktopUpdate::newer("0.15.16","0.15.9")&&!DesktopUpdate::newer("0.15.16","0.15.16")&&
            !DesktopUpdate::newer("0.15.15","0.15.16"),"desktop update version comparison is unsafe");
    require(DesktopUpdate::allowedAssetRedirect(QUrl("https://release-assets.githubusercontent.com/a?key=value"))&&
            !DesktopUpdate::allowedAssetRedirect(QUrl("http://release-assets.githubusercontent.com/a"))&&
            !DesktopUpdate::allowedAssetRedirect(QUrl("https://release-assets.githubusercontent.com.example.com/a")),
            "installer redirect host validation failed");
    metadata["sha256"]="bad";
    require(parse().version.isEmpty(),"installer accepted an invalid SHA-256");
    metadata["sha256"]=QString(64,'a');
    metadata["url"]="https://github.com/other/tonal-hub/releases/download/v0.15.16/"+filename;
    require(parse().version.isEmpty(),"installer accepted another repository");
    std::cout<<"PASS updater version, portal metadata and asset origin validation\n";
  }
  static void contextQueue() {
    FakeNetwork network; AuthManager auth(&network); fakeAuth(auth);
    SpotifyApi api(&network, &auth); QTemporaryDir storage;
    LibrespotProcess engine(nullptr, storage.path()); Player player(&api, &engine, &auth);
    player.m_contextUri="spotify:album:album-fixture";player.m_trackUri="spotify:track:source0";
    bool deny=false;
    network.respond=[&](const QNetworkRequest &request,const QByteArray &body){
      require(body.isEmpty(),"queue resolution mutated playback");
      if(request.url().path()=="/v1/me/player/queue")return Response{deny?403:200,"{\"queue\":[]}"};
      if(request.url().path()=="/v1/albums/album-fixture"){
        QJsonArray items;
        for(int i=0;i<6;++i)items.append(QJsonObject{{"uri",QString("spotify:track:source%1").arg(i)},
          {"name",QString("Source %1").arg(i)}, {"artists",QJsonArray{QJsonObject{{"id","artist-fixture"},{"name","Hole"}}}}});
        return Response{200,QJsonDocument(QJsonObject{{"id","album-fixture"},{"name","Live Through This"},{"release_date","1994-04-12"},
          {"tracks",QJsonObject{{"items",items}}}}).toJson()};
      }
      return Response{};
    };
    int done=-1;QObject::connect(&player,&Player::queueRefreshFinished,&player,[&](int status){done=status;});
    player.refreshQueue();require(spin([&]{return done>=0;})&&done==200&&player.queue().size()==5,"empty Connect queue did not resolve album context");
    auto row=player.queue()[0].toMap();require(row["uri"]=="spotify:track:source1"&&row["year"]==1994&&row["artistId"]=="artist-fixture"&&row["albumId"]=="album-fixture","queue lost discovery metadata");
    deny=true;done=-1;player.refreshQueue();require(spin([&]{return done>=0;})&&done==403,"queue failure left preview waiting");

    int pages=0;
    auto track=[](int i){return QJsonObject{{"uri",QString("spotify:track:source%1").arg(i==70?0:i)}};};
    player.m_contextUri="spotify:playlist:playlist-fixture";
    network.respond=[&](const QNetworkRequest &request,const QByteArray &body){
      require(body.isEmpty(),"long queue resolution mutated playback");
      QJsonArray items;
      if(request.url().path()=="/v1/me/player/queue"){
        items.append(track(999));
        for(int i=1;i<=19;++i)items.append(track(i));
        return Response{200,QJsonDocument(QJsonObject{{"queue",items},{"currently_playing",track(0)}}).toJson()};
      }
      require(request.url().path()=="/v1/playlists/playlist-fixture/items","long queue used the wrong playlist");
      const auto start=50*pages++;
      for(int i=start;i<qMin(start+50,499);++i)items.append(QJsonObject{{"item",track(i)}});
      const auto next=start<450?QString("https://api.spotify.com/v1/playlists/playlist-fixture/items?offset=%1").arg(start+50):QString();
      return Response{200,QJsonDocument(QJsonObject{{"items",items},{"next",next}}).toJson()};
    };
    done=-1;player.refreshQueue();
    require(spin([&]{return done>=0;})&&done==200&&pages==10&&!player.queuePartial()&&player.queue().size()==499,
            "500-entry queue truncated to the Connect window");
    require(player.queue().first().toMap()["uri"]=="spotify:track:source999"&&
            player.queue().last().toMap()["uri"]=="spotify:track:source498","long queue lost the manual addition or catalog tail");
    player.m_shuffle=true;
    done=-1;player.refreshQueue();
    require(spin([&]{return done>=0;})&&player.queuePartial()&&player.queue().size()==20&&
            player.queueEditToken().isEmpty(),"shuffled queue incorrectly assumed catalog order");
    std::cout<<"PASS long playlist pagination, manual additions, duplicate occurrences and partial shuffle\n";
  }
  static void playlistTransport() {
    FakeNetwork network;AuthManager auth(&network);SpotifyApi api(&network,&auth);fakeAuth(auth);
    int requests=0,received=-1;
    network.respond=[&](const QNetworkRequest &request,const QByteArray &body){
      ++requests;
      if(request.url().path().endsWith("/images")){
        require(request.header(QNetworkRequest::ContentTypeHeader).toString()=="image/jpeg"&&body=="/9j/test-base64","cover transport changed raw JPEG payload");return Response{202,{}};
      }
      return Response{503,{}};
    };
    api.raw("POST","/me/playlists",{},"{}","application/json",[&](int s,const auto &){received=s;});
    require(spin([&]{return received!=-1;}),"uncertain playlist POST did not finish");
    require(received==503&&requests==1,"uncertain playlist POST retried automatically");
    received=-1;api.raw("PUT","/playlists/fixture/images",{},"/9j/test-base64","image/jpeg",[&](int s,const auto &){received=s;});
    require(spin([&]{return received!=-1;})&&received==202,"cover upload failed");
    received=-1;api.raw("GET","https://other-origin.example/v1/playlists",{}, {},{},[&](int s,const auto &){received=s;});
    require(received==400&&requests==2,"catalog token could reach another origin");
    std::cout<<"PASS playlist raw transport: no uncertain POST retry, JPEG MIME and same-origin bearer guard\n";
  }
  static void playbackMemory() {
    struct ResumeFakeEngine : LibrespotProcess {
      bool resumeReady = true;
      int queueCalls = 0, contextCalls = 0;
      QStringList lastUris;
      QString lastContext, lastOffsetUri, lastRepeat;
      int lastIndex = -1, lastPos = -1;
      bool lastShuffle = false;
      explicit ResumeFakeEngine(const QString &root) : LibrespotProcess(nullptr, root) {}
      bool queueEditingAvailable() const override { return resumeReady; }
      bool queueResumeAvailable() const override { return resumeReady; }
      bool playQueueAt(const QStringList &uris, int index, int positionMs, const QString &repeatMode) override {
        ++queueCalls; lastUris = uris; lastIndex = index; lastPos = positionMs; lastRepeat = repeatMode;
        return resumeReady;
      }
      bool playContextAt(const QString &contextUri, const QString &offsetUri, int offsetIndex,
                         bool, int positionMs, bool shuffle, const QString &repeatMode) override {
        ++contextCalls; lastContext = contextUri; lastOffsetUri = offsetUri;
        lastIndex = offsetIndex; lastPos = positionMs; lastShuffle = shuffle; lastRepeat = repeatMode;
        return resumeReady;
      }
    };

    QTemporaryDir storage;
    const QString memPath = storage.filePath("playback-memory.json");
    const QString albumUri = QStringLiteral("spotify:album:0000000000000000000099");
    const QString t1 = QStringLiteral("spotify:track:0000000000000000000001");
    const QString t2 = QStringLiteral("spotify:track:0000000000000000000002");
    const QString t3 = QStringLiteral("spotify:track:0000000000000000000003");
    const QString ext = QStringLiteral("spotify:track:0000000000000000000090");

    // 1. Save album context + upcoming queue on Player A, restore paused on Player B.
    {
      FakeNetwork net; AuthManager auth(&net); fakeAuth(auth);
      SpotifyApi api(&net, &auth); ResumeFakeEngine eng(storage.path());
      Player a(&api, &eng, &auth);
      a.setMemoryFile(memPath);
      a.m_contextUri = albumUri;
      a.m_contextTitle = QStringLiteral("Live Through This");
      a.m_trackUri = t1;
      a.m_trackName = QStringLiteral("Violet");
      a.m_artists = {QVariantMap{{"name", "Hole"}, {"id", "0000000000000000000101"}}};
      a.m_albumName = QStringLiteral("Live Through This");
      a.m_albumUri = albumUri;
      a.m_coverUrl = QStringLiteral("https://i.scdn.co/image/cover1");
      a.m_coverUrlLarge = QStringLiteral("https://i.scdn.co/image/cover1_lg");
      a.m_durationMs = 204000;
      a.m_shuffle = true;
      a.m_repeatMode = a.m_repeatWanted = QStringLiteral("context");
      a.setPositionBase(62500);
      a.publishQueue({
          QVariantMap{{"uri", t2}, {"name", "Miss World"}, {"artists", "Hole"}, {"album", "Live Through This"}, {"durationMs", 180000}},
          QVariantMap{{"uri", t3}, {"name", "Plump"}, {"artists", "Hole"}, {"album", "Live Through This"}, {"durationMs", 154000}},
      });
      a.savePlaybackMemoryNow();
    }
    require(QFileInfo::exists(memPath), "playback memory file saved");

    {
      FakeNetwork net; AuthManager auth(&net); fakeAuth(auth);
      int networkCalls = 0;
      net.respond = [&](const QNetworkRequest &req, const QByteArray &) {
        ++networkCalls;
        if (req.url().path() == "/v1/me/player") return Response{204, ""};
        return Response{200, "[false]"};
      };
      SpotifyApi api(&net, &auth); ResumeFakeEngine eng(storage.path());
      Player b(&api, &eng, &auth);
      b.setMemoryFile(memPath);
      require(b.loadPlaybackMemory(), "album memory loaded");
      require(!b.isPlaying() && b.hasRestoredSession(), "restores paused without auto-play");
      require(eng.contextCalls == 0 && eng.queueCalls == 0, "no unsolicited engine play on restore");
      require(b.trackUri() == t1 && b.trackName() == "Violet", "track metadata restored");
      require(b.contextUri() == albumUri && b.contextTitle() == "Live Through This", "album context restored");
      require(b.positionMs() == 62500 && b.queue().size() == 2, "position and upcoming queue restored");
      require(b.shuffle() && b.repeatMode() == "context", "shuffle and repeat restored");
      require(!b.queuePartial() && !b.queueEditToken().isEmpty(), "restored album queue is editable before play");
      b.publishQueue({QVariantMap{{"uri", t2}, {"name", "Miss World"}}}, true);
      require(!b.queuePartial() && b.queue().size() == 2 && b.queue().at(1).toMap().value("uri").toString() == t3,
              "partial Spotify window does not replace or lock the restored queue");

      // HTTP 204 and stale paused state must NOT erase restored memory.
      b.clearState();
      require(b.hasRestoredSession() && b.trackUri() == t1 && b.queue().size() == 2, "204 preserves restored session");
      b.applyState(QJsonObject{{"is_playing", false}, {"item", QJsonObject{{"uri", t3}, {"name", "Other"}}}}, true);
      require(b.hasRestoredSession() && b.trackUri() == t1, "stale paused remote state preserves restored session");

      // Seek before Play updates position without sending Web API seek.
      const int callsBeforeSeek = networkCalls;
      b.seek(45000);
      require(b.positionMs() == 45000 && networkCalls == callsBeforeSeek, "seek before play is local and updates position");

      // Clicking Play resumes the album context at the exact position.
      b.togglePlay();
      require(!b.hasRestoredSession() && b.isPlaying(), "play resumes restored session");
      require(eng.contextCalls == 1 && eng.lastContext == albumUri && eng.lastOffsetUri == t1 &&
                  eng.lastPos == 45000 && eng.lastShuffle && eng.lastRepeat == "context",
              "engine resumed album context at exact position with shuffle and repeat");
      b.publishQueue({QVariantMap{{"uri", t2}, {"name", "Miss World"}}}, true);
      require(!b.queuePartial() && b.queue().size() == 2, "partial window after resume keeps the restored queue editable");
    }

    // 1b. 0.29.0: a retomada só é esquecida quando o Spotify confirma a música tocando.
    {
      const auto state = [&](const QString &uri, bool playing, int position = 46000) {
        return QJsonObject{{"is_playing", playing}, {"progress_ms", position},
                           {"device", QJsonObject{{"id", "pc"}, {"name", "Tonal"}}},
                           {"context", QJsonObject{{"uri", albumUri}}},
                           {"item", QJsonObject{{"uri", uri}, {"name", "Violet"}, {"duration_ms", 204000}}}};
      };
      const auto fresh = [&](const char *name) {
        const QString copy = storage.filePath(name);
        QFile::remove(copy);
        require(QFile::copy(memPath, copy), "memory copied for the resume checks");
        return copy;
      };
      FakeNetwork net; AuthManager auth(&net); fakeAuth(auth);
      net.respond = [&](const QNetworkRequest &req, const QByteArray &) {
        if (req.url().path() == "/v1/me/player") return Response{204, ""};
        return Response{200, "[false]"};
      };
      SpotifyApi api(&net, &auth); ResumeFakeEngine eng(storage.path());
      Player p(&api, &eng, &auth);
      const QString path = fresh("resume-confirm.json");
      p.setMemoryFile(path);
      require(p.loadPlaybackMemory(), "resume memory loaded");
      const int saved = p.positionMs();
      p.togglePlay();
      require(p.isPlaying() && p.m_unconfirmed, "resume waits for confirmation");
      p.clearState();
      p.applyState(state(t3, false), true);
      p.applyState(state(t1, false, 0), true);
      require(p.isPlaying() && p.trackUri() == t1 && p.positionMs() >= saved && p.queue().size() == 2,
              "answers older than the resume keep the song, position and queue");
      p.savePlaybackMemoryNow();
      auto disk = p.m_memory.loadSnapshot();
      require(disk && disk->queue.size() == 3 && disk->positionMs == saved, "waiting resume keeps the full memory on disk");

      // O motor cai antes de tocar: o motor novo recebe a mesma fila e a mesma posição.
      p.m_localDeviceId = "pc";
      emit eng.sessionLost();
      require(p.hasRestoredSession() && !p.isPlaying() && p.positionMs() == saved, "engine loss rearms the resume");
      eng.setState(LibrespotProcess::Starting, {});
      eng.setState(LibrespotProcess::Ready, {});
      require(eng.contextCalls == 2 && eng.lastPos == saved && eng.lastOffsetUri == t1 && p.isPlaying(),
              "the new engine continues from the saved position");
      p.applyState(state(t1, true), true);
      require(!p.m_unconfirmed && p.isPlaying() && p.queue().size() == 2, "playing answer confirms the resume");

      // Motor cai com a música pausada: Reproduzir leva a fila, sem depender do servidor.
      p.m_localDeviceId = "pc";
      p.m_activeDeviceId = "pc";
      p.pause();
      const int paused = p.positionMs();
      emit eng.sessionLost();
      eng.setState(LibrespotProcess::Starting, {});
      eng.setState(LibrespotProcess::Ready, {});
      require(eng.contextCalls == 2 && !p.isPlaying(), "a paused song never starts by itself after an engine restart");
      p.togglePlay();
      require(eng.contextCalls == 3 && qAbs(eng.lastPos - paused) < 1500 && p.queue().size() == 2, "play after the restart keeps position and queue");

      // O motor aceita e não carrega nada: segunda tentativa pela fila explícita, depois pausa com tudo guardado.
      p.m_resumeConfirmMs = 0;
      p.clearState();
      require(eng.queueCalls == 1 && eng.lastUris == QStringList({t1, t2, t3}) && qAbs(eng.lastPos - paused) < 1500,
              "an unanswered resume is retried with the explicit queue");
      p.clearState();
      require(eng.queueCalls == 1 && p.hasRestoredSession() && !p.isPlaying() && p.queue().size() == 2,
              "an unconfirmed retry stops paused with the queue kept");

      // Só a música atual conhecida: a fila do disco continua.
      Player q(&api, &eng, &auth);
      const QString single = fresh("resume-single.json");
      q.setMemoryFile(single);
      q.m_trackUri = t2; q.m_trackName = "Miss World"; q.m_durationMs = 180000; q.m_contextUri = albumUri;
      q.setPositionBase(7000);
      q.savePlaybackMemoryNow();
      disk = q.m_memory.loadSnapshot();
      require(disk && disk->queue.size() == 3 && disk->queueIndex == 1 && disk->positionMs == 7000,
              "saving only the current song keeps the saved queue");
      q.m_localDeviceId = "pc";
      q.m_activeDeviceId.clear();
      const int before = eng.contextCalls;
      q.togglePlay();
      require(eng.contextCalls == before + 1 && eng.lastPos == 7000 && eng.lastOffsetUri == t2,
              "play without an active device resumes the known song instead of the server session");
    }

    // 2. Ordered queue with Descoberta 2+1 + editQueue + playQueueEntry + ListeningMix restoration + logout wipe.
    {
      FakeNetwork net; AuthManager auth(&net); fakeAuth(auth);
      SpotifyApi api(&net, &auth); ResumeFakeEngine eng(storage.path());
      MusicCompanion music(nullptr, storage.path() + "/music-a");
      ListeningMix mix(&api, &music);
      Player a(&api, &eng, &auth);
      a.setListeningMix(&mix);
      a.setMemoryFile(memPath);
      QVariantList rows{
          QVariantMap{{"provider", "Spotify"}, {"id", t1}, {"uri", t1}, {"title", "One"}, {"artist", "Band"}, {"durationMs", 180000}},
          QVariantMap{{"provider", "Spotify"}, {"id", t2}, {"uri", t2}, {"title", "Two"}, {"artist", "Band"}, {"durationMs", 190000}},
          QVariantMap{{"provider", "Spotify"}, {"id", ext}, {"uri", ext}, {"title", "Discovery"}, {"artist", "New"}, {"durationMs", 200000}, {"mixExternal", true}},
      };
      mix.restoreAppliedQueue(rows, true, true);
      a.m_trackUri = t1; a.m_trackName = "One"; a.m_durationMs = 180000;
      a.setOrderedQueue(rows);
      a.setPositionBase(33000);
      a.m_repeatMode = a.m_repeatWanted = QStringLiteral("track");
      a.savePlaybackMemoryNow();
    }
    {
      FakeNetwork net; AuthManager auth(&net); fakeAuth(auth);
      SpotifyApi api(&net, &auth); ResumeFakeEngine eng(storage.path());
      MusicCompanion music(nullptr, storage.path() + "/music-b");
      ListeningMix mix(&api, &music);
      Player b(&api, &eng, &auth);
      b.setListeningMix(&mix);
      b.setMemoryFile(memPath);
      require(b.loadPlaybackMemory(), "ordered discovery queue loaded");
      require(mix.discoveryEnabled() && mix.randomEnabled(), "ListeningMix flags restored");
      require(b.queue().size() == 2 && b.queue().at(1).toMap().value("mixExternal").toBool(),
              "upcoming queue preserves discovery flag");
      // Reorder before Play works locally and keeps restored pending.
      const QString token = b.queueEditToken();
      require(!token.isEmpty(), "restored queue offers edit token");
      require(b.editQueue(token, QVariantList{1, 0}), "reorder restored queue succeeds");
      require(b.queue().at(0).toMap().value("uri").toString() == ext, "reordered discovery moved first");
      b.togglePlay();
      require(eng.queueCalls == 1 && eng.lastUris.size() == 3 && eng.lastUris[0] == t1 &&
                  eng.lastUris[1] == ext && eng.lastUris[2] == t2 && eng.lastIndex == 0 &&
                  eng.lastPos == 33000 && eng.lastRepeat == "track",
              "ordered queue resumed with exact reordered tracks, position, and repeat");

      // Logout clears playback memory from disk.
      b.clearPlaybackMemory();
      require(!QFileInfo::exists(memPath), "logout/clear removes memory file");
    }

    // 3. IndieTonal store round-trip and secret stripping.
    {
      PlaybackMemoryStore store(storage.filePath("indie-memory.json"));
      QVariantMap sub{{"provider", "OpenSubsonic"}, {"id", "sub1"}, {"title", "Sub Song"},
                      {"artist", "Band"}, {"server", "https://sub.example.com"}, {"account", "u"},
                      {"stream", "https://sub.example.com/rest/stream.view?t=secret&s=salt"},
                      {"durationMs", 150000}, {"playable", true}};
      QVariantMap aud{{"provider", "Audius"}, {"id", "aud1"}, {"title", "Public"},
                      {"artist", "Band"}, {"stream", "https://api.audius.co/v1/tracks/aud1/stream?app_name=IndieTonal"},
                      {"durationMs", 170000}, {"playable", true}};
      require(store.saveIndieState(sub, QVariantList{sub, aud}, 0, 41000, "Meu Show", "album"),
              "indie memory saved");
      const QVariantMap loaded = store.loadIndieState();
      require(loaded.value("valid").toBool() && loaded.value("positionMs").toInt() == 41000 &&
                  loaded.value("queueIndex").toInt() == 0 && loaded.value("queue").toList().size() == 2 &&
                  loaded.value("contextTitle").toString() == "Meu Show",
              "indie memory loaded with queue and context");
      require(loaded.value("current").toMap().value("stream").toString().isEmpty(),
              "OpenSubsonic stream secret stripped on save");
    }
    std::cout << "PASS playback memory: album context, ordered discovery queue, 204 guard, seek/edit before play, and indie sanitization\n";
  }
  static int countRuns(const QString &path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
      return 0;
    return file.readAll().trimmed().toInt();
  }
  static void pipeline(const QByteArray &mode) {
    QTemporaryDir storage;
    tonal::audio::AudioEngine audio(nullptr, storage.path() + "/audio");
    LibrespotProcess engine(nullptr, storage.path());
    QDir().mkpath(storage.path() + "/librespot");
    QFile credentials(storage.path() + "/librespot/credentials.json");
    require(credentials.open(QIODevice::WriteOnly), "fake cache file");
    credentials.write("{}");
    credentials.close();
    const auto counter = storage.filePath("child-runs.txt");
    qputenv("TONAL_TEST_RECOVERY_MODE", mode);
    qputenv("TONAL_TEST_RECOVERY_COUNTER", counter.toUtf8());
    engine.m_exe = QCoreApplication::applicationFilePath();
    engine.m_restartBaseMs = 20;
    if (mode == "stall-once" || mode == "paused" || mode == "natural-end")
      engine.m_stallTimeoutMs = 400;
    engine.m_healthTimer.setInterval(20);
    engine.setAudioEngine(&audio);
    int lost = 0, beats = 0;
    QObject::connect(&engine, &LibrespotProcess::sessionLost, &engine,
                     [&] { ++lost; });
    QTimer heartbeat;
    heartbeat.setInterval(10);
    QObject::connect(&heartbeat, &QTimer::timeout, &engine, [&] { ++beats; });
    heartbeat.start();
    engine.start();
    if (mode == "paused" || mode == "natural-end") {
      require(spin([&] { return engine.state() == LibrespotProcess::Ready; }),
              "paused child not ready");
      wait(800);
      require(lost == 0 && countRuns(counter) == 1,
              mode == "paused" ? "watchdog restarted an intentionally paused player"
                               : "watchdog restarted the engine after the natural end of the queue");
    } else if (mode == "always-crash" || mode == "invalid-always") {
      require(spin(
                  [&] {
                    return engine.m_autoRestartBlocked &&
                           engine.m_process.state() == QProcess::NotRunning;
                  },
                  8000),
              "crash loop not bounded");
      require(countRuns(counter) == 4, "authentication reset crash budget");
      require(audio.advancedEnabled(), "recovery disabled the user's DSP settings");
      qputenv("TONAL_TEST_RECOVERY_MODE", "healthy");
      engine.restart();
      require(spin([&] {
                return engine.state() == LibrespotProcess::Ready &&
                       audio.spotifyFramesRead() > 4096;
              }),
              "explicit restart failed after crash budget");
    } else {
      require(spin(
                  [&] {
                    return countRuns(counter) >= 2 &&
                           engine.state() == LibrespotProcess::Ready &&
                           audio.spotifyFramesRead() > 4096;
                  },
                  8000),
              "audio did not recover from injected failure");
      require(lost == 1 && countRuns(counter) == 2 && beats > 2,
              "recovery duplicated restarts or blocked GUI heartbeat");
    }
    engine.stop();
    require(!engine.m_restartTimer.isActive() &&
                !engine.m_healthTimer.isActive(),
            "stop retained a recovery timer");
    const auto safe = LibrespotProcess::safeLog(
        "https://accounts.spotify.com/?code=private-code bearer secret-token "
        "access_token=private-access refresh_token=private-refresh "
        "password=private-password");
    require(!safe.contains("private-") && !safe.contains("secret-token"),
            "diagnostics contain credentials");
    QFile log(storage.path() + "/diagnostics/playback.log");
    require(log.open(QIODevice::ReadOnly) && log.size() > 0,
            "persistent diagnostics missing");
    qunsetenv("TONAL_TEST_RECOVERY_MODE");
    qunsetenv("TONAL_TEST_RECOVERY_COUNTER");
    std::cout << "PASS native PCM/process recovery mode=" << mode.constData()
              << " heartbeat=" << beats << '\n';
  }
};

static int producer() {
#ifdef _WIN32
  const auto mode = qgetenv("TONAL_TEST_RECOVERY_MODE");
  const QString counter =
      QString::fromUtf8(qgetenv("TONAL_TEST_RECOVERY_COUNTER"));
  const int run = SpotifyRecoveryTests::countRuns(counter) + 1;
  QFile file(counter);
  if (!file.open(QIODevice::WriteOnly))
    return 20;
  file.write(QByteArray::number(run));
  file.close();
  if (qgetenv("RUST_LOG").contains("librespot_core::session=info"))
    std::cerr << "[INFO librespot_core] Authenticated as fake-local-test\n";
  std::cerr
      << "[DEBUG librespot_playback::player] command=Load { play: true }\n"
      << std::flush;
  if (mode == "always-crash" || (mode == "crash-once" && run == 1))
    return 17;
  if (mode == "paused")
    std::cerr << "[DEBUG librespot_playback::player] command=Pause\n"
              << std::flush;
  // Fim natural da fila: o player para sem o evento de stop do usuário.
  if (mode == "natural-end")
    std::cerr << "[DEBUG librespot_playback::player] command=NaturalStop\n"
              << std::flush;
  if (mode == "panic-once" && run == 1)
    std::cerr << "thread 'audio' panicked at simulated local sink\n"
              << std::flush;
  HANDLE output = GetStdHandle(STD_OUTPUT_HANDLE);
  if (mode == "eof-once" && run == 1) {
    CloseHandle(output);
    output = INVALID_HANDLE_VALUE;
  }
  const bool silent =
      mode == "paused" || mode == "natural-end" ||
      ((mode == "stall-once" || mode == "panic-once" || mode == "eof-once") &&
       run == 1);
  float pcm[1024];
  std::fill(std::begin(pcm), std::end(pcm), .001f);
  for (int n = 0; n < 3000; ++n) {
    if (!silent) {
      if ((mode == "invalid-once" && run == 1) || mode == "invalid-always")
        pcm[128] = std::numeric_limits<float>::quiet_NaN();
      DWORD written = 0;
      if (!WriteFile(output, pcm, sizeof(pcm), &written, nullptr))
        return 18;
    }
    Sleep(10);
  }
#endif
  return 0;
}
int main(int argc, char **argv) {
  QCoreApplication app(argc, argv);
  const bool live = app.arguments().contains("--live-session") ||
                    app.arguments().contains("--ready-only") ||
                    app.arguments().contains("--discovery-readonly") ||
                    app.arguments().contains("--text-lookup-readonly") ||
                    app.arguments().contains("--catalog-readonly") ||
                    app.arguments().contains("--playlist-details-readonly");
  app.setOrganizationName(live ? "Tonal" : "TonalRecoveryTests");
  app.setApplicationName(live ? "Tonal" : "Playback");
  if (app.arguments().contains("--name"))
    return producer();
  if (!live && !app.arguments().contains("--local-only"))
    return 30;
  qputenv("ALSOFT_DRIVERS", "null");
  if (!live)
    qputenv("RUST_LOG", "warn");
  QJsonObject report;
  if (app.arguments().contains("--playlist-details-readonly"))
    report = SpotifyRecoveryTests::playlistDetailsReadOnly();
  else if (app.arguments().contains("--catalog-readonly"))
    report = SpotifyRecoveryTests::catalogReadOnly();
  else if (app.arguments().contains("--discovery-readonly"))
    report = SpotifyRecoveryTests::discoveryReadOnly();
  else if (app.arguments().contains("--text-lookup-readonly"))
    report = SpotifyRecoveryTests::textLookupReadOnly();
  else if (live)
    report = SpotifyRecoveryTests::liveSession(
        app.arguments().contains("--ready-only"));
  else {
    try {
      if (app.arguments().contains("--poll-only")) {
        SpotifyRecoveryTests::pollPolicy();
      } else {
      SpotifyRecoveryTests::volumeControl();
      if (!app.arguments().contains("--volume-only")) {
        SpotifyRecoveryTests::catalogRateLimit();
        SpotifyRecoveryTests::skipCascade();
        SpotifyRecoveryTests::networkAndResume();
        SpotifyRecoveryTests::remoteTransport();
        SpotifyRecoveryTests::seekAndRequeue();
        SpotifyRecoveryTests::repeatAndMixQueue();
        SpotifyRecoveryTests::queueInsertion();
        SpotifyRecoveryTests::pollPolicy();
        SpotifyRecoveryTests::deadlines();
        SpotifyRecoveryTests::playlistTransport();
        SpotifyRecoveryTests::listeningMix();
        SpotifyRecoveryTests::contextQueue();
        SpotifyRecoveryTests::desktopUpdate();
        SpotifyRecoveryTests::playbackMemory();
#ifdef _WIN32
        for (const auto *mode : {"crash-once", "eof-once", "stall-once",
                                 "panic-once", "paused", "natural-end", "always-crash",
                                 "invalid-once", "invalid-always"})
          SpotifyRecoveryTests::pipeline(mode);
#endif
      }
      }
      std::cout << "SPOTIFY_RECOVERY_PASS\n";
      report = {{"passed", true},
                {"real_spotify_session", false},
                {"credentials_read", false},
                {"scenarios",
                 QJsonArray{"unexpected_process_exit",
                            "audio_key_timeout_skip_cascade_resumes_first_track",
                            "engine_initial_volume_reasserted_and_mute_restores",
                            "volume_throttle_serialization_stale_polls_and_device_guard",
                            "desktop_zero_periodic_polling_while_paused",
                            "PCM_EOF_while_child_alive", "no_PCM_progress",
                            "Rust_panic", "intentional_pause_not_restarted",
                            "invalid_PCM_recovered_without_disabling_DSP",
                            "persistent_invalid_PCM_recovery_bounded",
                            "bounded_crash_loop_and_explicit_restart",
                            "API_and_token_total_deadlines",
                            "resume_position_and_queue",
                            "new_selection_during_reconnect",
                            "cancelled_resume_does_not_reissue_play",
                            "GUI_heartbeat_during_recovery"}}};
    } catch (const std::exception &error) {
      std::cerr << "FAIL " << error.what() << '\n';
      report = {{"passed", false}, {"error", QString::fromUtf8(error.what())}};
    }
  }
  if (app.arguments().contains("--volume-only")) {
    report["suite"] = "volume_only";
    report["scenarios"] = QJsonArray{"continuous_drag_throttled_not_debounced",
      "single_inflight_latest_value", "stale_poll_after_ack",
      "pre_write_GET_after_guard_expiry", "external_volume_reconciliation",
      "zero_and_100_percent", "pending_device_transfer_cancelled", "late_ACK_after_device_transfer",
      "superseded_429_not_retried", "refusal_visible_and_unblocked"};
  }
  report["recorded_at_utc"] =
      QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
  int reportArg = app.arguments().indexOf("--report");
  if (reportArg >= 0) {
    QFile file(app.arguments().value(reportArg + 1));
    if (!file.open(QIODevice::WriteOnly))
      return 31;
    file.write(QJsonDocument(report).toJson());
  }
  std::cout << QJsonDocument(report).toJson().constData();
  if(app.arguments().contains("--catalog-readonly")) {
    if(app.arguments().contains("--seed-discography-limit"))return report["collections_opened"].toBool()&&report["artist_blocked_locally_without_request"].toBool()?0:1;
    return report["completed"].toBool()?0:3;
  }
  return report["passed"].toBool() ? 0 : report.contains("skipped") ? 3 : 1;
}
