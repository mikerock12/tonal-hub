#include "queue/QueueSearchModel.h"

#include "queue/ArtistOrigins.h"

#include <QSet>
#include <algorithm>

QueueSearchModel::QueueSearchModel(ArtistOrigins *origins, QObject *parent) : QObject(parent), m_origins(origins) {
  if (m_origins) connect(m_origins, &ArtistOrigins::changed, this, [this] {
      if (!m_rows.isEmpty()) rebuild();
      else emit changed();
    });
}

QString QueueSearchModel::originStatus() const { return m_origins ? m_origins->status() : QString(); }
bool QueueSearchModel::originsBusy() const { return m_origins && m_origins->busy(); }

QString QueueSearchModel::countryName(const QString &codeOrName) const {
  return QString::fromStdString(tonal::queue::countryNamePt(codeOrName.toStdString()));
}

// Todos os artistas creditados da linha: {id, nome}. Sem artistIds, só o primeiro (artistId).
QList<QPair<QString, QString>> QueueSearchModel::artistCredits(const QVariantMap &r) {
  QList<QPair<QString, QString>> out;
  const QStringList ids = r.value("artistIds").toString().split(QLatin1Char('\n'));
  const QStringList names = r.value("artistNames").toString().split(QLatin1Char('\n'));
  for (int i = 0; i < ids.size() && i < 8; ++i) {
    const QString name = names.value(i).trimmed();
    if (!ids[i].trimmed().isEmpty() && !name.isEmpty()) out.append({ids[i].trimmed(), name});
  }
  if (out.isEmpty()) {
    const QString id = r.value("artistId").toString();
    QString name = r.value("artist").toString();
    if (name.isEmpty()) name = r.value("artists").toString().section(", ", 0, 0);
    if (!id.isEmpty() && !name.isEmpty()) out.append({id, name});
  }
  return out;
}

void QueueSearchModel::setEntries(const QVariantList &rows, bool fetchOrigins) {
  m_rows = rows.mid(0, 1000);
  rebuild();
  if (!fetchOrigins || !m_origins) return;
  QVariantList artists;
  QSet<QString> seen;
  for (const QVariant &v : m_rows) {
    const auto credits = artistCredits(v.toMap());
    for (const auto &c : credits) {
      if (seen.contains(c.first)) continue;
      seen.insert(c.first);
      artists << QVariantMap{{"id", c.first}, {"name", c.second}};
    }
  }
  m_origins->request(artists);
}

void QueueSearchModel::rebuild() {
  std::vector<tonal::queue::SearchEntry> entries;
  entries.reserve(m_rows.size());
  m_details.clear();
  for (const QVariant &v : m_rows) {
    const QVariantMap r = v.toMap();
    // Todos os artistas creditados: um dueto com uma banda japonesa aparece em "Japão".
    QString genres = r.value("genre").toString();
    QStringList cities, countries, countryNames;
    for (const auto &c : artistCredits(r)) {
      const QVariantMap o = m_origins ? m_origins->origin(c.first) : QVariantMap{};
      for (const QString &g : o.value("genres").toString().split(", ", Qt::SkipEmptyParts))
        if (!genres.contains(g, Qt::CaseInsensitive)) genres = genres.isEmpty() ? g : genres + ", " + g;
      for (const QString &city : o.value("city").toString().split("; ", Qt::SkipEmptyParts))
        if (!cities.contains(city)) cities << city;
      const QString country = o.value("country").toString();
      if (!country.isEmpty() && !countries.contains(country)) {
        countries << country;
        const QString pt = o.value("countryName").toString();
        countryNames << (pt.isEmpty() ? country : pt);
      }
    }
    entries.push_back({r.value("title").toString().toStdString(), r.value("artists").toString().toStdString(),
                       r.value("album").toString().toStdString(), genres.toStdString(), cities.join("; ").toStdString(),
                       countries.join(";").toStdString()});
    QStringList detail;
    if (!cities.isEmpty()) detail << cities.first();
    if (!countryNames.isEmpty()) detail << countryNames.join(" / ");
    if (!genres.isEmpty()) detail << genres.section(", ", 0, 1);
    m_details << detail.join(QStringLiteral(" · "));
  }
  m_index.reset(entries);
  ++m_revision;
  emit changed();
}

QVariantList QueueSearchModel::search(const QString &text, int limit) const {
  QVariantList out;
  const auto hits = m_index.search(text.toStdString(), std::size_t(std::clamp(limit, 1, 1000)));
  out.reserve(int(hits.size()));
  for (const auto &h : hits)
    out << QVariantMap{{"index", h.index}, {"fields", h.fields}, {"detail", m_details.value(h.index)}};
  return out;
}
