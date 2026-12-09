#include "LyricsProviders.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QSettings>
#include <QUrl>
#include <QUrlQuery>
#include <algorithm>
#include <cmath>
#include <memory>

namespace tonal::lyrics {
namespace {

constexpr double kMaxDurationDiffSec = 8.0;

QString userAgent() {
  const auto ver = QCoreApplication::applicationVersion();
  return QStringLiteral("TonalHub/%1 (https://github.com/mikerock12/tonal-hub)")
      .arg(ver.isEmpty() ? QStringLiteral("0.19.0") : ver);
}

QNetworkRequest makeRequest(const QUrl &url, const QByteArray &referer = {}) {
  QNetworkRequest req(url);
  req.setHeader(QNetworkRequest::UserAgentHeader, userAgent());
  // Sem cookies (o NetEase muda os resultados quando o cookie da sessão volta; nenhuma fonte precisa dele).
  req.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
  req.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
  if (!referer.isEmpty())
    req.setRawHeader("Referer", referer);
  req.setTransferTimeout(kRequestTimeoutMs);
  return req;
}

void fetchLimited(QNetworkAccessManager *nam, const QUrl &url, const QByteArray &referer,
                  AliveFn alive, std::function<void(int status, const QByteArray &body)> done) {
  if (!nam || !alive()) {
    done(0, {});
    return;
  }
  QNetworkReply *reply = nam->get(makeRequest(url, referer));
  QObject::connect(reply, &QNetworkReply::downloadProgress, reply, [reply](qint64 received, qint64) {
    if (received > kMaxBodyBytes)
      reply->abort();
  });
  QObject::connect(reply, &QNetworkReply::finished, reply, [reply, alive = std::move(alive), done = std::move(done)] {
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    QByteArray body;
    if (reply->error() == QNetworkReply::NoError && status == 200)
      body = reply->read(kMaxBodyBytes + 1);
    reply->deleteLater();
    if (!alive())
      return;
    if (body.size() > kMaxBodyBytes) {
      done(413, {});
      return;
    }
    done(status, body);
  });
}

bool hasTimestamps(const QString &text) {
  static const QRegularExpression stamp(QStringLiteral(R"(\[\d{1,3}:\d{1,2}(?:[.:]\d{1,3})?\])"));
  return stamp.match(text).hasMatch();
}

} // namespace

ProviderConfig ProviderConfig::load() {
  QSettings qs;
  qs.beginGroup(QStringLiteral("lyricProviders"));
  ProviderConfig c;
  c.localSidecar = qs.value(QStringLiteral("localSidecar"), true).toBool();
  c.lrclib = qs.value(QStringLiteral("lrclib"), true).toBool();
  c.unison = qs.value(QStringLiteral("unison"), true).toBool();
  c.karalyr = qs.value(QStringLiteral("karalyr"), true).toBool();
  c.netease = qs.value(QStringLiteral("netease"), true).toBool();
  c.kugou = qs.value(QStringLiteral("kugou"), true).toBool();
  c.qqmusic = qs.value(QStringLiteral("qqmusic"), true).toBool();
  c.migu = qs.value(QStringLiteral("migu"), true).toBool();
  c.lyricsovh = qs.value(QStringLiteral("lyricsovh"), true).toBool();
  qs.endGroup();
  return c;
}

void ProviderConfig::save() const {
  QSettings qs;
  qs.beginGroup(QStringLiteral("lyricProviders"));
  qs.setValue(QStringLiteral("localSidecar"), localSidecar);
  qs.setValue(QStringLiteral("lrclib"), lrclib);
  qs.setValue(QStringLiteral("unison"), unison);
  qs.setValue(QStringLiteral("karalyr"), karalyr);
  qs.setValue(QStringLiteral("netease"), netease);
  qs.setValue(QStringLiteral("kugou"), kugou);
  qs.setValue(QStringLiteral("qqmusic"), qqmusic);
  qs.setValue(QStringLiteral("migu"), migu);
  qs.setValue(QStringLiteral("lyricsovh"), lyricsovh);
  qs.endGroup();
}

QVariantMap ProviderConfig::toVariantMap() const {
  return {
      {"localSidecar", localSidecar},
      {"lrclib", lrclib},
      {"unison", unison},
      {"karalyr", karalyr},
      {"netease", netease},
      {"kugou", kugou},
      {"qqmusic", qqmusic},
      {"migu", migu},
      {"lyricsovh", lyricsovh},
  };
}

ProviderConfig ProviderConfig::fromVariantMap(const QVariantMap &m) {
  ProviderConfig c;
  if (m.contains(QStringLiteral("localSidecar"))) c.localSidecar = m.value(QStringLiteral("localSidecar")).toBool();
  if (m.contains(QStringLiteral("lrclib"))) c.lrclib = m.value(QStringLiteral("lrclib")).toBool();
  if (m.contains(QStringLiteral("unison"))) c.unison = m.value(QStringLiteral("unison")).toBool();
  if (m.contains(QStringLiteral("karalyr"))) c.karalyr = m.value(QStringLiteral("karalyr")).toBool();
  if (m.contains(QStringLiteral("netease"))) c.netease = m.value(QStringLiteral("netease")).toBool();
  if (m.contains(QStringLiteral("kugou"))) c.kugou = m.value(QStringLiteral("kugou")).toBool();
  if (m.contains(QStringLiteral("qqmusic"))) c.qqmusic = m.value(QStringLiteral("qqmusic")).toBool();
  if (m.contains(QStringLiteral("migu"))) c.migu = m.value(QStringLiteral("migu")).toBool();
  if (m.contains(QStringLiteral("lyricsovh"))) c.lyricsovh = m.value(QStringLiteral("lyricsovh")).toBool();
  return c;
}

QString cleanTrackName(QString name) {
  const int dash = int(name.indexOf(QStringLiteral(" - ")));
  if (dash > 0)
    name.truncate(dash);
  static const QRegularExpression feat(
      QStringLiteral(R"(\s*[\(\[](feat\.?|ft\.?|with|remaster(?:ed)?|live|deluxe|radio edit)[^\)\]]*[\)\]])"),
      QRegularExpression::CaseInsensitiveOption);
  return name.remove(feat).trimmed();
}

QString normalizeKey(QString text) {
  text = text.normalized(QString::NormalizationForm_D)
             .remove(QRegularExpression(QStringLiteral("[\\x{0300}-\\x{036f}]")))
             .toLower();
  return text.replace(QRegularExpression(QStringLiteral("[^\\p{L}\\p{N}]+")), QStringLiteral(" ")).simplified();
}

bool artistMatches(const QString &wanted, const QString &candidate) {
  const QString w = normalizeKey(wanted);
  const QString c = normalizeKey(candidate);
  if (w.isEmpty() || c.isEmpty())
    return false;
  if (w == c)
    return true;
  // Permite artista principal dentro de lista de créditos (ex.: "Coldplay / Rihanna" ou "The Muffs").
  if (w.size() >= 3 && (c.contains(w) || w.contains(c)))
    return true;
  return false;
}

bool titleMatches(const QString &wanted, const QString &candidate) {
  const QString w = normalizeKey(cleanTrackName(wanted));
  const QString c = normalizeKey(cleanTrackName(candidate));
  if (w.isEmpty() || c.isEmpty())
    return false;
  if (w == c)
    return true;
  if (w.size() >= 4 && (c.startsWith(w + QLatin1Char(' ')) || w.startsWith(c + QLatin1Char(' '))))
    return true;
  return false;
}

bool hasUsableLyrics(const QString &text) {
  static const QRegularExpression stamp(QStringLiteral(R"(\[\d{1,3}:\d{1,2}(?:[.:]\d{1,3})?\])"));
  static const QRegularExpression metaTag(QStringLiteral(R"(^\[(ti|ar|al|by|offset|re|ve):.*\]$)"),
                                          QRegularExpression::CaseInsensitiveOption);
  int usableLines = 0;
  int totalChars = 0;
  for (const QString &raw : text.split(QLatin1Char('\n'))) {
    QString line = raw.trimmed();
    if (line.isEmpty() || metaTag.match(line).hasMatch())
      continue;
    line.remove(stamp);
    line = line.trimmed();
    if (line.isEmpty())
      continue;
    // Ignora linhas puramente de crédito chinês/metadado
    if (line.startsWith(QStringLiteral("作词")) || line.startsWith(QStringLiteral("作曲")) ||
        line.startsWith(QStringLiteral("编曲")) || line.startsWith(QStringLiteral("歌曲名")) ||
        line.startsWith(QStringLiteral("歌手名")))
      continue;
    ++usableLines;
    totalChars += line.size();
  }
  return usableLines >= 2 && totalChars >= 16;
}

QString unescapeHtmlEntities(QString text) {
  text.replace(QStringLiteral("&apos;"), QStringLiteral("'"));
  text.replace(QStringLiteral("&#39;"), QStringLiteral("'"));
  text.replace(QStringLiteral("&#58;"), QStringLiteral(":"));
  text.replace(QStringLiteral("&#10;"), QStringLiteral("\n"));
  text.replace(QStringLiteral("&#13;"), QStringLiteral(""));
  text.replace(QStringLiteral("&quot;"), QStringLiteral("\""));
  text.replace(QStringLiteral("&amp;"), QStringLiteral("&"));
  text.replace(QStringLiteral("&lt;"), QStringLiteral("<"));
  text.replace(QStringLiteral("&gt;"), QStringLiteral(">"));
  return text;
}

LyricMatch tryLocalSidecar(const QString &localFilePath) {
  LyricMatch out;
  if (localFilePath.isEmpty())
    return out;
  QFileInfo fi(localFilePath);
  if (!fi.exists() || !fi.isFile())
    return out;
  const QString base = fi.dir().filePath(fi.completeBaseName());
  for (const auto &ext : {QStringLiteral(".lrc"), QStringLiteral(".txt")}) {
    QFile f(base + ext);
    if (!f.exists() || f.size() <= 0 || f.size() > kMaxBodyBytes)
      continue;
    if (!f.open(QIODevice::ReadOnly))
      continue;
    const QString text = QString::fromUtf8(f.read(kMaxBodyBytes)).trimmed();
    if (!hasUsableLyrics(text))
      continue;
    out.found = true;
    out.providerId = QStringLiteral("local");
    out.providerLabel = ext == QLatin1String(".lrc") ? QStringLiteral("Arquivo local (.lrc)")
                                                     : QStringLiteral("Arquivo local (.txt)");
    if (hasTimestamps(text)) {
      out.synced = true;
      out.syncedLyrics = text;
    } else {
      out.plainLyrics = text;
    }
    return out;
  }
  return out;
}

QString pickNetEaseSongId(const QByteArray &searchJson, const Query &q) {
  const auto doc = QJsonDocument::fromJson(searchJson);
  const auto songs = doc.object().value(QStringLiteral("result")).toObject().value(QStringLiteral("songs")).toArray();
  QString bestId;
  double bestDiff = 1e9;
  for (const auto &v : songs) {
    const auto o = v.toObject();
    if (!titleMatches(q.title, o.value(QStringLiteral("name")).toString()))
      continue;
    bool artOk = false;
    for (const auto &a : o.value(QStringLiteral("artists")).toArray()) {
      if (artistMatches(q.artist, a.toObject().value(QStringLiteral("name")).toString())) {
        artOk = true;
        break;
      }
    }
    if (!artOk)
      continue;
    const double durSec = o.value(QStringLiteral("duration")).toDouble() / 1000.0;
    const double diff = q.durationMs > 0 && durSec > 0 ? std::abs(durSec - q.durationMs / 1000.0) : 0.0;
    if (q.durationMs > 0 && durSec > 0 && diff > kMaxDurationDiffSec)
      continue;
    if (diff < bestDiff) {
      bestDiff = diff;
      bestId = QString::number(o.value(QStringLiteral("id")).toVariant().toLongLong());
    }
  }
  return bestId;
}

LyricMatch parseNetEaseLyric(const QByteArray &lyricJson) {
  LyricMatch out;
  const auto obj = QJsonDocument::fromJson(lyricJson).object();
  const QString lrc = obj.value(QStringLiteral("lrc")).toObject().value(QStringLiteral("lyric")).toString().trimmed();
  if (!hasUsableLyrics(lrc))
    return out;
  out.found = true;
  out.providerId = QStringLiteral("netease");
  out.providerLabel = QStringLiteral("NetEase");
  if (hasTimestamps(lrc)) {
    out.synced = true;
    out.syncedLyrics = lrc;
  } else {
    out.plainLyrics = lrc;
  }
  return out;
}

KuGouCandidate pickKuGouCandidate(const QByteArray &searchJson, const Query &q) {
  KuGouCandidate best;
  const auto cands = QJsonDocument::fromJson(searchJson).object().value(QStringLiteral("candidates")).toArray();
  double bestDiff = 1e9;
  for (const auto &v : cands) {
    const auto o = v.toObject();
    if (!titleMatches(q.title, o.value(QStringLiteral("song")).toString()))
      continue;
    if (!artistMatches(q.artist, o.value(QStringLiteral("singer")).toString()))
      continue;
    const double durSec = o.value(QStringLiteral("duration")).toDouble() / 1000.0;
    const double diff = q.durationMs > 0 && durSec > 0 ? std::abs(durSec - q.durationMs / 1000.0) : 0.0;
    if (q.durationMs > 0 && durSec > 0 && diff > kMaxDurationDiffSec)
      continue;
    const QString id = o.value(QStringLiteral("id")).toString();
    const QString key = o.value(QStringLiteral("accesskey")).toString();
    if (!id.isEmpty() && !key.isEmpty() && diff < bestDiff) {
      bestDiff = diff;
      best = {id, key};
    }
  }
  return best;
}

LyricMatch parseKuGouDownload(const QByteArray &downloadJson) {
  LyricMatch out;
  const auto obj = QJsonDocument::fromJson(downloadJson).object();
  const QByteArray encoded = obj.value(QStringLiteral("content")).toString().toLatin1();
  if (encoded.isEmpty())
    return out;
  const QString lrc = QString::fromUtf8(QByteArray::fromBase64(encoded)).trimmed();
  if (!hasUsableLyrics(lrc))
    return out;
  out.found = true;
  out.providerId = QStringLiteral("kugou");
  out.providerLabel = QStringLiteral("KuGou");
  if (hasTimestamps(lrc)) {
    out.synced = true;
    out.syncedLyrics = lrc;
  } else {
    out.plainLyrics = lrc;
  }
  return out;
}

QString pickQqMusicSongMid(const QByteArray &searchJson, const Query &q) {
  const auto list = QJsonDocument::fromJson(searchJson)
                        .object()
                        .value(QStringLiteral("data"))
                        .toObject()
                        .value(QStringLiteral("song"))
                        .toObject()
                        .value(QStringLiteral("list"))
                        .toArray();
  QString bestMid;
  double bestDiff = 1e9;
  for (const auto &v : list) {
    const auto o = v.toObject();
    if (!titleMatches(q.title, o.value(QStringLiteral("songname")).toString()))
      continue;
    bool artOk = false;
    for (const auto &s : o.value(QStringLiteral("singer")).toArray()) {
      if (artistMatches(q.artist, s.toObject().value(QStringLiteral("name")).toString())) {
        artOk = true;
        break;
      }
    }
    if (!artOk)
      continue;
    const double durSec = o.value(QStringLiteral("interval")).toDouble();
    const double diff = q.durationMs > 0 && durSec > 0 ? std::abs(durSec - q.durationMs / 1000.0) : 0.0;
    if (q.durationMs > 0 && durSec > 0 && diff > kMaxDurationDiffSec)
      continue;
    const QString mid = o.value(QStringLiteral("songmid")).toString();
    if (!mid.isEmpty() && diff < bestDiff) {
      bestDiff = diff;
      bestMid = mid;
    }
  }
  return bestMid;
}

LyricMatch parseQqMusicLyric(const QByteArray &lyricJson) {
  LyricMatch out;
  const auto obj = QJsonDocument::fromJson(lyricJson).object();
  QString lrc = unescapeHtmlEntities(obj.value(QStringLiteral("lyric")).toString()).trimmed();
  if (!hasUsableLyrics(lrc))
    return out;
  out.found = true;
  out.providerId = QStringLiteral("qqmusic");
  out.providerLabel = QStringLiteral("QQ Music");
  if (hasTimestamps(lrc)) {
    out.synced = true;
    out.syncedLyrics = lrc;
  } else {
    out.plainLyrics = lrc;
  }
  return out;
}

QString pickMiguLyricUrl(const QByteArray &searchJson, const Query &q) {
  const auto list = QJsonDocument::fromJson(searchJson)
                        .object()
                        .value(QStringLiteral("songResultData"))
                        .toObject()
                        .value(QStringLiteral("result"))
                        .toArray();
  for (const auto &v : list) {
    const auto o = v.toObject();
    if (!titleMatches(q.title, o.value(QStringLiteral("name")).toString()))
      continue;
    bool artOk = false;
    for (const auto &s : o.value(QStringLiteral("singers")).toArray()) {
      if (artistMatches(q.artist, s.toObject().value(QStringLiteral("name")).toString())) {
        artOk = true;
        break;
      }
    }
    if (!artOk)
      continue;
    const QString url = o.value(QStringLiteral("lyricUrl")).toString().trimmed();
    if (url.startsWith(QStringLiteral("https://")))
      return url;
  }
  return {};
}

LyricMatch parseMiguLyric(const QByteArray &lrcBytes) {
  LyricMatch out;
  const QString lrc = QString::fromUtf8(lrcBytes).trimmed();
  if (!hasUsableLyrics(lrc))
    return out;
  out.found = true;
  out.providerId = QStringLiteral("migu");
  out.providerLabel = QStringLiteral("Migu");
  if (hasTimestamps(lrc)) {
    out.synced = true;
    out.syncedLyrics = lrc;
  } else {
    out.plainLyrics = lrc;
  }
  return out;
}

LyricMatch parseLyricsOvh(const QByteArray &jsonBytes) {
  LyricMatch out;
  const QString plain = QJsonDocument::fromJson(jsonBytes).object().value(QStringLiteral("lyrics")).toString().trimmed();
  if (!hasUsableLyrics(plain))
    return out;
  out.found = true;
  out.providerId = QStringLiteral("lyricsovh");
  out.providerLabel = QStringLiteral("lyrics.ovh");
  out.plainLyrics = plain;
  return out;
}

void fetchAlternativeLyrics(QNetworkAccessManager *nam, const Query &query, const ProviderConfig &config,
                            AliveFn alive, StatusFn onStatus, DoneFn onDone) {
  struct Chain {
    QNetworkAccessManager *nam;
    Query query;
    ProviderConfig cfg;
    AliveFn alive;
    StatusFn onStatus;
    DoneFn onDone;
    QStringList queue;
    int idx = 0;
    bool netError = false;

    void next(const std::shared_ptr<Chain> &self) {
      if (!alive())
        return;
      if (idx >= queue.size()) {
        onDone(LyricMatch{}, netError);
        return;
      }
      const QString id = queue[idx++];
      const QString cleanTitle = cleanTrackName(query.title);
      const QString cleanArtist = query.artist.trimmed();

      if (id == QLatin1String("netease")) {
        if (onStatus) onStatus(QStringLiteral("Buscando letra em fonte alternativa (NetEase)…"));
        QUrl u(QStringLiteral("https://music.163.com/api/search/get"));
        QUrlQuery qq;
        qq.addQueryItem(QStringLiteral("s"), cleanArtist + QLatin1Char(' ') + cleanTitle);
        qq.addQueryItem(QStringLiteral("type"), QStringLiteral("1"));
        qq.addQueryItem(QStringLiteral("limit"), QStringLiteral("5"));
        u.setQuery(qq);
        fetchLimited(nam, u, {}, alive, [self](int status, const QByteArray &body) {
          if (status != 200) { if (status == 0 || status >= 500) self->netError = true; self->next(self); return; }
          const QString songId = pickNetEaseSongId(body, self->query);
          if (songId.isEmpty()) { self->next(self); return; }
          QUrl lu(QStringLiteral("https://music.163.com/api/song/lyric"));
          QUrlQuery lq;
          lq.addQueryItem(QStringLiteral("id"), songId);
          lq.addQueryItem(QStringLiteral("lv"), QStringLiteral("1"));
          lq.addQueryItem(QStringLiteral("tv"), QStringLiteral("-1"));
          lu.setQuery(lq);
          fetchLimited(self->nam, lu, {}, self->alive, [self](int ls, const QByteArray &lb) {
            if (ls == 200) {
              const auto m = parseNetEaseLyric(lb);
              if (m.found) { self->onDone(m, false); return; }
            }
            self->next(self);
          });
        });
        return;
      }

      if (id == QLatin1String("kugou")) {
        if (onStatus) onStatus(QStringLiteral("Buscando letra em fonte alternativa (KuGou)…"));
        QUrl u(QStringLiteral("https://lyrics.kugou.com/search"));
        QUrlQuery qq;
        qq.addQueryItem(QStringLiteral("ver"), QStringLiteral("1"));
        qq.addQueryItem(QStringLiteral("man"), QStringLiteral("yes"));
        qq.addQueryItem(QStringLiteral("client"), QStringLiteral("pc"));
        qq.addQueryItem(QStringLiteral("keyword"), cleanArtist + QStringLiteral(" - ") + cleanTitle);
        if (query.durationMs > 0)
          qq.addQueryItem(QStringLiteral("duration"), QString::number(query.durationMs));
        u.setQuery(qq);
        fetchLimited(nam, u, {}, alive, [self](int status, const QByteArray &body) {
          if (status != 200) { if (status == 0 || status >= 500) self->netError = true; self->next(self); return; }
          const auto cand = pickKuGouCandidate(body, self->query);
          if (cand.id.isEmpty()) { self->next(self); return; }
          QUrl du(QStringLiteral("https://lyrics.kugou.com/download"));
          QUrlQuery dq;
          dq.addQueryItem(QStringLiteral("ver"), QStringLiteral("1"));
          dq.addQueryItem(QStringLiteral("client"), QStringLiteral("pc"));
          dq.addQueryItem(QStringLiteral("id"), cand.id);
          dq.addQueryItem(QStringLiteral("accesskey"), cand.accessKey);
          dq.addQueryItem(QStringLiteral("fmt"), QStringLiteral("lrc"));
          dq.addQueryItem(QStringLiteral("charset"), QStringLiteral("utf8"));
          du.setQuery(dq);
          fetchLimited(self->nam, du, {}, self->alive, [self](int ds, const QByteArray &db) {
            if (ds == 200) {
              const auto m = parseKuGouDownload(db);
              if (m.found) { self->onDone(m, false); return; }
            }
            self->next(self);
          });
        });
        return;
      }

      if (id == QLatin1String("qqmusic")) {
        if (onStatus) onStatus(QStringLiteral("Buscando letra em fonte alternativa (QQ Music)…"));
        QUrl u(QStringLiteral("https://c.y.qq.com/soso/fcgi-bin/client_search_cp"));
        QUrlQuery qq;
        qq.addQueryItem(QStringLiteral("w"), cleanArtist + QLatin1Char(' ') + cleanTitle);
        qq.addQueryItem(QStringLiteral("format"), QStringLiteral("json"));
        qq.addQueryItem(QStringLiteral("n"), QStringLiteral("5"));
        u.setQuery(qq);
        fetchLimited(nam, u, {}, alive, [self](int status, const QByteArray &body) {
          if (status != 200) { if (status == 0 || status >= 500) self->netError = true; self->next(self); return; }
          const QString mid = pickQqMusicSongMid(body, self->query);
          if (mid.isEmpty()) { self->next(self); return; }
          QUrl lu(QStringLiteral("https://c.y.qq.com/lyric/fcgi-bin/fcg_query_lyric_new.fcg"));
          QUrlQuery lq;
          lq.addQueryItem(QStringLiteral("songmid"), mid);
          lq.addQueryItem(QStringLiteral("format"), QStringLiteral("json"));
          lq.addQueryItem(QStringLiteral("nobase64"), QStringLiteral("1"));
          lu.setQuery(lq);
          fetchLimited(self->nam, lu, QByteArrayLiteral("https://y.qq.com/"), self->alive,
                       [self](int ls, const QByteArray &lb) {
                         if (ls == 200) {
                           const auto m = parseQqMusicLyric(lb);
                           if (m.found) { self->onDone(m, false); return; }
                         }
                         self->next(self);
                       });
        });
        return;
      }

      if (id == QLatin1String("migu")) {
        if (onStatus) onStatus(QStringLiteral("Buscando letra em fonte alternativa (Migu)…"));
        QUrl u(QStringLiteral("https://pd.musicapp.migu.cn/MIGUM3.0/v1.0/content/search_all.do"));
        QUrlQuery qq;
        qq.addQueryItem(QStringLiteral("text"), cleanArtist + QLatin1Char(' ') + cleanTitle);
        qq.addQueryItem(QStringLiteral("pageNo"), QStringLiteral("1"));
        qq.addQueryItem(QStringLiteral("pageSize"), QStringLiteral("5"));
        qq.addQueryItem(QStringLiteral("searchSwitch"), QStringLiteral("{\"song\":1}"));
        u.setQuery(qq);
        fetchLimited(nam, u, {}, alive, [self](int status, const QByteArray &body) {
          if (status != 200) { if (status == 0 || status >= 500) self->netError = true; self->next(self); return; }
          const QString lrcUrl = pickMiguLyricUrl(body, self->query);
          if (lrcUrl.isEmpty()) { self->next(self); return; }
          fetchLimited(self->nam, QUrl(lrcUrl), {}, self->alive, [self](int ls, const QByteArray &lb) {
            if (ls == 200) {
              const auto m = parseMiguLyric(lb);
              if (m.found) { self->onDone(m, false); return; }
            }
            self->next(self);
          });
        });
        return;
      }

      if (id == QLatin1String("lyricsovh")) {
        if (onStatus) onStatus(QStringLiteral("Buscando letra em fonte alternativa (lyrics.ovh)…"));
        const QString encArtist = QString::fromLatin1(QUrl::toPercentEncoding(cleanArtist));
        const QString encTitle = QString::fromLatin1(QUrl::toPercentEncoding(cleanTitle));
        QUrl u(QStringLiteral("https://api.lyrics.ovh/v1/") + encArtist + QLatin1Char('/') + encTitle);
        fetchLimited(nam, u, {}, alive, [self](int status, const QByteArray &body) {
          if (status == 200) {
            const auto m = parseLyricsOvh(body);
            if (m.found) { self->onDone(m, false); return; }
          } else if (status == 0 || status >= 500) {
            self->netError = true;
          }
          self->next(self);
        });
        return;
      }

      self->next(self);
    }
  };

  auto chain = std::make_shared<Chain>();
  chain->nam = nam;
  chain->query = query;
  chain->cfg = config;
  chain->alive = std::move(alive);
  chain->onStatus = std::move(onStatus);
  chain->onDone = std::move(onDone);
  if (config.netease) chain->queue << QStringLiteral("netease");
  if (config.kugou) chain->queue << QStringLiteral("kugou");
  if (config.qqmusic) chain->queue << QStringLiteral("qqmusic");
  if (config.migu) chain->queue << QStringLiteral("migu");
  if (config.lyricsovh) chain->queue << QStringLiteral("lyricsovh");
  chain->next(chain);
}

} // namespace tonal::lyrics
