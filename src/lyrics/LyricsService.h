#pragma once

// Execução Qt do motor de letras (src/lyrics/LyricsEngine): o núcleo decide os pedidos, este
// arquivo só os executa com QNetworkAccessManager e mantém o cache privado de traduções.
// Desde a 0.25.0 nenhuma fonte usa chave: as chaves de IA/DeepL/Google Cloud da 0.24.0 são
// apagadas do cofre do Windows na primeira execução.
// Compartilhado por Tonalify (Lyrics + MusicCompanion), IndieTonal e Tonal Hub.
//
// Nada de letra ou tradução em log: só provedor, código HTTP e motivo curto.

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

// Busca: local (fora daqui) -> LRCLIB -> Unison -> NetEase -> QQ Music -> Karalyr -> KuGou/Migu/lyrics.ovh
// (fetchAlternativeLyrics), com validação de identidade e orçamento total de 8 s.
void lookup(QNetworkAccessManager *nam, QObject *context, const LyricsTrack &track, const ProviderConfig &config, Alive alive,
            std::function<void(const QString &status)> onStatus, std::function<void(const engine::LookupResult &)> onDone);

// Preferências compartilhadas entre os apps (QSettings organização/Lyrics).
QString viewMode();                 // original | bilingual | translation_only (migrado na primeira leitura)
void setViewMode(const QString &mode);
QString manualTranslationProvider(); // "" = automático
void setManualTranslationProvider(const QString &id);

// Serviços de tradução para a tela de fontes (nenhum pede chave ou conta).
QVariantList translationProviders();
void setTranslationProvider(const QString &id, bool enabled);
QVariantList lyricSourceRegistry(const ProviderConfig &config); // fontes de letra com estado real
// Cota gratuita do MyMemory que resta hoje (dia UTC) neste PC.
int myMemoryCharsLeft();
// Remove, uma vez, chaves e preferências das fontes retiradas na 0.25.0.
void purgeRemovedProviders();
// "Testar fontes": consulta cada fonte habilitada isoladamente para a faixa e cada tradutor com
// uma frase curta. Resultado: {id, label, role, status (found|not_found|error|rate_limited|off), ms, detail}.
void testSources(QNetworkAccessManager *nam, QObject *context, const LyricsTrack &track, const ProviderConfig &config,
                 std::function<void(const QVariantList &)> onDone);
QVariantMap lookupInfo(const engine::LookupResult &result); // créditos e link da fonte para a tela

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
