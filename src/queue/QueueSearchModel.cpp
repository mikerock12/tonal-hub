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

QString QueueSearchModel::countryName(const QString &codeOrName) const {
  return QString::fromStdString(tonal::queue::countryNamePt(codeOrName.toStdString()));
}

void QueueSearchModel::setEntries(const QVariantList &rows, bool fetchOrigins) {
  m_rows = rows.mid(0, 1000);
  rebuild();
  if (!fetchOrigins || !m_origins) return;
  QVariantList artists;
  QSet<QString> seen;
  for (const QVariant &v : m_rows) {
    const QVariantMap r = v.toMap();
    const QString id = r.value("artistId").toString();
    if (id.isEmpty() || seen.contains(id)) continue;
    seen.insert(id);
    QString name = r.value("artist").toString();
    if (name.isEmpty()) name = r.value("artists").toString().section(", ", 0, 0);
    artists << QVariantMap{{"id", id}, {"name", name}};
  }
  m_origins->request(artists);
}

void QueueSearchModel::rebuild() {
  std::vector<tonal::queue::SearchEntry> entries;
  entries.reserve(m_rows.size());
  m_details.clear();
  for (const QVariant &v : m_rows) {
    const QVariantMap r = v.toMap();
    const QVariantMap o = m_origins ? m_origins->origin(r.value("artistId").toString()) : QVariantMap{};
    QString genres = r.value("genre").toString();
    const QString known = o.value("genres").toString();
    if (!known.isEmpty() && !genres.contains(known, Qt::CaseInsensitive)) genres = genres.isEmpty() ? known : genres + ", " + known;
    const QString city = o.value("city").toString(), country = o.value("country").toString();
    entries.push_back({r.value("title").toString().toStdString(), r.value("artists").toString().toStdString(),
                       r.value("album").toString().toStdString(), genres.toStdString(), city.toStdString(),
                       country.toStdString()});
    QStringList detail;
    if (!city.isEmpty()) detail << city.section("; ", 0, 0);
    const QString countryText = o.value("countryName").toString();
    if (!countryText.isEmpty() || !country.isEmpty()) detail << (countryText.isEmpty() ? country : countryText);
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
