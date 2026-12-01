#include "MusicCompanion.h"
#include "GenreNormalizer.hpp"
#include "RepertoireReport.hpp"
#include "PersonalDatabase.h"
#include "HomeAlbums.h"
#include <QCoreApplication>
#include <QPointer>
#include <QFileInfo>
#include <QDir>
#include <QJsonArray>
#include <QFile>
#include <QDateTime>
#include <QTimeZone>
#include <QRegularExpression>
#include <QSet>
#include <QCryptographicHash>
#include <QSaveFile>
#include <QUrlQuery>
#include <algorithm>

QVariantList MusicCompanion::searches() const{QVariantList list;QSet<QString> seen;for(auto v:m_data["searches"].toArray()){auto q=v.toString().trimmed().left(200);if(!q.isEmpty()&&!seen.contains(q.toCaseFolded())&&list.size()<20){seen.insert(q.toCaseFolded());list<<q;}}return list;}
void MusicCompanion::rememberSearch(const QString &raw){QString q=raw.trimmed().left(200);if(q.isEmpty())return;QJsonArray list;list.append(q);for(auto v:m_data["searches"].toArray())if(v.isString()&&v.toString().compare(q,Qt::CaseInsensitive)!=0&&list.size()<20)list.append(v);m_data["searches"]=list;save();}
void MusicCompanion::forgetSearch(const QString &query){QJsonArray list;for(auto v:m_data["searches"].toArray())if(!query.isEmpty()&&v.toString()!=query)list.append(v);m_data["searches"]=list;save();}
// Stored names (preferences/backup). Same lists as LyricAppearance.FONTS/EFFECTS on Android.
QStringList MusicCompanion::lyricFonts(){return {"Sans","Serif","Mono","Rounded","Fina","Média","Negra","Condensada","Casual","Cursiva","Versalete","Máquina"};}
QStringList MusicCompanion::lyricEffects(){return {"Normal","Contorno","Contorno grosso","Brilho","Neon","Sombra","Relevo","3D","Vazado","Marca-texto","Gradiente","Piscante"};}
QVariantMap MusicCompanion::lyricStyle() const{QVariantMap s{{"lyricFont","Sans"},{"translationFont","Sans"},{"lyricColor","#F5F5F5"},{"translationColor","#CEE9F0"},{"lyricSize",26},{"translationSize",21}};for(auto prefix:{QString("lyric"),QString("translation")}){s[prefix+"OutlineColor"]="#101722";s[prefix+"Effect"]="Normal";s[prefix+"Bold"]=prefix=="lyric";s[prefix+"Italic"]=false;s[prefix+"Underline"]=false;}auto saved=m_data["lyricStyle"].toObject();for(auto it=saved.begin();it!=saved.end();++it)if(s.contains(it.key())){if((it.key().endsWith("Bold")||it.key().endsWith("Italic")||it.key().endsWith("Underline"))&&it.value().isBool())s[it.key()]=it.value().toBool();else if(it.key().endsWith("Effect")&&MusicCompanion::lyricEffects().contains(it.value().toString()))s[it.key()]=it.value().toString();else if(it.key().endsWith("Font")&&MusicCompanion::lyricFonts().contains(it.value().toString()))s[it.key()]=it.value().toString();else if(it.key().endsWith("Color")&&QRegularExpression("^#[0-9a-fA-F]{6}$").match(it.value().toString()).hasMatch())s[it.key()]=it.value().toString();else if(it.key().endsWith("Size")&&it.value().isDouble())s[it.key()]=std::clamp(it.value().toInt(),16,44);}return s;}
void MusicCompanion::setLyricStyle(const QString &key,const QVariant &value){auto s=lyricStyle();if(!s.contains(key))return;if(key.endsWith("Effect")&&!MusicCompanion::lyricEffects().contains(value.toString()))return;if(key.endsWith("Font")&&!MusicCompanion::lyricFonts().contains(value.toString()))return;if(key.endsWith("Color")&&!QRegularExpression("^#[0-9a-fA-F]{6}$").match(value.toString()).hasMatch())return;s[key]=key.endsWith("Size")?QVariant(std::clamp(value.toInt(),16,44)):value;m_data["lyricStyle"]=QJsonObject::fromVariantMap(s);save();}
namespace {
tonal::data::RepertoireReportV2 buildRepertoireFromSnapshot(const QJsonObject &data, int days) {
  days = std::clamp(days, 0, 365000);
  const qint64 now = QDateTime::currentMSecsSinceEpoch();
  const qint64 cutoff = days == 0 ? 0 : QDateTime(QDate::currentDate().addDays(1 - days), QTime(0, 0), QTimeZone::systemTimeZone()).toMSecsSinceEpoch();
  const qint64 prevCutoff = days == 0 ? 0 : QDateTime(QDate::currentDate().addDays(1 - 2 * days), QTime(0, 0), QTimeZone::systemTimeZone()).toMSecsSinceEpoch();
  std::unordered_map<std::string, tonal::data::TrackRecord> tracks;
  const auto trObj = data["tracks"].toObject();
  for (auto it = trObj.constBegin(); it != trObj.constEnd(); ++it) {
    const auto o = it.value().toObject();
    tonal::data::TrackRecord tr;
    tr.key = it.key().toStdString();
    tr.title = o["title"].toString().toStdString();
    tr.artist = o["artist"].toString().toStdString();
    tr.album = o["album"].toString().toStdString();
    tr.rawGenre = o["genre"].toString().toStdString();
    tr.genreSource = o["genreSource"].toString().toStdString();
    tr.manualGenre = o["genreSource"].toString().contains(QStringLiteral("manual"), Qt::CaseInsensitive);
    // Clima sonoro só existe quando há análise DSP local autorizada registrada no track.
    if (o["soundAnalyzed"].toBool()) {
      tr.sound.available = true;
      tr.sound.energy = o["soundEnergy"].toDouble();
      tr.sound.rhythm = o["soundRhythm"].toDouble();
      tr.sound.softness = o["soundSoftness"].toDouble();
      tr.sound.quality = o["soundQuality"].toDouble(0.8);
    }
    if (o["lyricsAnalyzed"].toBool()) {
      tr.lyrics.analyzed = true;
      tr.lyrics.quality = o["lyricQuality"].toDouble(0.75);
      const auto toneObj = o["tone"].toObject();
      tr.lyrics.intense = toneObj["intenso"].toDouble();
      tr.lyrics.contemplative = toneObj["contemplativo"].toDouble();
      tr.lyrics.affective = toneObj["afetivo"].toDouble();
      tr.lyrics.festive = toneObj["festivo"].toDouble();
      const auto topObj = o["topics"].toObject();
      for (auto tit = topObj.constBegin(); tit != topObj.constEnd(); ++tit)
        tr.lyrics.topics[tit.key().toStdString()] = tit.value().toDouble();
    }
    tracks.emplace(tr.key, std::move(tr));
  }
  std::vector<tonal::data::ListenEvent> events;
  const auto evArr = data["events"].toArray();
  events.reserve(size_t(evArr.size()));
  qint64 earliestAt = now;
  for (const auto &v : evArr) {
    const auto e = v.toObject();
    const qint64 at = qint64(e["at"].toDouble());
    if (at > 0 && at < earliestAt)
      earliestAt = at;
    tonal::data::ListenEvent ev;
    ev.trackKey = e["key"].toString().toStdString();
    ev.atMs = at;
    ev.listenedMs = qint64(std::clamp(e["ms"].toDouble(), 0., 86400000.));
    ev.plays = e.contains("plays") ? std::max(0, e["plays"].toInt()) : (e["play"].toBool() ? 1 : 0);
    ev.dayKey = QDateTime::fromMSecsSinceEpoch(at).date().toString(QStringLiteral("yyyy-MM-dd")).toStdString();
    events.push_back(std::move(ev));
  }
  const bool prevComplete = days > 0 && earliestAt <= prevCutoff;
  return tonal::data::computeRepertoireReport(tracks, events, days, cutoff, now, prevCutoff, prevComplete);
}

QVariantMap repertoireToVariant(const tonal::data::RepertoireReportV2 &rep) {
  auto mapAxes = [](const std::vector<tonal::data::WeightedAxis> &list) {
    QVariantList out;
    for (const auto &ax : list) {
      out << QVariantMap{
          {"id", QString::fromUtf8(ax.id.c_str())},
          {"label", QString::fromUtf8(ax.label.c_str())},
          {"available", ax.available},
          {"publishable", ax.publishable},
          {"score", ax.score100},
          {"coverage", ax.coverageRatio},
          {"coveredMs", double(ax.coveredMs)},
          {"distinctTracks", ax.distinctTracks},
          {"qualitative", QString::fromUtf8(ax.qualitativeLabel.c_str())},
          {"reason", QString::fromUtf8(ax.unavailabilityReason.c_str())},
      };
    }
    return out;
  };
  QVariantList genres, trend, examples;
  for (const auto &g : rep.genres) {
    genres << QVariantMap{
        {"id", QString::fromUtf8(g.id.c_str())},
        {"label", QString::fromUtf8(g.label.c_str())},
        {"ms", double(g.ms)},
        {"share", g.sharePercent},
        {"trackCount", g.distinctTracks},
        {"plays", g.plays},
        {"unknown", g.unknown},
    };
  }
  for (const auto &d : rep.dailyTrend)
    trend << QVariantMap{{"day", QString::fromUtf8(d.day.c_str())}, {"ms", double(d.ms)}, {"plays", d.plays}};
  for (const auto &ex : rep.examples) {
    examples << QVariantMap{
        {"key", QString::fromUtf8(ex.key.c_str())},
        {"title", QString::fromUtf8(ex.title.c_str())},
        {"artist", QString::fromUtf8(ex.artist.c_str())},
        {"genre", QString::fromUtf8(ex.genreLabel.c_str())},
        {"ms", double(ex.ms)},
        {"plays", ex.plays},
        {"dominantTheme", QString::fromUtf8(ex.dominantTheme.c_str())},
    };
  }
  return {
      {"schemaVersion", rep.schemaVersion},
      {"days", rep.days},
      {"totalMs", double(rep.totalMs)},
      {"totalPlays", rep.totalPlays},
      {"distinctTracks", rep.distinctTracks},
      {"distinctArtists", rep.distinctArtists},
      {"distinctAlbums", rep.distinctAlbums},
      {"lyricsAnalyzedTracks", rep.lyricsAnalyzedTracks},
      {"soundAnalyzedTracks", rep.soundAnalyzedTracks},
      {"genreCoverage", rep.genreCoverageRatio},
      {"lyricCoverage", rep.lyricCoverageRatio},
      {"soundCoverage", rep.soundCoverageRatio},
      {"genres", genres},
      {"soundAxes", mapAxes(rep.soundAxes)},
      {"lyricAxes", mapAxes(rep.lyricAxes)},
      {"dailyTrend", trend},
      {"examples", examples},
      {"comparison", QVariantMap{
                         {"complete", rep.comparison.complete},
                         {"previousMs", double(rep.comparison.previousMs)},
                         {"deltaMs", double(rep.comparison.deltaMs)},
                         {"hasPercent", rep.comparison.hasPercent},
                         {"deltaPercent", rep.comparison.deltaPercent},
                     }},
      {"enoughData", rep.enoughDataForHighlight},
      {"mixed", rep.mixedRepertoire},
      {"headline", QString::fromUtf8(rep.headline.c_str())},
      {"summary", QString::fromUtf8(rep.summaryText.c_str())},
      {"methodology", QString::fromUtf8(rep.methodologyNote.c_str())},
  };
}
} // namespace

QVariantMap MusicCompanion::statisticsFor(const QJsonObject &data,int days,const QString &dimension){
  days=std::clamp(days,0,365000);const qint64 now=QDateTime::currentMSecsSinceEpoch(),cutoff=days==0?0:QDateTime(QDate::currentDate().addDays(1-days),QTime(0,0),QTimeZone::systemTimeZone()).toMSecsSinceEpoch();auto tracks=data["tracks"].toObject();QMap<QString,QVariantMap> groups;QSet<QString> heard,analyzed,artists,albums;QMap<QString,double> tones;QHash<QString,QJsonObject> profiles;double totalMs=0;int totalPlays=0,genreCount=0;
  for(auto value:data["events"].toArray()){
    auto e=value.toObject();double at=e["at"].toDouble();if(at<cutoff||at>now)continue;auto t=tracks[e["key"].toString()].toObject();if(t.isEmpty())continue;auto trackKey=e["key"].toString();const auto artist=t["artist"].toString(),album=t["album"].toString();
    double ms=std::clamp(e["ms"].toDouble(),0.,86400000.);const int play=e.contains("plays")?std::max(0,e["plays"].toInt()):(e["play"].toBool()?1:0);
    const auto parsedGenre=tonal::data::normalizeGenreString(t["genre"].toString().toStdString());
    const QString albumKey=artist+"|"+album;
    auto accumulateBucket=[&](const QString &id,const QString &label,double shareMs){
      auto r=groups.value(id,QVariantMap{{"id",id},{"label",label},{"ms",0.},{"plays",0},{"tracks",QVariantList{}},{"trackTotals",QVariantMap{}},{"albumTotals",QVariantMap{}}});
      r["ms"]=r["ms"].toDouble()+shareMs;r["plays"]=r["plays"].toInt()+play;
      auto totals=r["trackTotals"].toMap();auto tr=totals.value(trackKey,t.toVariantMap()).toMap();
      if(!parsedGenre.genres.empty())tr["genre"]=QString::fromUtf8(parsedGenre.legacyString.c_str());
      tr["listenedMs"]=tr.value("listenedMs").toDouble()+shareMs;tr["listenedPlays"]=tr.value("listenedPlays").toInt()+play;totals[trackKey]=tr;r["trackTotals"]=totals;
      auto albumTotals=r["albumTotals"].toMap();auto ar=albumTotals[albumKey].toMap();ar["album"]=album.isEmpty()?"Álbum não informado":album;ar["artist"]=artist;ar["ms"]=ar["ms"].toDouble()+shareMs;ar["plays"]=ar["plays"].toInt()+play;auto ids=ar["trackIds"].toStringList();if(!ids.contains(trackKey))ids<<trackKey;ar["trackIds"]=ids;ar["trackCount"]=ids.size();albumTotals[albumKey]=ar;r["albumTotals"]=albumTotals;groups[id]=r;
    };
    if(dimension=="genres"){
      if(parsedGenre.genres.empty()){
        accumulateBucket(QStringLiteral("__unknown__"),QStringLiteral("Não identificado"),ms);
      }else{
        const double part=ms/double(parsedGenre.genres.size());
        for(const auto &g:parsedGenre.genres)
          accumulateBucket(QString::fromUtf8(g.id.c_str()),QString::fromUtf8(g.label.c_str()),part);
      }
    }else{
      QString label=dimension=="artists"?artist:dimension=="albums"?album:dimension=="days"?QDateTime::fromMSecsSinceEpoch(qint64(at)).date().toString("yyyy-MM-dd"):t["title"].toString();
      if(label.isEmpty())label="Não informado";
      QString id=dimension=="tracks"?trackKey:dimension=="albums"?artist+"|"+label:label;
      accumulateBucket(id,label,ms);
    }
    totalMs+=ms;totalPlays+=play;heard.insert(trackKey);if(!artist.isEmpty())artists.insert(artist);if(!album.isEmpty())albums.insert(albumKey);if(t["lyricsAnalyzed"].toBool())analyzed.insert(trackKey);if(!parsedGenre.genres.empty())genreCount++;auto profile=profiles.value(trackKey);if(profile.isEmpty()){profile=t["tone"].toObject();if(profile.isEmpty())profile=QJsonObject::fromVariantMap(tone({},QString::fromUtf8(parsedGenre.legacyString.c_str())));profiles.insert(trackKey,profile);}for(auto it=profile.begin();it!=profile.end();++it)tones[it.key()]+=it.value().toDouble()*ms;
  }
  QVariantList rows;for(auto r:groups){if(r["label"]=="Não informado")continue;QVariantList entries,albumRows;auto totals=r.take("trackTotals").toMap();for(auto v:totals)entries<<v;auto als=r.take("albumTotals").toMap();for(auto v:als)if(v.toMap()["album"]!="Álbum não informado")albumRows<<v;std::stable_sort(entries.begin(),entries.end(),[](auto a,auto b){return a.toMap()["listenedMs"].toDouble()>b.toMap()["listenedMs"].toDouble();});r["tracks"]=entries;r["albums"]=albumRows;r["trackCount"]=entries.size();r["albumCount"]=albumRows.size();if(dimension=="genres"&&totalMs>0)r["share"]=100.0*r["ms"].toDouble()/totalMs;rows<<r;}if(dimension!="days")std::stable_sort(rows.begin(),rows.end(),[](auto a,auto b){const bool au=a.toMap()["id"]=="__unknown__",bu=b.toMap()["id"]=="__unknown__";if(au!=bu)return !au;return a.toMap()["ms"].toDouble()>b.toMap()["ms"].toDouble();});if(rows.size()>30)rows=rows.mid(0,30);
  QString dominant;double best=0;for(auto it=tones.begin();it!=tones.end();++it)if(it.value()>best){best=it.value();dominant=it.key();}QString vibe=totalPlays>=3&&!analyzed.isEmpty()&&!dominant.isEmpty()?"Clima "+dominant:"Dados insuficientes";
  QVariantList suggestions;QVariantList suggestionCards;QSet<QString> known;QHash<QString,QString> matchedReason;std::vector<tonal::data::CanonicalGenre> heardGenres;
  for(auto h:heard){auto t=tracks[h].toObject();known.insert(t["artist"].toString().toCaseFolded());auto pg=tonal::data::normalizeGenreString(t["genre"].toString().toStdString());for(const auto &g:pg.genres)heardGenres.push_back(g);}
  QFile f(":/companion/resources/music-rules.json");f.open(QIODevice::ReadOnly);auto rules=QJsonDocument::fromJson(f.readAll()).object();
  for(auto v:rules["recommendations"].toArray()){auto rule=v.toObject();QString matchedLabel;
    for(auto g:rule["genres"].toArray()){const auto target=g.toString().toStdString();for(const auto &hg:heardGenres)if(tonal::data::genreMatchesTarget(hg,target)){matchedLabel=QString::fromUtf8(hg.label.c_str());break;}if(!matchedLabel.isEmpty())break;}
    if(!matchedLabel.isEmpty())for(auto a:rule["artists"].toArray()){const QString name=a.toString();if(!known.contains(name.toCaseFolded())&&!suggestions.contains(name)){suggestions<<name;suggestionCards<<QVariantMap{{"artist",name},{"reason","Porque você ouviu "+matchedLabel},{"source","Editorial Tonal"}};}}
  }
  const auto repertoire=repertoireToVariant(buildRepertoireFromSnapshot(data,days));
  return {{"rows",rows},{"ms",totalMs},{"plays",totalPlays},{"vibe",vibe},{"coverage",heard.size()},{"lyricCoverage",analyzed.size()},{"artistCount",artists.size()},{"albumCount",albums.size()},{"recommendations",suggestions.mid(0,12)},{"recommendationCards",suggestionCards.mid(0,12)},{"repertoire",repertoire},{"explanation",QString("%1 escutas • %2 músicas • %3 artistas • %4 álbuns. Letras analisadas: %5/%2; estilos em %6 sessões. Leitura do repertório, sem diagnóstico pessoal.").arg(totalPlays).arg(heard.size()).arg(artists.size()).arg(albums.size()).arg(analyzed.size()).arg(genreCount)}};
}
QVariantMap MusicCompanion::insightsFor(const QJsonObject &data,int days){
  auto report=statisticsFor(data,days,"artists");report["artists"]=report["rows"];report["albums"]=statisticsFor(data,days,"albums")["rows"];report["genres"]=statisticsFor(data,days,"genres")["rows"];QMap<QString,double> sums;QSet<QString> coverage;double ms=0;auto tracks=data["tracks"].toObject();const qint64 now=QDateTime::currentMSecsSinceEpoch(),cutoff=days<=0?0:QDateTime(QDate::currentDate().addDays(1-std::clamp(days,1,365000)),QTime(0,0),QTimeZone::systemTimeZone()).toMSecsSinceEpoch();for(auto v:data["events"].toArray()){auto e=v.toObject();if(e["at"].toDouble()<cutoff||e["at"].toDouble()>now)continue;auto t=tracks[e["key"].toString()].toObject();auto topics=t["topics"].toObject();if(topics.isEmpty())continue;double duration=e["ms"].toDouble();ms+=duration;coverage.insert(e["key"].toString());for(auto it=topics.begin();it!=topics.end();++it)if(it.value().toDouble()>=.60)sums[it.key()]+=duration;}QVariantList themes;for(auto it=sums.begin();it!=sums.end();++it)themes<<QVariantMap{{"label",it.key()},{"percent",ms>0?100*it.value()/ms:0}};std::stable_sort(themes.begin(),themes.end(),[](auto a,auto b){return a.toMap()["percent"].toDouble()>b.toMap()["percent"].toDouble();});report["themes"]=themes;report["modelCoverage"]=coverage.size();report["model"]="TonalMuse Tiny v1 • classificador local C++ • 32 KiB de pesos";return report;
}

QString MusicCompanion::syncKey() const{QByteArray bytes=key(m_current).toUtf8();for(auto v:m_lines){auto r=v.toMap();bytes+=QByteArray::number(r["time"].toInt())+"|"+r["text"].toString().toUtf8()+"\n";}return QString::fromLatin1(QCryptographicHash::hash(bytes,QCryptographicHash::Sha256).toHex());}
bool MusicCompanion::syncEnabled() const{return m_data["lyricSync"].toObject()[syncKey()].toObject()["enabled"].toBool(true);}
int MusicCompanion::syncOffset() const{return m_data["lyricSync"].toObject()[syncKey()].toObject()["offsetMs"].toInt();}
void MusicCompanion::setSyncEnabled(bool on){auto all=m_data["lyricSync"].toObject(),state=all[syncKey()].toObject();state["enabled"]=on;all[syncKey()]=state;if(all.size()>500)all.erase(all.begin());m_data["lyricSync"]=all;save();emit lyricsChanged();}
void MusicCompanion::alignLyrics(int row,int position){if(row<0||row>=m_lines.size())return;auto all=m_data["lyricSync"].toObject(),state=all[syncKey()].toObject();int time=m_lines[row].toMap()["time"].toInt();if(time>=0)state["offsetMs"]=time-position;else{auto marks=state["marks"].toObject();marks[QString::number(row)]=std::max(0,position);state["marks"]=marks;}state["enabled"]=true;all[syncKey()]=state;m_data["lyricSync"]=all;save();emit lyricsChanged();}
int MusicCompanion::lineAt(int position) const{auto state=m_data["lyricSync"].toObject()[syncKey()].toObject();if(!state["enabled"].toBool(true))return -1;int found=-1;for(int i=0;i<m_lines.size();++i){int time=m_lines[i].toMap()["time"].toInt();if(time>=0&&time<=position+state["offsetMs"].toInt())found=i;else if(time<0){auto mark=state["marks"].toObject()[QString::number(i)];if(mark.isDouble()&&mark.toInt()<=position)found=i;}}return found;}
bool MusicCompanion::exportSyncFeedback(const QUrl &url){if(!url.isLocalFile())return false;QSaveFile file(url.toLocalFile());if(!file.open(QIODevice::WriteOnly))return false;QJsonObject feedback{{"format","tonal-lyrics-sync-feedback-v1"},{"track",QJsonObject::fromVariantMap(safeTrack(m_current))},{"lyricFingerprint",syncKey()},{"alignment",m_data["lyricSync"].toObject()[syncKey()]},{"provider","LRCLIB"},{"notice","Ajuste local desta versão; revise antes de compartilhar. Nenhum envio automático."}};file.write(QJsonDocument(feedback).toJson());return file.commit();}
QVariantMap MusicCompanion::summary(const QString &kind,const QString &value) const{
  if(m_summaryRevision!=m_revision){m_summaryRevision=m_revision;m_summary.clear();auto tracks=recentState().value("tracks").toObject();for(auto v:m_data["events"].toArray()){auto e=v.toObject();auto t=tracks[e["key"].toString()].toObject();if(t.isEmpty())continue;for(auto dim:{QString("track"),QString("artist"),QString("album")}){QString id=dim=="track"?e["key"].toString():dim=="artist"?t["artist"].toString():t["artist"].toString()+"|"+t["album"].toString();auto k=dim+"|"+id;auto r=m_summary[k];r["ms"]=r["ms"].toDouble()+std::clamp(e["ms"].toDouble(),0.,86400000.);r["plays"]=r["plays"].toInt()+(e["play"].toBool()?1:0);auto ids=r["ids"].toStringList();if(!ids.contains(e["key"].toString()))ids<<e["key"].toString();r["ids"]=ids;r["tracks"]=ids.size();m_summary[k]=r;}}}return m_summary.value(kind+"|"+value);
}
void MusicCompanion::mergeMetadata(const QString &id,const QVariantMap &patch){auto track=storedTrack(id);if(track.isEmpty())return;for(auto field:{"album","image","genre","artistId","albumId","genreSource","metadataSource"})if(!patch.value(field).toString().isEmpty()){if(QString(field)=="genre"){const auto parsed=tonal::data::normalizeGenreString(patch.value(field).toString().toStdString(),patch.value("genreSource").toString().toStdString());if(!parsed.genres.empty()){track["genre"]=QString::fromUtf8(parsed.legacyString.c_str());track["genreSchemaVersion"]=tonal::data::kGenreSchemaVersion;track["genreStatus"]=QStringLiteral("valid");}}else track[field]=patch.value(field).toString();}rememberTrack(id,track);if(key(m_current)==id){m_current=track.toVariantMap();emit currentChanged();}save();}

void MusicCompanion::refreshMetadata(){auto events=m_data["events"].toArray();auto checks=m_data["metadataChecks"].toObject();int count=0;for(int i=events.size()-1;i>=0&&count<24;--i){auto id=events[i].toObject()["key"].toString();auto t=storedTrack(id);if(t.isEmpty()||m_metadataPending.contains(id))continue;const auto check=checks[id].toObject();if(QDateTime::currentMSecsSinceEpoch()-qint64(check["at"].toDouble())<qint64(check["ttl"].toDouble(3600000)))continue;if(!t["genre"].toString().isEmpty()&&!t["album"].toString().isEmpty())continue;m_metadataPending.insert(id);m_metadataQueue<<id;count++;}metadataNext();}
bool MusicCompanion::lookUpGenre(const QVariantMap &track){
  rememberTracks({track});const auto id=key(track);const auto t=storedTrack(id);if(t.isEmpty())return false;
  const auto check=m_data["metadataChecks"].toObject()[id].toObject();
  if(QDateTime::currentMSecsSinceEpoch()-qint64(check["at"].toDouble())<qint64(check["ttl"].toDouble(3600000)))return false;
  if(!m_metadataPending.contains(id)){m_metadataPending.insert(id);m_metadataQueue.prepend(id);metadataNext();}
  return true;
}
void MusicCompanion::metadataNext(){
  if(m_metadataBusy||m_metadataQueue.isEmpty())return;m_metadataBusy=true;const auto id=m_metadataQueue.takeFirst();const auto track=storedTrack(id);
  const auto cacheKey=track["artist"].toString()+"|"+track["album"].toString();auto finish=[this,id,cacheKey](const QString &genre){if(!genre.isEmpty()){mergeMetadata(id,{{"genre",genre},{"genreSource","MusicBrainz • artista confirmado"}});auto cache=m_data["publicArtistMetadata"].toObject();cache[cacheKey]=QJsonObject{{"genre",genre},{"at",double(QDateTime::currentMSecsSinceEpoch())}};if(cache.size()>1000)cache.erase(cache.begin());m_data["publicArtistMetadata"]=cache;}auto checks=m_data["metadataChecks"].toObject();checks[id]=QJsonObject{{"at",double(QDateTime::currentMSecsSinceEpoch())},{"ttl",double(genre.isEmpty()?3600000:30LL*86400000)}};m_data["metadataChecks"]=checks;save();m_metadataPending.remove(id);m_metadataBusy=false;QTimer::singleShot(1200,this,[this]{metadataNext();});};
  auto cached=m_data["publicArtistMetadata"].toObject()[cacheKey].toObject();if(QDateTime::currentMSecsSinceEpoch()-qint64(cached["at"].toDouble())<30LL*86400000&&!cached["genre"].toString().isEmpty()){finish(cached["genre"].toString());return;}
  const QString name=track["artist"].toString();if(name.isEmpty()){finish({});return;}emit metadataRequested(track.toVariantMap());
  auto fetchGenre=[this,finish](QString artist){if(artist.isEmpty()){finish({});return;}QTimer::singleShot(1200,this,[this,finish,artist]{get(QUrl("https://musicbrainz.org/ws/2/artist/"+artist+"?fmt=json&inc=genres+tags"),[finish](int status,const QJsonDocument &doc){if(status!=200){finish({});return;}std::vector<tonal::data::MusicBrainzTag> mbGenres,mbTags;for(auto v:doc.object()["genres"].toArray()){auto o=v.toObject();mbGenres.push_back({o["name"].toString().toStdString(),o["count"].toInt()});}for(auto v:doc.object()["tags"].toArray()){auto o=v.toObject();mbTags.push_back({o["name"].toString().toStdString(),o["count"].toInt()});}const auto parsed=tonal::data::extractMusicBrainzGenres(mbGenres,mbTags,4);finish(QString::fromUtf8(parsed.legacyString.c_str()));});});};
  QString album=track["album"].toString();album.remove(QRegularExpression("\\s*\\(.*?\\)|\\s*\\[.*?\\]"));album=album.trimmed();
  auto findRelease=[this,finish,fetchGenre,name,album]{if(album.isEmpty()){finish({});return;}QTimer::singleShot(1200,this,[this,finish,fetchGenre,name,album]{QUrl url("https://musicbrainz.org/ws/2/release-group/");QUrlQuery query;query.addQueryItem("fmt","json");query.addQueryItem("limit","10");auto artist=name;artist.remove('"');auto title=album;title.remove('"');query.addQueryItem("query","artist:\""+artist+"\" AND releasegroup:\""+title+"\"");url.setQuery(query);get(url,[finish,fetchGenre,name,album](int status,const QJsonDocument &doc){if(status!=200){finish({});return;}QSet<QString> ids;for(auto v:doc.object()["release-groups"].toArray()){auto r=v.toObject();if(r["title"].toString().compare(album,Qt::CaseInsensitive)!=0)continue;for(auto credit:r["artist-credit"].toArray()){auto a=credit.toObject()["artist"].toObject();if(a["name"].toString().compare(name,Qt::CaseInsensitive)==0&&!a["id"].toString().isEmpty())ids.insert(a["id"].toString());}}if(ids.size()==1)fetchGenre(*ids.begin());else finish({});});});};
  QUrl url("https://musicbrainz.org/ws/2/artist/");QUrlQuery query;query.addQueryItem("fmt","json");query.addQueryItem("limit","8");auto literal=name;literal.remove('"');query.addQueryItem("query","artist:\""+literal+"\"");url.setQuery(query);
  get(url,[finish,fetchGenre,findRelease,name](int status,const QJsonDocument &doc){if(status!=200){finish({});return;}QSet<QString> ids;for(auto v:doc.object()["artists"].toArray()){auto a=v.toObject();if(a["name"].toString().compare(name,Qt::CaseInsensitive)==0&&a["score"].toInt()>=98)ids.insert(a["id"].toString());}if(ids.size()==1)fetchGenre(*ids.begin());else findRelease();});
}

QVariantMap MusicCompanion::statistics(int days,const QString &dimension) const{return statisticsFor(recentState(),days,dimension);}
QVariantMap MusicCompanion::insights(int days) const{return m_statisticsDays==days&&!m_insightsReport.isEmpty()?m_insightsReport:insightsFor(recentState(),days);}
void MusicCompanion::requestHomeAlbums(){
 if(m_restoring||m_homeRunning)return;m_homeRunning=true;
 const auto data=m_data;const auto path=m_path;auto written=m_written;QPointer<MusicCompanion> self(this);
 const auto epoch=data.value("historyEpoch"),libraryEpoch=data.value("libraryEpoch");
 QMetaObject::invokeMethod(m_disk,[self,data,path,written,epoch,libraryEpoch]{
  const bool saved=personal::save(path,data,*written);const auto snapshot=personal::historySnapshot(path,data,0);const auto albums=personal::homeAlbums(snapshot);const bool error=!saved||snapshot.value("historyError").toBool();
  QMetaObject::invokeMethod(QCoreApplication::instance(),[self,albums,epoch,libraryEpoch,error]{if(!self)return;self->m_homeRunning=false;
   if(epoch!=self->m_data.value("historyEpoch")||libraryEpoch!=self->m_data.value("libraryEpoch")){self->requestHomeAlbums();return;}
   self->m_homeAlbums=albums;self->m_homeHistoryError=error;emit self->homeAlbumsChanged();},Qt::QueuedConnection);
 },Qt::QueuedConnection);
}
void MusicCompanion::requestStatistics(int days,const QString &dimension){
 if(m_restoring)return;days=std::clamp(days,0,365000);if(m_statisticsDays==days&&m_statisticsDimension==dimension&&m_statisticsRevision==m_revision)return;
 if(m_statisticsDays!=days||m_statisticsDimension!=dimension){m_statisticsReport={};m_insightsReport={};}
 m_statisticsDays=days;m_statisticsDimension=dimension;m_statisticsRevision=m_revision;const auto token=++m_statisticsGeneration;
 if(m_statisticsRunning)return;m_statisticsRunning=true;emit statisticsChanged();
 const auto data=m_data;const auto path=m_path;auto written=m_written;const qint64 cutoff=days==0?0:QDateTime(QDate::currentDate().addDays(1-days),QTime(0,0),QTimeZone::systemTimeZone()).toMSecsSinceEpoch();QPointer<MusicCompanion> self(this);
 QMetaObject::invokeMethod(m_disk,[self,data,path,written,days,dimension,cutoff,token]{
  const bool saved=personal::save(path,data,*written);auto snapshot=personal::historySnapshot(path,data,cutoff);
  auto report=MusicCompanion::statisticsFor(snapshot,days,dimension);auto insights=MusicCompanion::insightsFor(snapshot,days);report["historyError"]=!saved||snapshot["historyError"].toBool();
  QMetaObject::invokeMethod(QCoreApplication::instance(),[self,report,insights,saved,token]{if(!self)return;self->m_statisticsRunning=false;
   if(token!=self->m_statisticsGeneration){self->m_statisticsRevision=~quint64(0);self->requestStatistics(self->m_statisticsDays,self->m_statisticsDimension);return;}
   self->m_statisticsReport=report;self->m_insightsReport=insights;emit self->statisticsChanged();emit self->changed();if(!saved)emit self->message("Não foi possível confirmar os dados em disco.");},Qt::QueuedConnection);
 },Qt::QueuedConnection);
}
QVariantMap MusicCompanion::storageInfo() const{
 auto bytes=[](const QString &p){return QFileInfo(p).size();};qint64 db=bytes(m_path)+bytes(m_path+"-wal")+bytes(m_path+"-shm");
 return {{"databaseBytes",db},{"lastBackupBytes",m_data["lastBackupBytes"].toDouble()},{"lastBackupAt",m_data["lastBackupAt"].toString()}};
}


void MusicCompanion::selectStoryPeriod(int days){
 if(m_storyDays==days)return;
 m_storyDays=days;
 ++m_storyRequest;
 m_stories->selectPeriod(days);
}
void MusicCompanion::analyzeStories(int days){
 if(m_restoring){m_stories->fail("Aguarde a restauração da biblioteca para resumir o repertório.");return;}
 days=std::clamp(days,0,365000);
 checkpoint();
 m_storyDays=days;
 const auto request=++m_storyRequest;
 m_stories->begin(days);
 const auto state=m_data;
 const auto path=m_path;
 const auto written=m_written;
 QPointer<MusicCompanion> self(this);
 QMetaObject::invokeMethod(m_disk,[self,state,path,written,request,days]{
  const bool saved=personal::save(path,state,*written);
  const qint64 fetchFrom=days==0?0:QDateTime(QDate::currentDate().addDays(1-2*days),QTime(0,0),QTimeZone::systemTimeZone()).toMSecsSinceEpoch();
  const auto snapshot=personal::historySnapshot(path,state,fetchFrom);
  const bool ok=saved&&!snapshot.value("historyError").toBool();
  const auto rep=ok?buildRepertoireFromSnapshot(snapshot,days):tonal::data::RepertoireReportV2{};
  QMetaObject::invokeMethod(QCoreApplication::instance(),[self,request,ok,rep]{
   if(!self||self->m_storyRequest!=request)return;
   if(ok)self->m_stories->analyzeReport(rep);
   else self->m_stories->fail("Não foi possível consultar as escutas. Tente novamente.");
  },Qt::QueuedConnection);
 },Qt::QueuedConnection);
}
