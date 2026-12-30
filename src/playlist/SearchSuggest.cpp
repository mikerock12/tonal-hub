#include "playlist/SearchSuggest.hpp"

#include <algorithm>
#include <sstream>

namespace tonal::playlist::suggest {
namespace {
std::vector<std::string> words(const std::string &normalized) {
    std::vector<std::string> out;
    std::istringstream in(normalized);
    std::string w;
    while (in >> w)
        out.push_back(w);
    return out;
}
bool wide(char32_t cp) {
    return (cp >= 0x3040 && cp <= 0x9fff) || (cp >= 0xac00 && cp <= 0xd7a3) || (cp >= 0xff66 && cp <= 0xff9f);
}
template <class F> void eachLetter(const std::string &s, F f) {
    for (std::size_t i = 0; i < s.size();) {
        const auto c = static_cast<unsigned char>(s[i++]);
        const int extra = c >= 0xf0 ? 3 : c >= 0xe0 ? 2 : c >= 0xc0 ? 1 : 0;
        char32_t cp = extra ? char32_t(c & ((1 << (6 - extra)) - 1)) : char32_t(c);
        for (int n = 0; n < extra && i < s.size(); ++n)
            cp = (cp << 6) | (static_cast<unsigned char>(s[i++]) & 63);
        f(cp);
    }
}
bool hasWide(const std::string &s) {
    bool found = false;
    eachLetter(s, [&](char32_t cp) { found |= wide(cp); });
    return found;
}
// Início de palavra; em japonês, chinês e coreano não há espaços, então vale qualquer trecho.
bool matches(const std::string &haystack, const std::string &token) {
    if (token.empty())
        return false;
    if (hasWide(token))
        return haystack.find(token) != std::string::npos;
    for (std::size_t at = 0; (at = haystack.find(token, at)) != std::string::npos; ++at)
        if (at == 0 || haystack[at - 1] == ' ')
            return true;
    return false;
}
int yearOf(const std::string &date) {
    return date.size() >= 4 && std::all_of(date.begin(), date.begin() + 4, [](unsigned char c) { return c >= '0' && c <= '9'; }) ? std::stoi(date.substr(0, 4)) : 0;
}
std::string joined(const std::vector<std::string> &names) {
    std::string out;
    for (const auto &n : names)
        out += (out.empty() ? "" : " ") + n;
    return out;
}
} // namespace

int letters(const std::string &query) {
    int count = 0;
    eachLetter(normalize(query), [&](char32_t cp) { count += cp != U' '; });
    return count;
}
int minCharsFor(const std::string &query) { return hasWide(query) ? 2 : 3; }

Verdict shouldFetchRemote(const RemoteState &s) {
    if (!s.typed && !s.asked)
        return Verdict::NotTyped;
    if (letters(s.query) < minCharsFor(s.query))
        return Verdict::TooShort;
    if (!s.asked && s.localCount >= kEnoughLocal)
        return Verdict::EnoughLocal;
    if (s.blocked)
        return Verdict::Blocked;
    if (s.query == s.lastRemote || s.covered)
        return Verdict::Repeated;
    if (s.fieldRequests >= kFieldRequests)
        return Verdict::FieldLimit;
    if (s.sessionRequests >= kSessionRequests)
        return Verdict::SessionLimit;
    if (s.inFlight)
        return Verdict::Busy;
    if (!s.asked && s.sinceTypingMs < kDebounceMs)
        return Verdict::Waiting;
    return Verdict::Fetch;
}

std::string message(Verdict v, int shown) {
    switch (v) {
    case Verdict::TooShort: return shown ? "Sugestões do que já foi carregado" : "Digite pelo menos 3 letras para buscar sugestões";
    case Verdict::Waiting:
    case Verdict::Busy:
    case Verdict::Fetch: return "Buscando no Spotify…";
    case Verdict::Blocked: return "Spotify em pausa por limite: só sugestões já carregadas";
    case Verdict::FieldLimit: return "Limite de consultas desta correção atingido: só sugestões já carregadas";
    case Verdict::SessionLimit: return "Limite de consultas de sugestões desta lista atingido: só sugestões já carregadas";
    case Verdict::Repeated: return shown ? "Resultados do Spotify e do que já foi carregado" : "Nada encontrado para esse texto";
    default: return shown ? "Sugestões do que já foi carregado, sem consultar o Spotify" : "";
    }
}

std::string note(const Suggestion &s) {
    std::string out;
    const auto part = [&](const std::string &text) { out += (out.empty() ? "" : " · ") + text; };
    if (s.unavailable)
        part("Indisponível na sua região");
    if (s.otherArtist)
        part("Outro artista");
    if (s.otherVersion)
        part("Outra versão");
    if (s.editions)
        part("mais " + std::to_string(s.editions) + (s.editions == 1 ? " edição" : " edições"));
    return out;
}
std::string caution(const Suggestion &s) {
    if (s.unavailable)
        return "O Spotify não libera esta gravação para a região da sua conta: ela pode não tocar.";
    if (s.otherArtist)
        return s.otherVersion ? "Esta gravação é de outro artista e em outra versão." : "Esta gravação é de outro artista.";
    return s.otherVersion ? "Esta é outra versão (ao vivo, acústica, remix ou alternativa)." : "";
}

void Session::add(Item item) {
    if (item.uri.empty() || item.title.empty())
        return;
    const auto asked = normalize(item.asked);
    if (const auto found = byUri_.find(item.uri); found != byUri_.end()) {
        auto &old = items_[std::size_t(found->second)];
        auto &entry = entries_[std::size_t(found->second)];
        if (old.album.empty()) {
            old.album = item.album;
            old.albumType = item.albumType;
            entry.album = normalize(item.album);
            entry.analysed = false;
        }
        if (old.year.empty())
            old.year = item.year;
        if (old.playable < 0)
            old.playable = item.playable;
        if (old.artistIds.empty()) {
            old.artists = item.artists;
            old.artistIds = item.artistIds;
            entry.artist = normalize(joined(old.artists));
            entry.primary = old.artists.empty() ? std::string() : normalize(old.artists.front());
        }
        if (!asked.empty() && entry.asked.size() < 400 && entry.asked.find(asked) == std::string::npos)
            entry.asked += (entry.asked.empty() ? "" : " ") + asked;
        return;
    }
    if (items_.size() >= kMaxItems)
        return;
    for (std::size_t i = 0; i < item.artists.size() && i < item.artistIds.size() && item.artists.size() == item.artistIds.size(); ++i)
        addArtist({item.artistIds[i], item.artists[i], {}});
    byUri_[item.uri] = int(items_.size());
    Entry entry;
    entry.title = normalize(item.title);
    entry.artist = normalize(joined(item.artists));
    entry.primary = item.artists.empty() ? std::string() : normalize(item.artists.front());
    entry.asked = asked;
    entry.album = normalize(item.album);
    entries_.push_back(std::move(entry));
    items_.push_back(std::move(item));
}
// Núcleo do título e versão, só para as poucas gravações que podem aparecer: esta parte é cara para milhares de itens.
void Session::analyse(std::size_t i) {
    auto &e = entries_[i];
    if (e.analysed)
        return;
    const auto &item = items_[i];
    const auto t = title(item.title);
    // A decisão da busca já conhece a versão pelo título e pelo álbum: reaproveita em vez de repetir a regra.
    Candidate c;
    c.uri = item.uri;
    c.title = item.title;
    c.album = item.album;
    c.artists = {item.artists.empty() ? std::string("?") : item.artists.front()};
    const auto d = decide({c.artists.front(), t.core, {}}, {c});
    e.version = t.version == Version::Studio && d.match == Match::Alternate ? Version::Alternate : t.version;
    e.core = t.core;
    e.analysed = true;
}
bool Session::sameAsRow(const Entry &e, const Item &item) {
    if (item.artists.empty())
        return false;
    const auto [found, fresh] = same_.emplace(e.primary, false);
    if (fresh)
        found->second = sameArtist(row_.artist, item.artists.front());
    return found->second;
}

void Session::addArtist(ArtistItem artist) {
    if (artist.id.empty() || artist.name.empty())
        return;
    const auto asked = normalize(artist.asked);
    if (const auto found = byArtist_.find(artist.id); found != byArtist_.end()) {
        auto &entry = artistEntries_[std::size_t(found->second)];
        if (!asked.empty() && entry.asked.size() < 400 && entry.asked.find(asked) == std::string::npos)
            entry.asked += (entry.asked.empty() ? "" : " ") + asked;
        return;
    }
    if (artists_.size() >= kMaxItems)
        return;
    byArtist_[artist.id] = int(artists_.size());
    Entry entry;
    entry.title = normalize(artist.name);
    entry.asked = asked;
    artistEntries_.push_back(std::move(entry));
    artists_.push_back(std::move(artist));
}

void Session::setEpoch(int epoch) {
    if (epoch == epoch_)
        return;
    epoch_ = epoch;
    items_.clear();
    entries_.clear();
    artists_.clear();
    artistEntries_.clear();
    byUri_.clear();
    byArtist_.clear();
    remote_.clear();
    cache_.clear();
    shown_.clear();
    inFlight_ = flying_ = 0;
    stale_ = ticket_;
}

void Session::open(const Song &row, const std::string &preferredId) {
    row_ = row;
    preferredId_ = preferredId;
    open_ = true;
    same_.clear();
    typed_ = asked_ = false;
    inFlight_ = 0;
    fieldRequests_ = 0;
    lastRemote_.clear();
    kind_ = Kind::Track;
    text_ = row.title;
    query_ = normalize(text_);
    refresh();
}
void Session::close() {
    open_ = typed_ = asked_ = false;
    inFlight_ = 0;   // uma resposta que chegar agora é descartada
    shown_.clear();
}
void Session::type(Kind kind, const std::string &text, long long nowMs) {
    if (!open_)
        return;
    const auto query = normalize(text);
    if (kind == kind_ && query == query_ && text == text_)
        return;   // preenchimento do campo pelo próprio app
    if (kind == Kind::Artist) {   // o artista corrigido passa a valer para as sugestões de música
        row_.artist = text;
        same_.clear();
    }
    kind_ = kind;
    text_ = text;
    query_ = query;
    typed_ = true;
    asked_ = false;
    typedAt_ = nowMs;
    inFlight_ = 0;
    refresh();
}
void Session::useArtist(const ArtistItem &artist, const std::string &title) {
    if (!open_)
        return;
    row_.artist = artist.name;
    preferredId_ = artist.id;
    same_.clear();
    kind_ = Kind::Track;
    text_ = title;
    query_ = normalize(title);
    typed_ = asked_ = false;
    inFlight_ = 0;
    refresh();
}
void Session::ask(long long nowMs) {
    if (!open_)
        return;
    asked_ = true;
    typedAt_ = nowMs;
}

void Session::refresh() {
    shown_.clear();
    const auto tokens = words(query_);
    if (tokens.empty())
        return;
    struct Hit { double score; int index; std::string group; };
    std::vector<Hit> hits;
    if (kind_ == Kind::Artist) {
        for (std::size_t i = 0; i < artists_.size(); ++i) {
            const auto &e = artistEntries_[i];
            if (!std::all_of(tokens.begin(), tokens.end(), [&](const std::string &t) { return matches(e.title, t) || matches(e.asked, t); }))
                continue;
            hits.push_back({(e.title == query_ ? 40. : e.title.starts_with(query_) ? 30. : matches(e.title, tokens.front()) ? 20. : 10.) + (artists_[i].id == preferredId_ ? 50 : 0), int(i), {}});
        }
        std::stable_sort(hits.begin(), hits.end(), [](const Hit &a, const Hit &b) { return a.score > b.score; });
        for (std::size_t i = 0; i < hits.size() && int(i) < kVisible; ++i)
            shown_.push_back({hits[i].index, 0, false, false, false});
        return;
    }
    const auto rowArtist = normalize(row_.artist);
    for (std::size_t i = 0; i < items_.size(); ++i) {
        const auto &e = entries_[i];
        const auto &item = items_[i];
        // Todas as palavras digitadas, em qualquer ordem, no título, artista, álbum ou na referência que trouxe a gravação.
        bool every = true, inTitle = true;
        for (const auto &t : tokens) {
            const bool here = matches(e.title, t);
            inTitle &= here;
            every &= here || matches(e.artist, t) || matches(e.asked, t) || matches(e.album, t);
        }
        if (!every)
            continue;
        const bool pinned = !preferredId_.empty() && !item.artistIds.empty() && item.artistIds.front() == preferredId_;
        double score = e.title == query_ ? 60 : e.title.starts_with(query_) ? 45 : inTitle ? 30 : 15;
        score += (pinned ? 25 : !rowArtist.empty() && e.primary == rowArtist ? 20 : 0) + (item.playable == 0 ? -20 : 0) + (item.albumType == "compilation" ? -2 : 0);
        const int year = yearOf(item.year);
        score += year > 1900 && year < 2100 ? (2100 - year) * .01 : 0;
        hits.push_back({score, int(i), {}});
    }
    const auto best = [](const Hit &a, const Hit &b) { return a.score > b.score; };
    std::stable_sort(hits.begin(), hits.end(), best);
    if (hits.size() > 60)
        hits.resize(60);
    const auto wanted = title(row_.title).version;
    std::vector<Suggestion> all;
    for (auto &h : hits) {
        analyse(std::size_t(h.index));
        const auto &e = entries_[std::size_t(h.index)];
        const auto &item = items_[std::size_t(h.index)];
        Suggestion s;
        s.index = h.index;
        const bool pinned = !preferredId_.empty() && !item.artistIds.empty() && item.artistIds.front() == preferredId_;
        s.otherArtist = !row_.artist.empty() && !pinned && !sameAsRow(e, item);
        s.otherVersion = wanted == Version::Studio && e.version != Version::Studio;
        s.unavailable = item.playable == 0;
        h.score += (s.otherVersion ? -12 : 0) + (e.title != query_ && e.core == query_ ? 10 : 0) + (!s.otherArtist && !pinned && e.primary != rowArtist ? 20 : 0);
        h.group = (item.artistIds.empty() ? e.artist : item.artistIds.front()) + "|" + e.core + "|" + std::to_string(int(e.version)) + (s.unavailable ? "|x" : "");
        h.index = int(all.size());
        all.push_back(s);
    }
    std::stable_sort(hits.begin(), hits.end(), best);
    std::map<std::string, std::size_t> groups;
    for (const auto &h : hits) {
        if (const auto found = groups.find(h.group); found != groups.end()) {
            if (found->second < shown_.size())
                ++shown_[found->second].editions;
            continue;
        }
        groups.emplace(h.group, shown_.size() < std::size_t(kVisible) ? shown_.size() : std::size_t(-1));
        if (int(shown_.size()) < kVisible)
            shown_.push_back(all[std::size_t(h.index)]);
    }
}

// Mesma consulta ainda válida, ou uma mais curta que coube inteira na resposta: o que ela traria já está no índice.
bool Session::covered(long long nowMs) const {
    for (const auto &[k, c] : cache_)
        if (c.until > nowMs && (k == key(query_) || (c.count < kRemoteLimit && c.count > 0 && key(query_).starts_with(k))))
            return true;
    return false;
}
Verdict Session::verdict(long long nowMs, bool blocked) const {
    RemoteState s;
    s.query = query_;
    s.lastRemote = lastRemote_ == key(query_) ? query_ : std::string();
    s.sinceTypingMs = nowMs - typedAt_;
    s.localCount = int(shown_.size());
    s.fieldRequests = fieldRequests_;
    s.sessionRequests = sessionRequests_;
    s.typed = open_ && typed_;
    s.asked = open_ && asked_;
    s.inFlight = flying_ != 0;
    s.blocked = blocked;
    s.covered = covered(nowMs);
    return shouldFetchRemote(s);
}
long long Session::waitMs(long long nowMs) const { return std::clamp<long long>(typedAt_ + kDebounceMs - nowMs, 0, kDebounceMs); }
std::optional<Ticket> Session::begin(long long nowMs, bool blocked) {
    if (verdict(nowMs, blocked) != Verdict::Fetch)
        return std::nullopt;
    inFlight_ = flying_ = ++ticket_;
    lastRemote_ = key(query_);
    ++fieldRequests_;
    Ticket out{inFlight_, text_, kind_};
    const auto artist = words(normalize(row_.artist));
    if (kind_ == Kind::Track && !std::all_of(artist.begin(), artist.end(), [&](const std::string &t) { return matches(query_, t); }))
        out.query += " " + row_.artist;   // texto simples: sem campos estritos, que falham com "&" e "?"
    return out;
}
void Session::sent() { ++sessionRequests_; }
bool Session::accept(long long ticket, const std::vector<Item> &items, const std::vector<ArtistItem> &artists, long long nowMs) {
    if (ticket == flying_)
        flying_ = 0;
    if (ticket <= stale_)
        return false;   // outra conta
    for (const auto &i : items) {
        if (!byUri_.count(i.uri))
            remote_[i.uri] = true;
        add(i);
    }
    for (const auto &a : artists)
        addArtist(a);
    if (ticket != inFlight_ || !inFlight_)
        return false;   // texto mudou ou a janela fechou: fica no índice, mas não mexe na tela
    inFlight_ = 0;
    asked_ = false;
    const int count = int(kind_ == Kind::Track ? items.size() : artists.size());
    if (cache_.size() >= kMaxCached)
        cache_.erase(std::min_element(cache_.begin(), cache_.end(), [](const auto &a, const auto &b) { return a.second.used < b.second.used; }));
    cache_[lastRemote_] = {nowMs + (count ? kCacheMs : kEmptyCacheMs), nowMs, count};
    refresh();
    return true;
}
void Session::fail(long long ticket) {
    if (ticket == flying_)
        flying_ = 0;
    if (ticket != inFlight_)
        return;
    inFlight_ = 0;
    asked_ = false;
}
std::string Session::status(long long nowMs, bool blocked) const {
    if (inFlight_)
        return "Buscando no Spotify…";
    return message(verdict(nowMs, blocked), int(shown_.size()));
}
void Session::selected(bool fromSpotify) {
    ++selections_;
    localHits_ += !fromSpotify;
}
}
