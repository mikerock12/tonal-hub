// Testes offline das 5 fontes alternativas de letras + sidecar local (.lrc/.txt)
// + validação de banda encerrada / integrante falecido ("The Muffs", TH-UX-004).
#include "LyricsProviders.h"
#include "companion/MusicCompanion.h"

#include <QCoreApplication>
#include <QDate>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>

#include <cstdio>

using namespace tonal::lyrics;

namespace {
int failures = 0;
void require(bool ok, const char *what) {
  if (!ok) {
    std::printf("FAIL %s\n", what);
    ++failures;
  }
}
} // namespace

int main(int argc, char **argv) {
  QCoreApplication app(argc, argv);

  // 1. Sidecar local .lrc e .txt (tier 0, sem rede)
  {
    QTemporaryDir dir;
    require(dir.isValid(), "temp dir created");
    const QString audioPath = dir.filePath("01 - Song.flac");
    QFile af(audioPath);
    af.open(QIODevice::WriteOnly);
    af.write("fake");
    af.close();

    QFile lrc(dir.filePath("01 - Song.lrc"));
    lrc.open(QIODevice::WriteOnly);
    lrc.write("[00:10.00] Hello world line one\n[00:15.50] Second line of local song\n");
    lrc.close();

    const auto m = tryLocalSidecar(audioPath);
    require(m.found && m.synced && m.providerId == "local", "local .lrc sidecar found and marked synced");
    require(m.syncedLyrics.contains("Hello world"), "local .lrc content preserved");

    QFile::remove(dir.filePath("01 - Song.lrc"));
    QFile txt(dir.filePath("01 - Song.txt"));
    txt.open(QIODevice::WriteOnly);
    txt.write("Plain text lyric line one\nPlain text lyric line two\n");
    txt.close();

    const auto plain = tryLocalSidecar(audioPath);
    require(plain.found && !plain.synced && plain.plainLyrics.contains("Plain text"),
            "local .txt sidecar found as plain lyrics");
  }

  // 2. NetEase parser (busca + seleção com validação de artista/duração + LRC)
  {
    Query q;
    q.title = "Smells Like Teen Spirit - Remastered";
    q.artist = "Nirvana";
    q.durationMs = 301000;
    const QByteArray searchJson = R"({
      "result": {
        "songs": [
          {"id": 111, "name": "Smells Like Teen Spirit", "duration": 301000, "artists": [{"name": "Wrong Tribute"}]},
          {"id": 222, "name": "Smells Like Teen Spirit", "duration": 302000, "artists": [{"name": "Nirvana"}]}
        ]
      }
    })";
    require(pickNetEaseSongId(searchJson, q) == "222", "NetEase picks matching artist and duration");

    const QByteArray lyricJson = R"({"lrc": {"lyric": "[00:08.10] Load up on guns\n[00:12.00] Bring your friends"}})";
    const auto m = parseNetEaseLyric(lyricJson);
    require(m.found && m.synced && m.providerLabel == "NetEase", "NetEase synced LRC parsed");

    // Rejeita duração incompatível (> 8 s de diferença)
    const QByteArray wrongDur = R"({"result":{"songs":[{"id":333,"name":"Smells Like Teen Spirit","duration":240000,"artists":[{"name":"Nirvana"}]}]}})";
    require(pickNetEaseSongId(wrongDur, q).isEmpty(), "NetEase rejects duration mismatch");
  }

  // 3. KuGou parser (busca + base64 UTF-8)
  {
    Query q;
    q.title = "Creep";
    q.artist = "Radiohead";
    q.durationMs = 238000;
    const QByteArray searchJson = R"({
      "candidates": [
        {"id": "kg1", "accesskey": "acc123", "song": "Creep", "singer": "Radiohead", "duration": 239000}
      ]
    })";
    const auto cand = pickKuGouCandidate(searchJson, q);
    require(cand.id == "kg1" && cand.accessKey == "acc123", "KuGou picks matching candidate");

    const QByteArray b64 = QByteArray("[00:18.00] When you were here before\n[00:22.00] Couldn't look you in the eye\n").toBase64();
    const QByteArray dlJson = QByteArray("{\"content\":\"") + b64 + "\"}";
    const auto m = parseKuGouDownload(dlJson);
    require(m.found && m.synced && m.providerLabel == "KuGou" && m.syncedLyrics.contains("When you were here"),
            "KuGou base64 UTF-8 LRC decoded");
  }

  // 4. QQ Music parser (songmid + HTML entities unescape)
  {
    Query q;
    q.title = "Everlong";
    q.artist = "Foo Fighters";
    q.durationMs = 250000;
    const QByteArray searchJson = R"({
      "data": {
        "song": {
          "list": [
            {"songmid": "qqMid99", "songname": "Everlong", "interval": 250, "singer": [{"name": "Foo Fighters"}]}
          ]
        }
      }
    })";
    require(pickQqMusicSongMid(searchJson, q) == "qqMid99", "QQ Music picks songmid");

    const QByteArray lyricJson = R"({"lyric": "[00:10.00] Hello, I&#39;ve waited here for you\n[00:14.00] Everlong &amp; bright"})";
    const auto m = parseQqMusicLyric(lyricJson);
    require(m.found && m.synced && m.providerLabel == "QQ Music" && m.syncedLyrics.contains("I've waited") && m.syncedLyrics.contains("& bright"),
            "QQ Music LRC parsed and HTML entities decoded");
  }

  // 5. Migu parser (lyricUrl + LRC)
  {
    Query q;
    q.title = "Zombie";
    q.artist = "The Cranberries";
    q.durationMs = 306000;
    const QByteArray searchJson = R"({
      "songResultData": {
        "result": [
          {"name": "Zombie", "singers": [{"name": "The Cranberries"}], "lyricUrl": "https://d.musicapp.migu.cn/prod/file-service/file-down/test.lrc"}
        ]
      }
    })";
    require(pickMiguLyricUrl(searchJson, q).startsWith("https://"), "Migu extracts HTTPS lyricUrl");

    const auto m = parseMiguLyric("[00:20.00] Another head hangs lowly\n[00:24.00] Child is slowly taken\n");
    require(m.found && m.synced && m.providerLabel == "Migu", "Migu LRC parsed");
  }

  // 6. lyrics.ovh parser (texto simples)
  {
    const QByteArray ovhJson = R"({"lyrics": "Line one of plain lyrics\nLine two of plain lyrics\nLine three here"})";
    const auto m = parseLyricsOvh(ovhJson);
    require(m.found && !m.synced && m.providerLabel == "lyrics.ovh" && m.plainLyrics.contains("Line two"),
            "lyrics.ovh plain lyrics parsed");
  }

  // 7. ProviderConfig defaults & round-trip (todas as 5 alternativas ligadas por padrão)
  {
    ProviderConfig def;
    require(def.localSidecar && def.lrclib && def.netease && def.kugou && def.qqmusic && def.migu && def.lyricsovh,
            "all 5 HTTPS alternative sources + LRCLIB + local sidecar enabled by default");
    auto map = def.toVariantMap();
    map["netease"] = false;
    map["migu"] = false;
    const auto back = ProviderConfig::fromVariantMap(map);
    require(!back.netease && !back.migu && back.kugou && back.qqmusic && back.lyricsovh,
            "per-provider toggle round-trip works");
  }

  // 8. TH-UX-004: Banda encerrada + integrante falecida ("The Muffs" / Kim Shattuck)
  {
    const QJsonObject muffs = QJsonDocument::fromJson(R"({
      "id": "a7f7df4a-77d8-4f12-8acd-5c60c93f4de8",
      "name": "The Muffs",
      "type": "Group",
      "country": "US",
      "life-span": {"begin": "1991", "end": "2019-10-02", "ended": true},
      "genres": [{"name": "punk rock", "count": 10}, {"name": "pop punk", "count": 6}],
      "tags": [{"name": "5646873", "count": 99}, {"name": "seen live", "count": 40}],
      "relations": [
        {
          "type": "member of band", "direction": "backward", "ended": false, "begin": "1991", "end": null,
          "attributes": ["original", "lead vocals", "guitar"],
          "artist": {"id": "11111111-1111-1111-1111-111111111111", "name": "Kim Shattuck",
                     "life-span": {"begin": "1963-07-17", "end": "2019-10-02", "ended": true}}
        },
        {
          "type": "member of band", "direction": "backward", "ended": false, "begin": "1991", "end": null,
          "attributes": ["original", "bass guitar"],
          "artist": {"id": "22222222-2222-2222-2222-222222222222", "name": "Ronnie Barnett",
                     "life-span": {"begin": "1963", "end": null, "ended": false}}
        }
      ]
    })").object();

    const auto facts = MusicCompanion::artistFacts(muffs);
    require(facts.value("bandEnded").toBool(), "The Muffs marked bandEnded=true");
    require(facts.value("status").toString().contains("Encerrada"), "band status says Encerrada");
    require(!facts.value("genre").toString().contains("5646873"), "numeric tag 5646873 excluded from artistFacts");
    const auto members = facts.value("members").toList();
    require(members.size() == 2, "2 members parsed");
    for (const auto &v : members) {
      const auto m = v.toMap();
      require(!m.value("current").toBool(), "ended band member must never have current=true");
      require(m.value("memberStatus").toString() == "last_known", "ended band open relation becomes last_known");
      const QString line = MusicCompanion::memberLine(m, QDate(2026, 12, 1));
      require(!line.contains("atual", Qt::CaseInsensitive), "memberLine never says atual for ended band / deceased member");
      if (m.value("name").toString() == "Kim Shattuck") {
        require(m.value("deceased").toBool(), "Kim Shattuck flagged deceased");
        require(line.contains("aos 56 anos"), "Kim Shattuck age at passing exact (56 anos)");
      }
    }
  }

  if (failures) {
    std::printf("%d lyrics/artist check(s) failed\n", failures);
    return 1;
  }
  std::printf("PASS lyrics providers & artist notes: local .lrc/.txt + NetEase + KuGou + QQ Music + Migu + lyrics.ovh + The Muffs ended/deceased guard\n");
  return 0;
}
