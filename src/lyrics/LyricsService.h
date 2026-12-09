#pragma once

// Execução Qt do motor de letras (src/lyrics/LyricsEngine): o núcleo decide os pedidos, este
// arquivo só os executa com QNetworkAccessManager, guarda chaves no cofre do Windows
// (TokenStore, "Tonal/lyrics-<provedor>") e mantém o cache privado de traduções.
// Compartilhado por Tonalify (Lyrics + MusicCompanion), IndieTonal e Tonal Hub.
//
// Nada de letra, tradução, chave ou prompt em log: só provedor, código HTTP e motivo curto.

#include "lyrics/LyricsEngine.hpp"

#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

#include <functional>
#include <memory>

class QNetworkAccessManager;
class QObject;

namespace tonal::lyrics {

struct ProviderConfig;

struct LyricsTrack {
    QString title, artist, album, isrc, releaseDate, localFile;
    QStringList artists;
    int durationMs = 0;
};

namespace service {

using Alive = std::function<bool()>;

engine::TrackIdentity identity(const LyricsTrack &track);
const engine::AliasTable &aliases();

// Busca: local (fora daqui) -> LRCLIB com validação de identidade -> fontes herdadas (fetchAlternativeLyrics).
void lookup(QNetworkAccessManager *nam, QObject *context, const LyricsTrack &track, const ProviderConfig &config, Alive alive,
            std::function<void(const QString &status)> onStatus, std::function<void(const engine::LookupResult &)> onDone);

// Preferências compartilhadas entre os apps (QSettings organização/Lyrics).
QString viewMode();                 // original | bilingual | translation_only (migrado na primeira leitura)
void setViewMode(const QString &mode);
QString manualTranslationProvider(); // "" = automático
void setManualTranslationProvider(const QString &id);

// Provedores de tradução para a tela de fontes (sem chaves: só "configurada" ou não).
QVariantList translationProviders();
void setTranslationProvider(const QString &id, bool enabled, const QString &model);
bool setTranslationKey(const QString &id, const QString &key); // false = cofre indisponível
void clearTranslationKey(const QString &id);
QVariantList lyricSourceRegistry();  // registro de fontes de letra com estado de licença

struct TranslateOptions {
    QString title, artist;
    QString sourceProviderId;  // fonte da letra (define direitos e cache)
    QString manualProvider;    // "" = automático
};
// Tradução contextual. Usa cache em memória e privado em disco quando a fonte permite.
void translate(QNetworkAccessManager *nam, QObject *context, const std::vector<engine::Line> &lines, const TranslateOptions &options,
               Alive alive, std::function<void(const QString &status)> onStatus, std::function<void(const engine::Translation &)> onDone);
void clearTranslationCache();

// Linhas de exibição para QML: {id, time, text, translation (bilíngue), only, continuation, gap, block}.
QVariantList displayRows(const std::vector<engine::Line> &lines, const engine::Translation *translation);
QVariantMap translationInfo(const engine::Translation &translation);
std::vector<engine::Line> linesFromVariant(const QVariantList &rows);
QVariantList referenceLinks(const LyricsTrack &track, const QString &lyricsLanguage);

} // namespace service
} // namespace tonal::lyrics
