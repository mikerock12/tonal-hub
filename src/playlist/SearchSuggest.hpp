#pragma once
#include "playlist/TextPlaylistCore.hpp"

#include <map>
#include <optional>
#include <string>
#include <vector>

// 0.28.0: sugestões ao digitar em "Corrigir busca". Primeiro o que a lista já carregou (zero consultas); o Spotify só
// entra quando falta resultado, com espera, tetos e nunca durante um bloqueio. Núcleo portátil: sem rede, JVM, Qt ou
// relógio próprio (o tempo vem por parâmetro). Ver docs/TEXT_SEARCH_IDENTITY_AUTOCOMPLETE_0280.md.
namespace tonal::playlist::suggest {

inline constexpr int kDebounceMs = 400;       // depois da última tecla
inline constexpr int kFieldRequests = 4;      // consultas ao Spotify por abertura da janela de edição
inline constexpr int kSessionRequests = 40;   // por lista em revisão
inline constexpr int kEnoughLocal = 3;        // com três sugestões locais, não consulta
inline constexpr int kRemoteLimit = 5;        // resultados por consulta
inline constexpr int kVisible = 8;            // sugestões mostradas
inline constexpr std::size_t kMaxItems = 6000;
inline constexpr std::size_t kMaxCached = 100;
inline constexpr long long kCacheMs = 10 * 60 * 1000, kEmptyCacheMs = 60 * 1000;

enum class Kind { Track, Artist };

struct Item {
    std::string uri, title, album, albumType, year;
    std::vector<std::string> artists, artistIds;
    int playable = -1;     // -1 desconhecido, 0 indisponível, 1 disponível
    std::string asked;     // referência da lista que trouxe esta gravação ("HANABIE. Perfect Matcha Day"): também é pesquisável
};
struct ArtistItem { std::string id, name, asked; };

struct Suggestion {
    int index = -1;               // em Session::item() ou Session::artist()
    int editions = 0;             // outras edições da mesma gravação, reunidas nesta linha
    bool otherArtist = false;     // artista principal diferente do pedido e do perfil fixado
    bool otherVersion = false;    // ao vivo, remix, acústica... quando o pedido é de estúdio
    bool unavailable = false;
};

// Letras sem espaços: 2 para japonês, chinês e coreano, 3 para os demais.
int minCharsFor(const std::string &query);
int letters(const std::string &query);

enum class Verdict { Fetch, NotTyped, TooShort, Waiting, EnoughLocal, Repeated, Busy, Blocked, FieldLimit, SessionLimit };
struct RemoteState {
    std::string query, lastRemote;     // já normalizadas
    long long sinceTypingMs = 0;
    int localCount = 0, fieldRequests = 0, sessionRequests = 0;
    bool typed = false, asked = false, inFlight = false, blocked = false, covered = false;   // asked: botão "Buscar no Spotify"
};
Verdict shouldFetchRemote(const RemoteState &);
std::string message(Verdict, int shown);   // linha de estado sob o campo
std::string note(const Suggestion &);      // "Outro artista · Outra versão · mais 2 edições"
std::string caution(const Suggestion &);   // pergunta antes de aplicar; vazia quando é a gravação pedida

struct Ticket { long long id = 0; std::string query; Kind kind = Kind::Track; };

// Uma por lista em revisão. As duas plataformas usam a mesma sessão; elas só desenham, marcam o tempo e fazem a consulta.
class Session {
public:
    void add(Item);
    void addArtist(ArtistItem);
    void setEpoch(int epoch);                 // troca de conta: resultados anteriores deixam de valer
    std::size_t size() const { return items_.size(); }
    const Item &item(int i) const { return items_.at(std::size_t(i)); }
    const ArtistItem &artist(int i) const { return artists_.at(std::size_t(i)); }

    void open(const Song &row, const std::string &preferredId = {});   // abre a janela: nenhuma consulta até digitar
    void close();
    void type(Kind, const std::string &text, long long nowMs);         // cada tecla: atualiza as sugestões locais
    void useArtist(const ArtistItem &, const std::string &title);      // artista escolhido: volta às músicas dele, sem consulta
    void ask(long long nowMs);                                         // botão "Buscar no Spotify"
    const std::vector<Suggestion> &suggestions() const { return shown_; }
    Kind kind() const { return kind_; }

    Verdict verdict(long long nowMs, bool blocked) const;
    long long waitMs(long long nowMs) const;                           // quanto falta para reavaliar; 0 = agora
    std::optional<Ticket> begin(long long nowMs, bool blocked);        // Fetch: devolve o que consultar
    void sent();                                                       // o pedido saiu mesmo para a rede
    bool accept(long long ticket, const std::vector<Item> &, const std::vector<ArtistItem> &, long long nowMs);   // false = resposta atrasada
    void fail(long long ticket);
    std::string status(long long nowMs, bool blocked) const;

    void selected(bool fromSpotify);
    int remoteRequests() const { return sessionRequests_; }
    int selections() const { return selections_; }
    int localHits() const { return localHits_; }
    bool fromSpotify(const std::string &uri) const { return remote_.count(uri) != 0; }

private:
    struct Cached { long long until = 0, used = 0; int count = 0; };
    void refresh();
    bool covered(long long nowMs) const;
    // A busca de música leva o artista da linha junto: o mesmo texto com outro artista é outra consulta.
    std::string key(const std::string &query) const { return kind_ == Kind::Track ? "t|" + normalize(row_.artist) + "|" + query : "a|" + query; }

    struct Entry { std::string title, artist, primary, asked, album, core; Version version = Version::Studio; bool analysed = false; };
    void analyse(std::size_t i);
    bool sameAsRow(const Entry &, const Item &);
    std::vector<Item> items_;
    std::vector<Entry> entries_;               // formas normalizadas, na mesma ordem
    std::vector<ArtistItem> artists_;
    std::vector<Entry> artistEntries_;
    std::map<std::string, int> byUri_, byArtist_;
    std::map<std::string, bool> remote_;       // trazidas por uma consulta de sugestão
    std::map<std::string, bool> same_;         // artista da gravação x artista da linha aberta
    std::map<std::string, Cached> cache_;
    std::vector<Suggestion> shown_;
    Song row_;
    std::string preferredId_, text_, query_, lastRemote_;
    Kind kind_ = Kind::Track;
    long long typedAt_ = 0, ticket_ = 0, inFlight_ = 0, flying_ = 0, stale_ = 0;   // inFlight_: ainda interessa à tela; flying_: ainda na rede
    int epoch_ = 0, fieldRequests_ = 0, sessionRequests_ = 0, selections_ = 0, localHits_ = 0;
    bool open_ = false, typed_ = false, asked_ = false;
};
}
