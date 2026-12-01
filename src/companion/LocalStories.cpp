#include "LocalStories.h"
#include "GenreNormalizer.hpp"
#include <QDir>
#include <QFile>
#include <QMap>
#include <algorithm>
#include <cmath>

LocalStories::LocalStories(const QString &root,QObject *parent):QObject(parent),m_root(root){removeLegacyFiles();}

void LocalStories::removeLegacyFiles(){
 for(const auto &name:{"Qwen3.5-2B-Q4_K_M.gguf","qwen2.5-0.5b-instruct-q4_k_m.gguf","verified.json","download.lock","resume-v5.bin","resume-v5.bin.tmp"})QFile::remove(m_root+"/"+name);
 QDir partials(m_root);for(const auto &name:partials.entryList({"download-*.part"},QDir::Files))QFile::remove(m_root+"/"+name);
 QDir summaries(m_root+"/summaries");for(const auto &name:summaries.entryList({"*.json"},QDir::Files))QFile::remove(summaries.absoluteFilePath(name));
}

void LocalStories::clear(){
 m_summary.clear();m_sources.clear();m_items.clear();
 m_state["summary"]={};m_state["sources"]={};m_state["items"]={};
}
void LocalStories::selectPeriod(int days){
 if(m_days==days)return;
 m_days=days;
 resetSummary();
}
void LocalStories::resetSummary(){
 clear();
 m_state["busy"]=false;
 m_state["status"]="Resumo de gêneros e clima por regras locais, sem modelo.";
 emit changed();
}
void LocalStories::begin(int days){
 m_days=days;
 clear();
 m_state["busy"]=true;
 m_state["status"]="Consultando as escutas do período…";
 emit changed();
}
void LocalStories::fail(const QString &message){
 m_state["busy"]=false;
 m_state["status"]=message;
 emit changed();
}
void LocalStories::download(){m_state["status"]="Nenhum modelo ou download é necessário.";emit changed();}
void LocalStories::cancel(){if(m_state.value("busy").toBool())resetSummary();}
void LocalStories::removeModel(){removeLegacyFiles();m_state["status"]="Os pesos antigos foram removidos. Este resumo não usa modelo.";emit changed();}

void LocalStories::analyze(const QVariantList &tracks,int days){
 m_days=days;clear();m_state["busy"]=false;
 if(tracks.isEmpty()){m_state["status"]="Não há músicas ouvidas neste período.";m_state["summary"]={};m_state["sources"]={};m_state["items"]={};emit changed();return;}
 QMap<QString,double> genres;QMap<QString,int> moods;QStringList labels;int counted=0;
 for(const auto &value:tracks){const auto track=value.toMap();++counted;
  const auto parsed=tonal::data::normalizeGenreString(track.value("genre").toString().toStdString());
  const QString genre=parsed.genres.empty()?QStringLiteral("Não identificado"):QString::fromUtf8(parsed.legacyString.c_str());
  if(!parsed.genres.empty()){
   const double share=1.0/double(parsed.genres.size());
   for(const auto &g:parsed.genres)genres[QString::fromUtf8(g.label.c_str())]+=share;
  }
  QString mood="clima não identificado",bestMood;double best=0;const auto tone=track.value("tone").toMap();for(const auto &name:{"intenso","contemplativo","afetivo","festivo"}){const double score=tone.value(name).toDouble();if(score>best){best=score;bestMood=name;}}
  if(!bestMood.isEmpty()){mood=bestMood;moods[bestMood]++;}
  if(m_items.size()<8){
   m_items<<QVariantMap{{"title",track.value("title")},{"artist",track.value("artist")},{"accepted",true},{"pending",false},{"theme",genre+" • "+mood},{"meaning","Exemplo de faixa que contribuiu para a agregação do período."}};
   labels<<track.value("title").toString()+" — "+track.value("artist").toString();
  }
 }
 m_sources=labels.join(" • ");
 auto topD=[](QMap<QString,double> counts){QList<QPair<QString,double>> rows;for(auto it=counts.begin();it!=counts.end();++it)rows.append({it.key(),it.value()});std::sort(rows.begin(),rows.end(),[](const auto &a,const auto &b){return a.second>b.second;});QStringList names;for(int i=0;i<std::min(2,int(rows.size()));++i)names<<rows[i].first;return names.join(" e ");};
 auto topI=[](QMap<QString,int> counts){QList<QPair<QString,int>> rows;for(auto it=counts.begin();it!=counts.end();++it)rows.append({it.key(),it.value()});std::sort(rows.begin(),rows.end(),[](const auto &a,const auto &b){return a.second>b.second;});QStringList names;for(int i=0;i<std::min(2,int(rows.size()));++i)names<<rows[i].first;return names.join(" e ");};
 const QString topGenres=topD(genres),topMoods=topI(moods);
 m_summary="Neste período, os gêneros mais presentes são "+(topGenres.isEmpty()?"ainda não identificados":topGenres)+".";
 if(!topMoods.isEmpty())m_summary+=" As pistas de clima mais frequentes são "+topMoods+".";else m_summary+=" Ainda não há pistas de clima suficientes nestas faixas.";
 m_summary+=QString(" Agregação de %1 %2 do período, sem modelo de IA.").arg(counted).arg(counted==1?"faixa":"faixas");
 m_state["summary"]=m_summary;m_state["sources"]=m_sources;m_state["items"]=m_items;m_state["status"]=QString("Resumo local do período inteiro • %1 %2 • sem download ou inferência.").arg(counted).arg(counted==1?"faixa":"faixas");m_state["modelBytes"]=0;m_state["legacyBytes"]=0;m_state["cacheBytes"]=0;m_state["engine"]="RepertoireReportV2 • regras locais";emit changed();
}

void LocalStories::analyzeReport(const tonal::data::RepertoireReportV2 &report){
 m_days=report.days;clear();m_state["busy"]=false;
 if(report.distinctTracks==0){
  m_state["status"]="Não há músicas ouvidas neste período.";
  m_state["summary"]={};m_state["sources"]={};m_state["items"]={};
  emit changed();
  return;
 }
 QStringList labels;
 for(const auto &ex:report.examples){
  const QString title=QString::fromUtf8(ex.title.c_str()),artist=QString::fromUtf8(ex.artist.c_str());
  const QString g=QString::fromUtf8(ex.genreLabel.c_str());
  const QString th=ex.dominantTheme.empty()?g:g+" • "+QString::fromUtf8(ex.dominantTheme.c_str());
  m_items<<QVariantMap{{"title",title},{"artist",artist},{"accepted",true},{"pending",false},{"theme",th},{"meaning","Exemplo de faixa que mais contribuiu no período (agregação total de todas as escutas)."}};
  labels<<title+" — "+artist;
 }
 m_sources=labels.join(" • ");
 m_summary=QString::fromUtf8(report.summaryText.c_str());
 m_state["headline"]=QString::fromUtf8(report.headline.c_str());
 m_state["methodology"]=QString::fromUtf8(report.methodologyNote.c_str());
 m_state["summary"]=m_summary;m_state["sources"]=m_sources;m_state["items"]=m_items;
 m_state["distinctTracks"]=report.distinctTracks;
 m_state["lyricCoverage"]=report.lyricsAnalyzedTracks;
 m_state["status"]=QString("Repertório integral • %1 %2 • %3/%1 letras analisadas • sem IA externa.")
  .arg(report.distinctTracks).arg(report.distinctTracks==1?"música":"músicas").arg(report.lyricsAnalyzedTracks);
 m_state["modelBytes"]=0;m_state["legacyBytes"]=0;m_state["cacheBytes"]=0;
 m_state["engine"]="RepertoireReportV2 • agregação integral local";
 emit changed();
}
