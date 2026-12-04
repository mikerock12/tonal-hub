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
    if ((it == m_cache.cend() || !fresh(*it, now)) && !m_failed.contains(id) && id != m_active) pending << id;
  }
  m_wanted = wanted;
  m_pending = pending;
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

void ArtistOrigins::next() {
  if (!m_active.isEmpty()) return;
  const qint64 now = QDateTime::currentMSecsSinceEpoch();
  while (!m_pending.isEmpty()) {
    const QString id = m_pending.takeFirst();
    const auto it = m_cache.constFind(id);
    if (it != m_cache.cend() && fresh(*it, now)) continue;
    m_active = id;
    break;
  }
  updateStatus();
  if (m_active.isEmpty() || !m_fetch) return;
  const QString id = m_active, name = m_names.value(id);
  const int generation = ++m_generation;
  auto alive = [this, generation] { return generation == m_generation; };
  auto failed = [this, id, generation] {
    if (generation != m_generation) return;
    m_failed.insert(id); // tenta de novo numa próxima abertura do app, não em laço
    m_active.clear();
    next();
  };
  auto byName = [this, id, name, generation, alive, failed] {
    QUrlQuery q;
    q.addQueryItem("fmt", "json");
    q.addQueryItem("limit", "10");
    q.addQueryItem("query", QStringLiteral("artist:\"%1\"").arg(QString(name).remove('"')));
    QUrl url("https://musicbrainz.org/ws/2/artist/");
    url.setQuery(q);
    m_fetch(url, [this, id, name, generation, failed](int status, const QJsonDocument &doc) {
      if (generation != m_generation) return;
      if (status != 200) { failed(); return; }
      QJsonObject artist;
      if (uniqueByName(doc, name, &artist).isEmpty()) { finish(id, Record{name, {}, {}, {}, 0, false}, true); return; }
      finish(id, fromArtist(artist, name), true);
    }, alive);
  };
  QUrl link("https://musicbrainz.org/ws/2/url");
  QUrlQuery lq;
  lq.addQueryItem("resource", "https://open.spotify.com/artist/" + id);
  lq.addQueryItem("inc", "artist-rels");
  lq.addQueryItem("fmt", "json");
  link.setQuery(lq);
  m_fetch(link, [this, id, name, generation, alive, failed, byName](int status, const QJsonDocument &doc) {
    if (generation != m_generation) return;
    if (status == 404) { byName(); return; }
    if (status != 200) { failed(); return; }
    QSet<QString> mbids;
    for (const auto &v : doc.object().value("relations").toArray()) {
      const QString mbid = v.toObject().value("artist").toObject().value("id").toString();
      if (!mbid.isEmpty()) mbids.insert(mbid);
    }
    if (mbids.size() != 1) { if (mbids.isEmpty()) byName(); else finish(id, Record{name, {}, {}, {}, 0, false}, true); return; }
    m_fetch(QUrl("https://musicbrainz.org/ws/2/artist/" + *mbids.cbegin() + "?fmt=json&inc=genres+tags"),
            [this, id, name, generation, failed](int status, const QJsonDocument &artist) {
              if (generation != m_generation) return;
              if (status != 200) { failed(); return; }
              finish(id, fromArtist(artist.object(), name), true);
            }, alive);
  }, alive);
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
  m_active.clear();
  ++m_revision;
  updateStatus();
  emit changed();
  next();
}

void ArtistOrigins::updateStatus() {
  int known = 0, found = 0;
  for (const QString &id : m_wanted) {
    const auto it = m_cache.constFind(id);
    if (it == m_cache.cend()) continue;
    ++known;
    if (it->found) ++found;
  }
  const int total = m_wanted.size();
  QString text;
  if (total == 0) text = QString();
  else if (!m_active.isEmpty() || !m_pending.isEmpty())
    text = tr("Origem e gênero (MusicBrainz): %1 de %2 artistas da fila consultados…").arg(known).arg(total);
  else
    text = tr("Origem e gênero conhecidos para %1 de %2 artistas da fila (MusicBrainz).").arg(found).arg(total);
  if (text != m_status) { m_status = text; emit changed(); }
}
