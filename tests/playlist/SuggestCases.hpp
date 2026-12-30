#pragma once
#include "CoreCases.hpp"
#include "playlist/SearchSuggest.hpp"

// 0.28.0: sugestões ao digitar. O relógio é um número passado por parâmetro; nenhum teste usa rede.
inline void playlistSuggestCases() {
    using namespace tonal::playlist;
    namespace sg = tonal::playlist::suggest;
    const std::string hana = "HANAHANAHANAHANAHANA01", other = "OTHEROTHEROTHEROTHER02";
    const auto item = [](std::string uri, std::string title, std::string artist, std::string id, std::string album = {}, std::string year = {}, std::string asked = {}) {
        sg::Item i;
        i.uri = "spotify:track:" + uri;
        i.title = std::move(title);
        i.artists = {std::move(artist)};
        i.artistIds = {std::move(id)};
        i.album = std::move(album);
        i.year = std::move(year);
        i.asked = std::move(asked);
        i.playable = 1;
        return i;
    };
    const auto first = [](const sg::Session &s) { return s.suggestions().empty() ? std::string() : s.item(s.suggestions().front().index).uri; };

    expectCore(sg::minCharsFor("gir") == 3 && sg::minCharsFor("抹茶") == 2 && sg::minCharsFor("봄날") == 2 && sg::letters("g i") == 2 && sg::letters("Máx!") == 3, "minimum length: 3 letters, 2 for CJK");

    sg::Session s;
    s.add(item("talk", "GIRL'S TALK", "花冷え。", hana, "HOT TOPIC", "2026", "HANABIE. GIRL'S TALK"));
    s.add(item("talk0", "GIRL'S TALK", "花冷え。", hana, "GIRL'S TALK", "2024", "HANABIE. GIRL'S TALK"));
    s.add(item("talkremix", "GIRL'S TALK - Remix", "花冷え。", hana, "Remixes", "2025"));
    s.add(item("matcha", "抹茶日和", "花冷え。", hana, "UMAMI", "2026", "HANABIE. Perfect Matcha Day"));
    s.add(item("brave", "命短し対する乙女よ", "花冷え。", hana, "UMAMI", "2026", "HANABIE. Life Is Short, O Brave Girl"));
    s.add(item("mascara", "Máscara", "Pitty", other, "Admirável Chip Novo", "2003"));
    s.add(item("talkcover", "Girls Talk", "Dave Edmunds", other, "Repeat When Necessary", "1979"));
    s.add(item("talk", "GIRL'S TALK", "花冷え。", hana));
    expectCore(s.size() == 7, "one entry per track URI");

    // Abrir com os campos preenchidos: sugestões locais, nenhuma consulta.
    s.open({"HANABIE.", "Life Is Short, O Brave Girl", {}}, hana);
    expectCore(first(s) == "spotify:track:brave" && !s.suggestions().front().otherArtist, "the row's own recordings show up under the pasted title");
    expectCore(s.verdict(100000, false) == sg::Verdict::NotTyped && !s.begin(100000, false), "opening the dialog never requests");
    s.type(sg::Kind::Track, "Life Is Short, O Brave Girl", 0);
    expectCore(s.verdict(100000, false) == sg::Verdict::NotTyped, "the field filled by the app is not typing");

    for (const std::string q : {"girls", "girl's t", "GIRL’S TALK", "hanabie gir", "talk hanabie", "花冷え girls"}) {
        s.type(sg::Kind::Track, q, 0);
        expectCore(first(s) == "spotify:track:talk0", "tokens in any order, apostrophes and case");
        expectCore(s.suggestions().front().editions == 1, "same recording on two releases is one line");
        expectCore(!s.suggestions().front().otherVersion, "studio before remix");
    }
    s.type(sg::Kind::Track, "girls talk", 0);
    {
        bool remix = false, cover = false;
        for (const auto &x : s.suggestions()) {
            remix |= s.item(x.index).uri == "spotify:track:talkremix" && x.otherVersion;
            cover |= s.item(x.index).uri == "spotify:track:talkcover" && x.otherArtist;
        }
        expectCore(remix && cover, "other versions and other artists are flagged");
    }
    for (const auto &[q, uri] : std::vector<std::pair<std::string, std::string>>{{"mascara", "mascara"}, {"MÁSC", "mascara"}, {"抹茶", "matcha"}, {"命短し", "brave"}, {"日和", "matcha"}, {"perfect mat", "matcha"}, {"umami matcha", "matcha"}}) {
        s.type(sg::Kind::Track, q, 0);
        expectCore(first(s) == "spotify:track:" + uri, "accents, CJK substrings, album and pasted reference");
    }
    s.type(sg::Kind::Track, "alk", 0);
    expectCore(s.suggestions().empty(), "the middle of a word does not match");
    s.type(sg::Kind::Artist, "hanab", 0);
    expectCore(s.suggestions().empty(), "artist names are matched by name");
    s.addArtist({hana, "花冷え。", "HANABIE."});
    s.type(sg::Kind::Artist, "hanabi", 0);
    expectCore(s.suggestions().size() == 1 && s.artist(s.suggestions().front().index).name == "花冷え。", "the pasted name leads to the official profile");
    expectCore(s.remoteRequests() == 0, "local suggestions cost nothing");

    // Três sugestões locais bastam; com menos, uma consulta após 400 ms sem digitar.
    s.type(sg::Kind::Track, "talk", 1000);
    expectCore(s.suggestions().size() == 3 && s.verdict(5000, false) == sg::Verdict::EnoughLocal, "enough local results");
    s.open({"Rancid", "Roots Radicals", {}});
    int fetched = 0;
    const std::string typing = "roots radi";
    for (std::size_t i = 1; i <= typing.size(); ++i) {
        s.type(sg::Kind::Track, typing.substr(0, i), 2000 + long(i) * 30);
        fetched += s.begin(2000 + long(i) * 30, false).has_value();
    }
    expectCore(fetched == 0 && s.waitMs(2300) == 400, "ten quick keys send nothing");
    expectCore(!s.begin(2699, false), "399 ms is still typing");
    expectCore(s.verdict(2700, true) == sg::Verdict::Blocked && !s.begin(2700, true) && s.status(2700, true).find("pausa por limite") != std::string::npos, "a rate limit block means zero requests");
    auto t = s.begin(2700, false);
    expectCore(t && t->query == "roots radi Rancid" && t->kind == sg::Kind::Track, "one request after the pause");
    s.sent();
    expectCore(!s.begin(9000, false) && s.remoteRequests() == 1, "one request at a time, never the same text twice");
    expectCore(s.accept(t->id, {item("radical", "Roots Radical", "Rancid", other, "...And Out Come the Wolves", "1995")}, {}, 2900), "answer applied");
    expectCore(first(s) == "spotify:track:radical" && s.fromSpotify("spotify:track:radical") && s.verdict(4000, false) == sg::Verdict::Repeated, "result shown, no repetition");
    s.type(sg::Kind::Track, "roots radic", 5000);
    expectCore(first(s) == "spotify:track:radical" && s.verdict(6000, false) == sg::Verdict::Repeated, "a longer text is covered by the complete shorter answer");
    expectCore(s.verdict(2900 + sg::kCacheMs + 1, false) == sg::Verdict::Fetch, "the answer expires after ten minutes");
    // Botão manual: consulta mesmo sem digitar, respeitando os demais limites.
    s.open({"Rancid", "Ruby Soho", {}});
    s.ask(7000);
    expectCore(s.verdict(7000, true) == sg::Verdict::Blocked && s.verdict(7000, false) == sg::Verdict::Fetch, "the button skips the wait, never the block");
    // Artista corrigido: as músicas passam a ser comparadas com ele, e escolher o nome não consulta nada.
    const std::string rancid = "RANCIDRANCIDRANCIDRA03";
    s.add(item("time", "Time Bomb", "Rancid", rancid, "...And Out Come the Wolves", "1995"));
    s.open({"Rancidd", "Time Bomb", {}});
    s.type(sg::Kind::Track, "time bo", 7010);
    expectCore(!s.suggestions().empty() && s.suggestions().front().otherArtist && !sg::caution(s.suggestions().front()).empty(), "typo in the artist: flagged before applying");
    s.type(sg::Kind::Artist, "ranc", 7020);
    expectCore(s.kind() == sg::Kind::Artist && s.artist(s.suggestions().front().index).name == "Rancid", "artist names come from loaded recordings");
    s.useArtist({rancid, "Rancid", {}}, "time bomb");
    expectCore(!s.suggestions().front().otherArtist && sg::caution(s.suggestions().front()).empty() && s.verdict(9000, false) == sg::Verdict::NotTyped, "choosing a name costs nothing");
    s.open({"Rancid", "Ruby Soho", {}});
    s.ask(7000);
    // Resposta atrasada: texto novo, janela fechada, página vazia.
    t = s.begin(7000, false);
    s.sent();
    s.type(sg::Kind::Track, "ruby s", 7100);
    expectCore(!s.begin(7600, false), "the previous request is still on the wire");
    expectCore(!s.accept(t->id, {item("late", "Late Night", "Rancid", other)}, {}, 7700) && first(s) != "spotify:track:late", "a late answer never replaces newer text");
    t = s.begin(7800, false);
    expectCore(t && t->query == "ruby s Rancid", "the newer text goes next");
    s.sent();
    s.close();
    expectCore(!s.accept(t->id, {}, {}, 7900) && s.suggestions().empty(), "nothing reappears after closing");
    // Tetos por janela e por lista.
    s.open({"Rancid", "Zzz", {}});
    int field = 0;
    for (int i = 0; i < 8; ++i) {
        s.type(sg::Kind::Track, "nada" + std::string(std::size_t(i + 1), char('a' + i)), 10000 + i * 1000);
        if (auto n = s.begin(10500 + i * 1000, false)) {
            ++field;
            s.sent();
            s.accept(n->id, {}, {}, 10600 + i * 1000);
        }
    }
    expectCore(field == sg::kFieldRequests && s.verdict(99999, false) == sg::Verdict::FieldLimit, "four requests per dialog");
    s.type(sg::Kind::Track, "nadaa", 11000);
    expectCore(s.verdict(11500, false) == sg::Verdict::Repeated && s.verdict(10600 + sg::kEmptyCacheMs + 1, false) == sg::Verdict::FieldLimit, "an empty page is remembered for one minute");
    int windows = 0;
    while (s.remoteRequests() < sg::kSessionRequests && windows++ < 100) {
        s.open({"Rancid", "Zzz", {}});
        s.type(sg::Kind::Track, "outra" + std::to_string(windows), 200000);
        if (auto n = s.begin(200500, false)) {
            s.sent();
            s.fail(n->id);
        }
    }
    s.open({"Rancid", "Zzz", {}});
    s.type(sg::Kind::Track, "ainda outra", 300000);
    expectCore(s.remoteRequests() == 40 && s.verdict(300500, false) == sg::Verdict::SessionLimit && !s.begin(300500, false), "forty requests per list");
    s.type(sg::Kind::Track, "mascara", 300600);
    expectCore(first(s) == "spotify:track:mascara", "local suggestions keep working after the limits");
    // Outra conta: índice e respostas anteriores deixam de valer.
    s.setEpoch(3);
    expectCore(s.size() == 0, "account change clears the index");
    s.selected(false);
    s.selected(true);
    expectCore(s.selections() == 2 && s.localHits() == 1, "counters");

    // Regra pura, sem sessão.
    sg::RemoteState r;
    r.query = "roots";
    r.typed = true;
    r.sinceTypingMs = 400;
    expectCore(sg::shouldFetchRemote(r) == sg::Verdict::Fetch, "ready");
    r.sinceTypingMs = 399;
    expectCore(sg::shouldFetchRemote(r) == sg::Verdict::Waiting, "debounce");
    r.sinceTypingMs = 400;
    r.query = "ro";
    expectCore(sg::shouldFetchRemote(r) == sg::Verdict::TooShort, "two letters");
    r.query = "抹茶";
    expectCore(sg::shouldFetchRemote(r) == sg::Verdict::Fetch, "two kanji");

    // Lista cheia: 500 linhas com 8 gravações continuam rápidas a cada tecla.
    sg::Session big;
    for (int i = 0; i < 4000; ++i)
        big.add(item("n" + std::to_string(i), "Song " + std::to_string(i) + " of the Night", "Band " + std::to_string(i % 500), other, "Album " + std::to_string(i)));
    big.open({"Band 3", "Song 3", {}});
    const auto start = std::chrono::steady_clock::now();
    for (const std::string q : {"s", "so", "son", "song", "song 1", "song 12"})
        big.type(sg::Kind::Track, q, 0);
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
    expectCore(ms < 3000 && big.suggestions().size() == std::size_t(sg::kVisible), "typing over 4,000 recordings stays responsive");
}
