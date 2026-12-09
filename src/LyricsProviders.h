#pragma once
// Fontes alternativas de letras (além do LRCLIB principal):
//  0. Arquivo local (.lrc / .txt ao lado da faixa local)
//  1. LRCLIB (principal)
//  2. NetEase Cloud Music (LRC sincronizada)
//  3. KuGou (LRC sincronizada, base64 UTF-8)
//  4. QQ Music (LRC sincronizada, Referer y.qq.com)
//  5. Migu Music (LRC sincronizada via lyricUrl)
//  6. lyrics.ovh (texto simples)
//
// Nunca registra texto de letras em log. Todas as alternativas HTTPS vêm
// ligadas por padrão e podem ser ativadas/desativadas individualmente.
// Desde a 0.25.0 NetEase e QQ Music são consultados pelo motor compartilhado
// (src/lyrics), com validação de identidade; a cascata daqui cobre KuGou, Migu e lyrics.ovh.

#include <QByteArray>
#include <QJsonDocument>
#include <QList>
#include <QNetworkRequest>
#include <QString>
#include <QStringList>
#include <QVariantMap>
#include <functional>

class QNetworkAccessManager;

namespace tonal::lyrics {

struct Query {
  QString title;
  QString artist;
  QString album;
  int durationMs = 0;
  QString localFile; // caminho local (opcional, para sidecar .lrc/.txt)
};

struct ProviderConfig {
  bool localSidecar = true;
  bool lrclib = true;
  bool unison = true;  // 0.25.0: Unison (Better Lyrics), motor compartilhado
  bool karalyr = true; // 0.25.0: Karalyr, motor compartilhado
  bool netease = true;
  bool kugou = true;
  bool qqmusic = true;
  bool migu = true;
  bool lyricsovh = true;

  static ProviderConfig load();
  void save() const;
  QVariantMap toVariantMap() const;
  static ProviderConfig fromVariantMap(const QVariantMap &m);
};

struct LyricMatch {
  bool found = false;
  bool instrumental = false;
  bool synced = false;
  QString providerId;    // "local", "lrclib", "netease", "kugou", "qqmusic", "migu", "lyricsovh"
  QString providerLabel; // ex.: "NetEase", "KuGou", "QQ Music", "Migu", "lyrics.ovh"
  QString syncedLyrics;
  QString plainLyrics;
};

constexpr qint64 kMaxBodyBytes = 256 * 1024;
constexpr int kRequestTimeoutMs = 7000;

// Helpers puros (testáveis offline em LyricsProvidersChecks):
QString cleanTrackName(QString name);
QString normalizeKey(QString text);
bool artistMatches(const QString &wanted, const QString &candidate);
bool titleMatches(const QString &wanted, const QString &candidate);
bool hasUsableLyrics(const QString &text);
QString unescapeHtmlEntities(QString text);

// 0. Sidecar local (.lrc / .txt ao lado de localFile)
LyricMatch tryLocalSidecar(const QString &localFilePath);

// Parsers de seleção/extração para cada uma das 5 fontes alternativas:
QString pickNetEaseSongId(const QByteArray &searchJson, const Query &q);
LyricMatch parseNetEaseLyric(const QByteArray &lyricJson);

struct KuGouCandidate {
  QString id;
  QString accessKey;
};
KuGouCandidate pickKuGouCandidate(const QByteArray &searchJson, const Query &q);
LyricMatch parseKuGouDownload(const QByteArray &downloadJson);

QString pickQqMusicSongMid(const QByteArray &searchJson, const Query &q);
LyricMatch parseQqMusicLyric(const QByteArray &lyricJson);

QString pickMiguLyricUrl(const QByteArray &searchJson, const Query &q);
LyricMatch parseMiguLyric(const QByteArray &lrcBytes);

LyricMatch parseLyricsOvh(const QByteArray &jsonBytes);

// Execução assíncrona em cascata das 5 fontes alternativas (chamada após LRCLIB
// retornar 404/vazio ou erro definitivo). Cancelável via callback `alive()`.
using StatusFn = std::function<void(const QString &statusText)>;
using DoneFn = std::function<void(const LyricMatch &match, bool hadNetworkError)>;
using AliveFn = std::function<bool()>;

void fetchAlternativeLyrics(QNetworkAccessManager *nam,
                            const Query &query,
                            const ProviderConfig &config,
                            AliveFn alive,
                            StatusFn onStatus,
                            DoneFn onDone);

} // namespace tonal::lyrics
