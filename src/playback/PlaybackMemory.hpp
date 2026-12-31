#pragma once

// Núcleo portátil da memória de reprodução (Windows e Android, Tonalify e IndieTonal).
// Sem dependência de Qt ou Android: valida, limita, sanitiza (nunca grava tokens/senhas),
// serializa/lê JSON compacto e calcula o plano de retomada exato (faixa, posição,
// playlist/álbum/contexto e fila em execução).

#include "playback/QueueLimit.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace tonal::playback {

inline constexpr int kPlaybackMemorySchemaVersion = 1;
inline constexpr std::size_t kPlaybackMemoryMaxBytes = 2 * 1024 * 1024;
inline constexpr std::size_t kPlaybackMemoryMaxTextBytes = 512;
inline constexpr std::size_t kPlaybackMemoryMaxUrlBytes = 1024;
inline constexpr std::size_t kPlaybackMemoryMaxCredits = 16;
inline constexpr int kPlaybackMemoryMaxPositionMs = 24 * 60 * 60 * 1000;

struct ArtistCredit {
    std::string name;
    std::string id;
    std::string uri;
};

struct MemoryTrack {
    std::string provider;
    std::string uri;
    std::string id;
    std::string title;
    std::string artist;
    std::vector<ArtistCredit> artistCredits;
    std::string album;
    std::string albumId;
    std::string albumUri;
    std::string coverUrl;
    std::string coverUrlLarge;
    std::string genre;
    std::string localFile;
    std::string stream;
    std::string server;
    std::string account;
    int durationMs = 0;
    int year = 0;
    bool playable = true;
    bool mixExternal = false;
    std::int64_t queueAdded = 0;
    int contextIndex = -1;

    bool validForMode(std::string_view mode) const;
    bool matchesIdentity(const MemoryTrack &other, std::string_view mode) const;
};

struct PlaybackSnapshot {
    int schemaVersion = kPlaybackMemorySchemaVersion;
    std::string app;           // "tonalify" | "indie"
    std::string mode;          // "spotify" | "local" | "indie"
    std::int64_t savedAtMs = 0;
    std::string contextUri;    // spotify:playlist:..., spotify:album:..., etc.
    std::string contextType;   // "album" | "playlist" | "liked" | "artist" | "queue" | "local" | "show" | ""
    std::string contextTitle;  // nome visível da playlist/álbum/show
    int positionMs = 0;
    int queueIndex = 0;
    bool queueOrdered = false; // true: fila editada/mix/pessoal/ordenada; false: contexto Spotify intacto
    bool shuffle = false;
    std::string repeatMode = "off"; // "off" | "context" | "track"
    bool mixRandom = false;
    bool mixDiscovery = false;
    MemoryTrack current;
    std::vector<MemoryTrack> queue; // até kQueueMaxEntries (500), inclui current em queueIndex

    bool valid() const;
};

struct ResumePlan {
    enum class Kind {
        None,
        Context,
        Queue,
        SingleTrack,
        LocalFile,
        IndieStream,
    };

    Kind kind = Kind::None;
    std::string contextUri;
    std::string trackUri;
    std::string localFile;
    int positionMs = 0;
    int offsetIndex = 0;
    bool useOffsetIndex = false;
    bool shuffle = false;
    std::string repeatMode = "off";
    std::vector<std::string> uris;
};

bool isSpotifyTrackUri(std::string_view uri);
bool isSpotifyPlayableUri(std::string_view uri);
bool isSpotifyContextUri(std::string_view uri);
std::string canonicalContextUri(std::string_view uri);
std::string inferContextType(std::string_view contextUri, std::string_view mode,
                             std::string_view existingType = {});
std::string sanitizeRemoteUrl(std::string_view url, bool allowStreamQuery);

PlaybackSnapshot sanitizePlaybackMemory(const PlaybackSnapshot &in);
std::string serializePlaybackMemory(const PlaybackSnapshot &in);
std::optional<PlaybackSnapshot> parsePlaybackMemory(std::string_view json);

ResumePlan buildResumePlan(const PlaybackSnapshot &snapshot);
std::string androidRestoreCommand(const PlaybackSnapshot &snapshot);

// Enquanto a retomada restaurada está pendente e nada toca ativamente no Spotify,
// respostas 204 ou pausadas antigas não podem apagar a memória restaurada na tela.
bool shouldPreserveRestoredState(bool restoredPending, bool remotePlaying);

// 0.23.1: a fila que este aparelho já aceitou (memória de reprodução ou edição
// confirmada) continua editável. Uma janela do Spotify que não prova a ordem
// inteira só bloqueia a edição quando não há essa fila (trava da 0.16.0).
bool spotifyWindowBlocksEditing(bool deviceQueueKnown, bool windowPartial);

// 0.29.0: posição da ocorrência mais próxima do cursor (a de frente vence o empate).
// Anterior, volta ao começo e faixas repetidas encontram o lugar certo; -1 se não houver.
int nearestOccurrence(const std::vector<MemoryTrack> &queue, int cursor, const MemoryTrack &track,
                      std::string_view mode);

// De onde vem a fila de uma gravação.
enum class QueueOrigin {
    Unknown,  // só a música atual é conhecida (tela reaberta, música de convidado)
    Known,    // seleção ou edição feita neste aparelho: grava como está
    Advance,  // serviço em segundo plano: mudou só a faixa ou a posição
};

// 0.29.0: a fila salva só é trocada por outra fila conhecida. Se a gravação nova traz
// apenas a música atual, a fila salva continua e o cursor vai até ela; uma música que não
// estava na fila entra logo depois da última. Outro contexto do Spotify substitui a memória.
PlaybackSnapshot mergePlaybackMemory(const std::optional<PlaybackSnapshot> &saved,
                                     const PlaybackSnapshot &fresh, QueueOrigin origin);

}  // namespace tonal::playback
