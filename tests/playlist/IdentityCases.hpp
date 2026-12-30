#pragma once
#include "CoreCases.hpp"

// 0.28.0: identidade por perfil fixado, crédito combinado, versão pelo álbum e ordem das consultas.
// Respostas sintéticas no formato da Web API; nenhuma rede. IDs têm 22 caracteres, como os do Spotify.
inline void playlistIdentityCases() {
    using namespace tonal::playlist;
    using playlistFixtures::track;
    const std::string hana = "HANAHANAHANAHANAHANA01", other = "OTHEROTHEROTHEROTHER02";
    const auto has = [](const std::string &text, const std::string &part) { return text.find(part) != std::string::npos; };
    const auto album = [](Candidate c, std::string name, std::string type = "album") { c.album = std::move(name); c.albumType = std::move(type); return c; };

    // Nomes de artista.
    expectCore(sameArtist("Question Mark & the Mysterians", "? & The Mysterians"), "'?' token means question mark");
    expectCore(sameArtist("？ and the Mysterians", "Question Mark & The Mysterians"), "full-width question mark");
    expectCore(!sameArtist("The Mysterians", "? & The Mysterians") && !sameArtist("Question Mark", "? & The Mysterians"), "another band is not the same artist");
    expectCore(!sameArtist("?uestlove", "Question Mark uestlove"), "'?' glued to a word is not a token");
    expectCore(sameArtist("花冷え", "花冷え。") && sameArtist("花冷え。", "花冷え．"), "final full stop does not distinguish artists");
    expectCore(!sameArtist("花冷え", "花冷") && !sameArtist("花。冷え", "花冷え") && !sameArtist("HANABIE.", "花冷え。"), "distinct CJK names stay distinct; no transliteration");
    expectCore(normalize("봄날") == "봄날" && !sameArtist("아이유", "뉴진스"), "hangul is kept");

    // Perfil fixado decide pelo ID, com o nome em japonês.
    Context pin;
    pin.preferredId = hana;
    pin.preferredName = "花冷え。";
    pin.preferredReason = "perfil fixado por você";
    for (const std::string name : {"GIRL'S TALK", "NEET GAME", "SUNRISE MISO-SOUP", "ICONIC", "Warning!!", "Spicy Queen"}) {
        const std::vector<Candidate> found{track(name + " - Yuyoyuppe Remix", {"花冷え。", "Yuyoyuppe"}, {}, {hana, other}), track(name, {"花冷え。"}, {}, {hana})};
        auto d = decide({"HANABIE.", name, {}}, found);
        expectCore(!d.autoSelect && d.match == Match::NotFound && has(d.reason, "perfil 花冷え。"), "without a pin the profile is only suggested");
        Lookup look({"HANABIE.", name, {}}, "from_token", 18, 24, Pass::Fast);
        look.setContext(pin);
        expectCore(look.next().kind == Request::Tracks, "pinned artist still starts with the structured search");
        look.acceptTracks(found);
        expectCore(look.next().kind == Request::None && look.requests() == 1, "one request, no artist search and no discography");
        d = look.decision();
        expectCore(d.autoSelect && d.match == Match::Exact && look.pool()[std::size_t(d.ordered[0].index)].title == name, "pinned profile resolves the title; the remix is not chosen");
    }
    {   // Só o remix disponível: nunca automático.
        const auto d = decide({"HANABIE.", "ICONIC", {}}, {track("ICONIC - Yuyoyuppe Remix", {"花冷え。", "Yuyoyuppe"}, {}, {hana, other})}, {}, true, pin);
        expectCore(!d.autoSelect && d.match == Match::Alternate, "remix needs confirmation");
    }
    for (const auto &[asked, official] : std::vector<std::pair<std::string, std::string>>{{"Life Is Short, O Brave Girl", "命短し対する乙女よ"}, {"Perfect Matcha Day", "抹茶日和"}, {"MIDNIGHT BLAST", "ミッドナイトBLAST"}, {"BBB!", "ビビビ！"}}) {
        Lookup look({"HANABIE.", asked, {}}, "from_token", 18, 240, Pass::Deep);
        look.setContext(pin);
        look.next();
        look.acceptTracks({album(track(official, {"花冷え。"}, {}, {hana}), "UMAMI"), track(official, {"Outra Banda"}, {}, {other})});
        expectCore(look.next().kind == Request::None && look.requests() == 1, "a title Spotify already linked needs no discography");
        const auto d = look.decision();
        expectCore(d.match == Match::Ambiguous && !d.autoSelect && d.choice == 0 && has(d.reason, "título em outro idioma: " + official) && has(d.reason, "UMAMI"), "title in another alphabet waits for confirmation");
        expectCore(d.ordered.back().match == Match::WrongArtist, "Japanese title by another band stays apart");
    }
    {   // Outro perfil continua barrado quando há um fixado; participação não vira principal.
        auto d = decide({"HANABIE.", "NEET GAME", {}}, {track("NEET GAME", {"HANABIE."}, {}, {other})}, {{hana, "花冷え。"}}, true, pin);
        expectCore(!d.autoSelect && d.match == Match::ArtistAmbiguous, "a homonym never beats the pinned profile");
        d = decide({"HANABIE.", "NEET GAME", {}}, {track("NEET GAME", {"Outra Banda", "花冷え。"}, {}, {other, hana})}, {}, true, pin);
        expectCore(!d.autoSelect && d.match == Match::Ambiguous, "pinned artist as a guest asks for confirmation");
        d = decide({"Question Mark & the Mysterians", "96 Tears", {}}, {track("96 Tears - Mono", {"? & The Mysterians"}, {}, {hana})}, {{hana, "? & The Mysterians"}}, true);
        expectCore(d.autoSelect && has(d.reason, "ID Spotify"), "96 Tears resolves by name and ID");
    }
    {   // Revisão local depois de fixar: zero consultas.
        Lookup look({"HANABIE.", "NEET GAME", {}}, "from_token", 18, 24, Pass::Fast);
        look.setContext(pin);
        look.review({track("NEET GAME", {"花冷え。"}, {}, {hana})});
        expectCore(look.finished() && look.requests() == 0 && look.next().kind == Request::None && look.decision().autoSelect, "pinning re-reads loaded recordings without requests");
    }

    // Sugestão de perfil a partir das gravações já carregadas.
    {
        std::vector<ProfileEvidence> rows{{{"HANABIE.", "NEET GAME", {}}, {track("NEET GAME", {"花冷え。"}, {}, {hana})}},
                                          {{"HANABIE.", "Perfect Matcha Day", {}}, {track("抹茶日和", {"花冷え。"}, {}, {hana})}},
                                          {{"Free Energy", "Something In Common", {}}, {track("Something In Common", {"Bobby Brown"}, {}, {other})}},
                                          {{"Nirvana", "Lithium", {}}, {track("Lithium", {"Karaoke Tribute"}, {}, {other})}},
                                          {{"Nirvana", "Come as You Are", {}}, {track("Come as You Are", {"Karaoke Tribute"}, {}, {other})}}};
        const auto hints = suggestProfiles(rows);
        expectCore(hints.size() == 1 && hints[0].id == hana && hints[0].name == "花冷え。" && hints[0].artist == "HANABIE." && hints[0].lines == 2, "recurring profile suggested; single homonyms and karaoke are not");
        rows = {{{"Prince Royce Band", "Song A", {}}, {track("Song A", {"Grupo X"}, {}, {hana})}}, {{"Prince Royce Band", "Song B", {}}, {track("Song B", {"Grupo Y"}, {}, {other})}}};
        expectCore(suggestProfiles(rows).empty(), "different profiles give no hint");
    }

    // Os quatro formatos de crédito de "SHOW THEM".
    {
        const std::string band = "BANDMAIDBANDMAIDBAND01", warning = "WARNINGWARNINGWARNIN02";
        const Song song{"BAND-MAID", "SHOW THEM", {}};
        auto d = decide(song, {track("SHOW THEM", {"BAND-MAID", "The Warning"}, {}, {band, warning})});
        expectCore(d.autoSelect && d.match == Match::Exact, "two names, two IDs");
        d = decide(song, {track("SHOW THEM", {"BAND-MAID,The Warning"}, {}, {band, warning})});
        expectCore(d.autoSelect && d.match == Match::Exact, "one joined name, two IDs: the pair is rebuilt");
        d = decide(song, {track("SHOW THEM", {"BAND-MAID,The Warning"}, {}, {band})});
        expectCore(!d.autoSelect && d.match == Match::Ambiguous && has(d.reason, "crédito só"), "one joined name, one ID: explained, never silent");
        d = decide(song, {track("SHOW THEM", {"BAND-MAID,The Warning"}, {}, {band})}, {{band, "BAND-MAID"}}, true);
        expectCore(d.autoSelect && has(d.reason, "ID Spotify"), "the artist search confirms the joined credit by ID");
        d = decide(song, {track("SHOW THEM", {}, {}, {})});
        expectCore(!d.autoSelect && d.match == Match::Ambiguous && has(d.reason, "não informou o artista"), "no names: ask");
        d = decide({"The Warning", "SHOW THEM", {}}, {track("SHOW THEM", {"BAND-MAID,The Warning"}, {}, {band, warning})});
        expectCore(!d.autoSelect && d.match == Match::Ambiguous && has(d.reason, "participação"), "guest performer asks for confirmation");
        d = decide({"Tyler, The Creator", "See You Again", {}}, {track("See You Again", {"Tyler, The Creator", "Kali Uchis"}, {}, {band, warning})});
        expectCore(d.autoSelect, "a comma inside the band name is not a credit separator");
        d = decide({"Earth, Wind & Fire", "September", {}}, {track("September", {"Earth, Wind & Fire"}, {}, {band})});
        expectCore(d.autoSelect && d.match == Match::Exact, "whole name with commas");
        Lookup look(song, "from_token", 18, 24, Pass::Fast);
        look.next();
        look.acceptTracks({track("SHOW THEM", {"BAND-MAID,The Warning"}, {}, {band})});
        look.next();
        const auto t = look.trace();
        expectCore(std::any_of(t.begin(), t.end(), [&](const std::string &s) { return has(s, "1 nome(s)") && has(s, "1 perfil(is)"); }), "the log shows the shape of the credit");
    }

    // Investigação: buscas textuais antes da discografia, com teto.
    struct Count { int searches = 0, artists = 0, disco = 0; Decision d; };
    const auto run = [&](const Song &song, Pass pass, const std::string &profile, const std::string &answer, const Candidate &c, bool filterWorks = true) {
        Count n;
        Lookup look(song, "from_token", pass == Pass::Refine ? 6 : 18, 240, pass);
        Request r;
        while ((r = look.next()).kind != Request::None) {
            const auto q = r.query.front().second;
            if (r.kind == Request::Artists) {
                ++n.artists;
                look.acceptArtists(filterWorks || !q.starts_with("artist:") ? std::vector<ArtistHit>{{hana, profile}} : std::vector<ArtistHit>{});
            } else if (r.kind == Request::Tracks) {
                ++n.searches;
                look.acceptTracks(q == answer ? std::vector<Candidate>{c} : std::vector<Candidate>{});
            } else if (r.kind == Request::Albums) {
                ++n.disco;
                look.acceptAlbums({}, 0);
            }
        }
        n.d = look.decision();
        return n;
    };
    for (const auto pass : {Pass::Refine, Pass::Deep}) {
        const std::string gizz = "King Gizzard & The Lizard Wizard";
        auto n = run({gizz, "Rattlesnake", {}}, pass, gizz, gizz + " Rattlesnake", track("Rattlesnake", {gizz}, {}, {hana}));
        expectCore(n.d.autoSelect && n.searches == 2 && n.artists == 1 && n.disco == 0, "Rattlesnake: 3 searches, no discography");
        n = run({gizz, "Rattlesnake", {}}, pass, gizz, gizz + " Rattlesnake", track("Rattlesnake", {gizz}, {}, {hana}), false);
        expectCore(n.d.autoSelect && n.searches == 2 && n.artists == 2 && n.disco == 0, "plain artist search when the field filter fails");
        n = run({gizz, "People-Vultures", {}}, pass, gizz, gizz + " People-Vultures", track("People-Vultures", {gizz}, {}, {hana}));
        expectCore(n.d.autoSelect && n.searches + n.artists <= 4 && n.disco == 0, "hyphenated title");
        n = run({"Rancid", "Roots Radicals", {}}, pass, "Rancid", "Rancid roots radical", track("Roots Radical", {"Rancid"}, {}, {hana}));
        expectCore(n.d.autoSelect && n.d.match == Match::Equivalent && n.searches + n.artists <= 4 && n.disco == 0, "Roots Radicals: singular found by text");
    }
    {   // Busca rápida segue em uma consulta quando não acha.
        const auto n = run({"Rancid", "Roots Radicals", {}}, Pass::Fast, "Rancid", "Rancid roots radical", track("Roots Radical", {"Rancid"}, {}, {hana}));
        expectCore(n.searches == 1 && n.artists == 0 && n.disco == 0 && n.d.match == Match::PendingDeep, "fast miss still costs one request");
    }
    {   // Sem perfil confirmado: teto da investigação e motivo verdadeiro.
        for (const auto pass : {Pass::Refine, Pass::Deep}) {
            Lookup look({"HANABIE.", "NEET GAME", {}}, "from_token", 18, 240, pass);
            Request r;
            int requests = 0;
            while ((r = look.next()).kind != Request::None) {
                ++requests;
                expectCore(r.kind == Request::Tracks || r.kind == Request::Artists, "no profile, no discography");
                if (r.kind == Request::Artists) look.acceptArtists({{hana, "花冷え。"}});
                else look.acceptTracks({track("NEET GAME", {"花冷え。"}, {}, {hana})});
            }
            const auto d = look.decision();
            expectCore(requests <= (pass == Pass::Refine ? 4 : 6), "bounded when the artist is unknown");
            expectCore(!has(d.reason, "discografia completa") && !has(d.reason, "lançamentos de ,") && has(d.reason, "perfil 花冷え。"), "never claims a discography that was not read");
            if (pass == Pass::Deep) expectCore(d.match == Match::NotFound && has(d.reason, "nenhum perfil chamado HANABIE."), "says the profile was not confirmed");
        }
    }

    // Respostas em cache não gastam o orçamento da discografia, e a varredura termina.
    const auto sweep = [&](bool cached) {
        Lookup look({"Banda", "Faixa Rara", {}}, "from_token", 18, 10, Pass::Deep);
        look.seedArtists({{hana, "Banda"}});
        Request r;
        int steps = 0;
        while ((r = look.next()).kind != Request::None && ++steps < 5000) {
            if (cached) look.reused();
            if (r.kind == Request::Albums) {
                std::vector<AlbumHit> page;
                int offset = 0;
                for (const auto &kv : r.query) if (kv.first == "offset") offset = std::stoi(kv.second);
                if (r.query[0].second != "appears_on")
                    for (int i = offset; i < std::min(offset + 10, 40); ++i) { const auto n = std::to_string(100 + i); page.push_back({std::string(19, 'L') + n, "Disco " + n, "album", "2001", "", "", false}); }
                look.acceptAlbums(page, r.query[0].second == "appears_on" ? 0 : 40);
            } else if (r.kind == Request::AlbumTracks) look.acceptTracks({track("Outra", {"Banda"}, {}, {hana})}, 1);
            else look.acceptTracks({});
        }
        expectCore(steps < 5000, "the sweep always ends");
        return look.decision();
    };
    expectCore(sweep(false).match == Match::Incomplete, "ten new requests are not a complete discography");
    expectCore(sweep(true).match == Match::NotFound && has(sweep(true).reason, "discografia completa conferida (40 lançamentos de Banda"), "cached pages do not spend the budget");

    // Discografia já lida por outra linha: primeiro as páginas em memória; sem elas, volta à ordem normal.
    for (const bool complete : {true, false}) {
        Lookup look({"Banda", "Sumida", {}}, "from_token", 6, 24, Pass::Refine);
        look.seedArtists({{hana, "Banda"}});
        look.peekDiscography();
        std::string order;
        Request r;
        int steps = 0;
        while ((r = look.next()).kind != Request::None && ++steps < 50) {
            if (look.peeking() && (r.kind == Request::AlbumTracks && !complete)) { order += "x"; look.miss(); continue; }
            order += r.kind == Request::Tracks ? "t" : r.kind == Request::Albums ? "a" : "f";
            if (r.kind == Request::Albums) look.acceptAlbums({{"ALBUM00000000000000001", "Disco", "album", "2001", "", "", false}}, 1);
            else if (r.kind == Request::AlbumTracks) look.acceptTracks({track("Outra", {"Banda"}, {}, {hana})}, 1);
            else look.acceptTracks({});
        }
        expectCore(order == (complete ? "taf" : "taxttf"), ("pages already loaded (" + order + ") come before new spelling queries").c_str());
    }

    // Ordem dos lançamentos: estúdio antes de ao vivo, coletânea e remix.
    const auto firstAlbum = [&](const std::string &title) {
        Lookup look({"Pearl Jam", title, {}}, "from_token", 18, 240, Pass::Deep);
        look.seedArtists({{hana, "Pearl Jam"}});
        Request r;
        while ((r = look.next()).kind != Request::None) {
            if (r.kind == Request::AlbumTracks) return r.album.name;
            if (r.kind == Request::Albums) {
                if (r.query[0].second == "appears_on") { look.acceptAlbums({}, 0); continue; }
                look.acceptAlbums({{"LIVE000000000000000001", "Live at Benaroya Hall", "album", "2004", "", "", false}, {"LIVE000000000000000002", "Live On Ten Legs (Live)", "album", "2011", "", "", false},
                                   {"COMP000000000000000003", "Rearviewmirror", "compilation", "2004", "", "", false}, {"STUD000000000000000004", "Vitalogy", "album", "1994", "", "", false}}, 4);
            } else look.acceptTracks({});
        }
        return std::string();
    };
    expectCore(firstAlbum("Tremor Christ") == "Vitalogy", "studio album is read first");
    expectCore(firstAlbum("Tremor Christ (Live)") == "Live at Benaroya Hall", "live request reads live albums first");

    // Versão pelo nome do álbum.
    const auto judge = [&](const char *artist, const char *title, const char *on, const char *asked = nullptr) {
        return decide({artist, asked ? asked : title, {}}, {album(track(title, {artist}, {}, {hana}), on)}).match;
    };
    expectCore(judge("Mudhoney", "Suck You Dry", "Live At El Sol") == Match::Alternate, "live album");
    expectCore(judge("Ramones", "Rockaway Beach", "It's Alive") == Match::Alternate && judge("Ramones", "Rockaway Beach", "It's Alive (40th Anniversary Deluxe Edition)") == Match::Alternate, "It's Alive is a live album");
    expectCore(judge("Titãs", "Família", "Titãs Trio Acústico") == Match::Alternate, "acoustic album");
    expectCore(judge("Capital Inicial", "Natasha", "Acústico MTV") == Match::Alternate && judge("Skank", "Resposta", "MTV Ao Vivo em Ouro Preto") == Match::Alternate, "Brazilian live and acoustic names");
    expectCore(judge("Nirvana", "Lithium", "Nevermind (Live at Reading)") == Match::Alternate, "live in parentheses");
    expectCore(judge("Hole", "Violet", "Live Through This") == Match::Exact && judge("Hole", "Doll Parts", "Live Through This (Deluxe)") == Match::Exact, "Live Through This is a studio album");
    expectCore(judge("Pearl Jam", "Alive", "Ten") == Match::Exact && judge("Pearl Jam", "Alive", "Alive") == Match::Exact, "Alive is a song");
    expectCore(judge("La Luz", "Sure As Spring", "It's Alive") == Match::Exact, "same album name by another band");
    expectCore(judge("Band", "Song", "The World We Live In") == Match::Exact && judge("Band", "Song", "Live in the Moment") == Match::Exact && judge("Band", "Song", "A Place to Live in Peace") == Match::Exact &&
               judge("India.Arie", "Video", "Acoustic Soul") == Match::Exact && judge("Live", "I Alone", "Throwing Copper") == Match::Exact, "ordinary words are not version markers");
    expectCore(requestedArtistResult(judge("Nirvana", "About a Girl", "MTV Unplugged In New York", "About a Girl (Unplugged)")) && judge("Nirvana", "About a Girl", "MTV Unplugged In New York", "About a Girl (Unplugged)") != Match::Alternate, "unplugged request accepts the unplugged album");
    expectCore(judge("Nirvana", "About a Girl", "MTV Unplugged In New York") == Match::Alternate, "studio request does not");
    {
        const auto d = decide({"Mudhoney", "Suck You Dry", {}}, {album(track("Suck You Dry", {"Mudhoney"}, "spotify:track:LIVELIVELIVELIVELIVE01", {hana}), "Live At El Sol"), album(track("Suck You Dry", {"Mudhoney"}, "spotify:track:STUDIOSTUDIOSTUDIO0002", {hana}), "Piece of Cake")});
        expectCore(d.autoSelect && d.ordered[0].index == 1 && d.ordered[1].match == Match::Alternate && has(d.ordered[1].reason, "Live At El Sol"), "studio edition wins; the live one is explained");
    }
}
