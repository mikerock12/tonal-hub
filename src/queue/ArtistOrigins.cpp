#include "queue/ArtistOrigins.h"

#include "companion/GenreNormalizer.hpp"
#include "queue/QueueSearch.hpp"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonObject>
#include <QSaveFile>
#include <QThreadPool>
#include <QUrlQuery>
#include <algorithm>

namespace {
constexpr int kMaxArtists = 5000;
constexpr qint64 kDay = 86400000;
constexpr qint64 kFoundTtl = 180 * kDay;
constexpr qint64 kMissingTtl = 30 * kDay;
constexpr qint64 kMaxFileBytes = 4 * 1024 * 1024;

bool fresh(const ArtistOrigins::Record &r, qint64 now) {
  return r.at > 0 && now - r.at < (r.found ? kFoundTtl : kMissingTtl);
}
QString folded(const QString &text) { return QString::fromStdString(tonal::queue::fold(text.toStdString())); }
} // namespace

ArtistOrigins::ArtistOrigins(Fetch fetch, const QString &file, QObject *parent)
    : QObject(parent), m_fetch(std::move(fetch)), m_file(file) {
  m_save.setSingleShot(true);
  m_save.setInterval(3000);
  connect(&m_save, &QTimer::timeout, this, [this] { saveNow(false); });
  load();
}

void ArtistOrigins::saveNow(bool wait) {
  // Serializa aqui e grava numa thread do pool: a interface não espera o disco.
  QJsonObject artists;
  for (auto it = m_cache.cbegin(); it != m_cache.cend(); ++it)
    artists.insert(it.key(), QJsonObject{{"n", it->name}, {"g", it->genres}, {"c", it->city}, {"k", it->country},
                                         {"t", double(it->at)}, {"f", it->found}});
  const QByteArray bytes = QJsonDocument(QJsonObject{{"version", 1}, {"artists", artists}}).toJson(QJsonDocument::Compact);
  const QString file = m_file;
  auto write = [file, bytes] {
    QDir().mkpath(QFileInfo(file).absolutePath());
    QSaveFile out(file);
    if (out.open(QIODevice::WriteOnly)) {
      out.write(bytes);
      out.commit();
    }
  };
  if (wait) write();
  else QThreadPool::globalInstance()->start(write);
}

ArtistOrigins::~ArtistOrigins() {
  if (m_save.isActive()) { m_save.stop(); saveNow(true); }
}

void ArtistOrigins::load() {
  QFile in(m_file);
  if (m_file.isEmpty() || !in.open(QIODevice::ReadOnly) || in.size() > kMaxFileBytes) return;
  const QJsonObject artists = QJsonDocument::fromJson(in.readAll()).object().value("artists").toObject();
  const qint64 now = QDateTime::currentMSecsSinceEpoch();
  for (auto it = artists.constBegin(); it != artists.constEnd() && m_cache.size() < kMaxArtists; ++it) {
    const QJsonObject o = it.value().toObject();
    Record r{o.value("n").toString().left(200), o.value("g").toString().left(200), o.value("c").toString().left(200),
             o.value("k").toString().left(80), qint64(o.value("t").toDouble()), o.value("f").toBool()};
    if (fresh(r, now)) m_cache.insert(it.key(), r);
  }
}

void ArtistOrigins::scheduleSave() {
  if (!m_file.isEmpty()) m_save.start();
}

void ArtistOrigins::request(const QVariantList &artists) {
  const qint64 now = QDateTime::currentMSecsSinceEpoch();
  QStringList wanted, pending;
  QSet<QString> seen;
  for (const QVariant &value : artists) {
    const QVariantMap a = value.toMap();
    const QString id = a.value("id").toString().trimmed();
    const QString name = a.value("name").toString().trimmed().left(200);
    if (id.isEmpty() || name.isEmpty() || seen.contains(id)) continue;
    seen.insert(id);
    wanted << id;
    m_names.insert(id, name);
    const auto it = m_cache.constFind(id);
    if ((it == m_cache.cend() || !fresh(*it, now)) && !m_failed.contains(id) && !m_active.contains(id)) pending << id;
  }
  m_wanted = wanted;
  m_pending = pending;
  // Pedido novo (fila aberta ou alterada): o que o serviço não respondeu tenta de novo.
  for (const QString &id : wanted)
    if (m_failed.remove(id) && !m_active.contains(id) && !m_pending.contains(id)) m_pending << id;
  updateStatus();
  if (m_active.isEmpty()) next();
}

QVariantMap ArtistOrigins::origin(const QString &artistId) const {
  const auto it = m_cache.constFind(artistId);
  if (it == m_cache.cend() || !it->found) return {{"known", it != m_cache.cend()}};
  return {{"known", true}, {"genres", it->genres}, {"city", it->city}, {"country", it->country},
          {"countryName", QString::fromStdString(tonal::queue::countryNamePt(it->country.toStdString()))}};
}

ArtistOrigins::Record ArtistOrigins::fromArtist(const QJsonObject &artist, const QString &name) {
  Record r;
  r.name = name;
  r.found = true;
  const QJsonObject area = artist.value("area").toObject();
  const QJsonObject begin = artist.value("begin-area").toObject();
  QString country = artist.value("country").toString();
  if (country.isEmpty()) country = area.value("iso-3166-1-codes").toArray().first().toString();
  if (country.isEmpty() && area.value("type").toString() == QLatin1String("Country")) country = area.value("name").toString();
  r.country = country.left(80);
  QStringList places;
  if (!begin.value("name").toString().isEmpty()) places << begin.value("name").toString();
  if (area.value("type").toString() != QLatin1String("Country") && !area.value("name").toString().isEmpty() &&
      !places.contains(area.value("name").toString()))
    places << area.value("name").toString();
  r.city = places.join("; ").left(200);
  std::vector<tonal::data::MusicBrainzTag> genres, tags;
  for (const auto &v : artist.value("genres").toArray())
    genres.push_back({v.toObject().value("name").toString().toStdString(), v.toObject().value("count").toInt()});
  for (const auto &v : artist.value("tags").toArray())
    tags.push_back({v.toObject().value("name").toString().toStdString(), v.toObject().value("count").toInt()});
  r.genres = QString::fromStdString(tonal::data::extractMusicBrainzGenres(genres, tags, 4).legacyString).left(200);
  return r;
}

QString ArtistOrigins::uniqueByName(const QJsonDocument &search, const QString &name, QJsonObject *artist) {
  const QString key = folded(name);
  QString found;
  for (const auto &v : search.object().value("artists").toArray()) {
    const QJsonObject a = v.toObject();
    if (key.isEmpty() || folded(a.value("name").toString()) != key) continue;
    if (!found.isEmpty() && found != a.value("id").toString()) return QString(); // homônimos: abster
    found = a.value("id").toString();
    if (artist) *artist = a;
  }
  return found;
}

struct ArtistOrigins::Batch {
  int generation = 0;
  QStringList ids;
  QHash<QString, QString> names;
  QList<QPair<QString, QString>> linked; // {spotify, mbid}
  QStringList byName;
  QSet<QString> delivered;
};

QHash<QString, QStringList> ArtistOrigins::parseLinks(const QJsonDocument &doc) {
  QHash<QString, QStringList> out;
  QJsonArray urls = doc.object().value("urls").toArray();
  if (urls.isEmpty() && doc.object().contains("resource")) urls.append(doc.object());
  for (const auto &u : urls) {
    const QJsonObject url = u.toObject();
    const QString resource = url.value("resource").toString();
    const int at = resource.lastIndexOf(QLatin1String("/artist/"));
    if (at < 0) continue;
    const QString id = resource.mid(at + 8).section('?', 0, 0);
    QStringList &mbids = out[id];
    for (const auto &r : url.value("relations").toArray()) {
      const QString mbid = r.toObject().value("artist").toObject().value("id").toString();
      if (!mbid.isEmpty() && !mbids.contains(mbid)) mbids << mbid;
    }
  }
  return out;
}

QHash<QString, QJsonObject> ArtistOrigins::parseArtists(const QJsonDocument &doc) {
  QHash<QString, QJsonObject> out;
  for (const auto &v : doc.object().value("artists").toArray()) {
    const QJsonObject a = v.toObject();
    if (!a.value("id").toString().isEmpty()) out.insert(a.value("id").toString(), a);
  }
  return out;
}

QUrl ArtistOrigins::linkUrl(const QStringList &spotifyIds) {
  QUrl url("https://musicbrainz.org/ws/2/url");
  QUrlQuery q;
  for (const QString &id : spotifyIds) q.addQueryItem("resource", "https://open.spotify.com/artist/" + id);
  q.addQueryItem("inc", "artist-rels");
  q.addQueryItem("fmt", "json");
  url.setQuery(q);
  return url;
}

QUrl ArtistOrigins::aridUrl(const QStringList &mbids) {
  QStringList terms;
  for (const QString &m : mbids) terms << "arid:" + m;
  QUrl url("https://musicbrainz.org/ws/2/artist/");
  QUrlQuery q;
  q.addQueryItem("fmt", "json");
  q.addQueryItem("limit", "100");
  q.addQueryItem("query", terms.join(" OR "));
  url.setQuery(q);
  return url;
}

void ArtistOrigins::fetchRetry(const QUrl &url, int generation, std::function<void(int, const QJsonDocument &)> done, int attempt) {
  auto alive = [this, generation] { return generation == m_generation; };
  m_fetch(url, [this, url, generation, done, attempt](int status, const QJsonDocument &doc) {
    if (generation != m_generation) return;
    // Ocupado ou conexão caída: o throttle comum já espera o Retry-After; tenta mais duas vezes.
    if ((status == 0 || status == 429 || status >= 500) && attempt < 2) { fetchRetry(url, generation, done, attempt + 1); return; }
    done(status, doc);
  }, alive);
}

void ArtistOrigins::next() {
  if (!m_active.isEmpty()) return;
  const qint64 now = QDateTime::currentMSecsSinceEpoch();
  auto batch = std::make_shared<Batch>();
  while (!m_pending.isEmpty() && batch->ids.size() < kLinkBatch) {
    const QString id = m_pending.takeFirst();
    const auto it = m_cache.constFind(id);
    if ((it != m_cache.cend() && fresh(*it, now)) || m_failed.contains(id)) continue;
    batch->ids << id;
    batch->names.insert(id, m_names.value(id));
    m_active.insert(id);
  }
  updateStatus();
  if (batch->ids.isEmpty() || !m_fetch) { m_active.clear(); return; }
  batch->generation = ++m_generation;
  fetchRetry(linkUrl(batch->ids), batch->generation, [this, batch](int status, const QJsonDocument &doc) {
    if (status != 200 && status != 404) { endBatch(batch); return; }
    const auto links = status == 404 ? QHash<QString, QStringList>{} : parseLinks(doc);
    for (const QString &id : std::as_const(batch->ids)) {
      const QStringList mbids = links.value(id);
      if (mbids.isEmpty()) batch->byName << id;
      else if (mbids.size() > 1) deliver(*batch, id, Record{batch->names.value(id), {}, {}, {}, 0, false}); // link ambíguo: abster
      else batch->linked.append({id, mbids.first()});
    }
    lookupLinked(batch);
  });
}

void ArtistOrigins::lookupLinked(const std::shared_ptr<Batch> &batch) {
  if (batch->linked.isEmpty()) { lookupName(batch, 0); return; }
  QStringList mbids;
  for (const auto &l : std::as_const(batch->linked))
    if (!mbids.contains(l.second)) mbids << l.second;
  fetchRetry(aridUrl(mbids), batch->generation, [this, batch](int status, const QJsonDocument &doc) {
    if (status != 200) { lookupName(batch, 0); return; } // os ligados ficam para a próxima abertura
    const auto artists = parseArtists(doc);
    QList<QPair<QString, QString>> missing;
    for (const auto &l : std::as_const(batch->linked)) {
      const auto it = artists.constFind(l.second);
      if (it == artists.cend()) missing.append(l);
      else deliver(*batch, l.first, fromArtist(*it, batch->names.value(l.first)));
    }
    // Id fundido ou ainda fora do índice de busca: consulta direta, um por vez.
    batch->linked = missing;
    auto one = std::make_shared<std::function<void()>>();
    *one = [this, batch, one] {
      if (batch->linked.isEmpty()) { lookupName(batch, 0); return; }
      const auto l = batch->linked.takeFirst();
      fetchRetry(QUrl("https://musicbrainz.org/ws/2/artist/" + l.second + "?fmt=json&inc=genres+tags"), batch->generation,
                 [this, batch, one, l](int status, const QJsonDocument &artist) {
                   if (status == 200) deliver(*batch, l.first, fromArtist(artist.object(), batch->names.value(l.first)));
                   (*one)();
                 });
    };
    (*one)();
  });
}

void ArtistOrigins::lookupName(const std::shared_ptr<Batch> &batch, int index) {
  if (index >= batch->byName.size()) { endBatch(batch); return; }
  const QString id = batch->byName.at(index), name = batch->names.value(id);
  QUrlQuery q;
  q.addQueryItem("fmt", "json");
  q.addQueryItem("limit", "10");
  q.addQueryItem("query", QStringLiteral("artist:\"%1\"").arg(QString(name).remove('"')));
  QUrl url("https://musicbrainz.org/ws/2/artist/");
  url.setQuery(q);
  fetchRetry(url, batch->generation, [this, batch, index, id, name](int status, const QJsonDocument &doc) {
    if (status == 200) {
      QJsonObject artist;
      if (uniqueByName(doc, name, &artist).isEmpty()) deliver(*batch, id, Record{name, {}, {}, {}, 0, false});
      else deliver(*batch, id, fromArtist(artist, name));
    }
    lookupName(batch, index + 1);
  });
}

void ArtistOrigins::deliver(Batch &batch, const QString &id, const Record &record) {
  batch.delivered.insert(id);
  m_active.remove(id);
  finish(id, record, true);
}

void ArtistOrigins::endBatch(const std::shared_ptr<Batch> &batch) {
  for (const QString &id : std::as_const(batch->ids))
    if (!batch->delivered.contains(id)) m_failed.insert(id); // tenta de novo num próximo pedido, não em laço
  m_active.clear();
  ++m_revision;
  updateStatus();
  emit changed();
  next();
}

void ArtistOrigins::finish(const QString &id, const Record &record, bool cache) {
  if (cache) {
    Record r = record;
    r.at = QDateTime::currentMSecsSinceEpoch();
    m_cache.insert(id, r);
    while (m_cache.size() > kMaxArtists) {
      auto oldest = m_cache.begin();
      for (auto it = m_cache.begin(); it != m_cache.end(); ++it)
        if (it->at < oldest->at && !m_wanted.contains(it.key())) oldest = it;
      m_cache.erase(oldest);
    }
    scheduleSave();
  }
  Q_UNUSED(id);
  ++m_revision;
  updateStatus();
  emit changed();
}

QString ArtistOrigins::statusText(int total, int known, int found, int failed, bool busy) {
  if (total <= 0) return QString();
  if (busy)
    return tr("Origem e gênero (MusicBrainz): %1% · %2 de %3 artistas da fila consultados…").arg(known * 100 / total).arg(known).arg(total);
  QString text = tr("Origem e gênero conhecidos para %1 de %2 artistas da fila (MusicBrainz).").arg(found).arg(total);
  if (failed > 0)
    text += QLatin1Char(' ') + (failed == 1 ? tr("1 artista ficou sem resposta do serviço; nova tentativa ao reabrir a fila.")
                                             : tr("%1 artistas ficaram sem resposta do serviço; nova tentativa ao reabrir a fila.").arg(failed));
  return text;
}

void ArtistOrigins::updateStatus() {
  int known = 0, found = 0, failed = 0;
  for (const QString &id : m_wanted) {
    const auto it = m_cache.constFind(id);
    if (it == m_cache.cend()) { if (m_failed.contains(id)) ++failed; continue; }
    ++known;
    if (it->found) ++found;
  }
  const QString text = statusText(int(m_wanted.size()), known, found, failed, busy());
  if (text != m_status) { m_status = text; emit changed(); }
}
