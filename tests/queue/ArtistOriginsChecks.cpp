// 0.22.1: consultas de origem em lote (src/queue/ArtistOrigins), com respostas simuladas do MusicBrainz.
// - até 25 links Spotify→MusicBrainz por pedido, uma busca arid para os ligados, nome só sem link;
// - link ambíguo e homônimos ficam sem origem;
// - serviço ocupado (503) é repetido; sem resposta, o artista fica para o próximo pedido;
// - status com porcentagem.
#include "queue/ArtistOrigins.h"

#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QUrlQuery>
#include <cstdio>
#include <cstdlib>

namespace {
int failures = 0;
void check(bool ok, const char *what) {
  if (!ok) { std::fprintf(stderr, "FALHA: %s\n", what); ++failures; }
}

QString mbid(int i) { return QStringLiteral("00000000-0000-4000-8000-%1").arg(i, 12, 10, QLatin1Char('0')); }
QString spotify(int i) { return QStringLiteral("sp%1").arg(i, 20, 10, QLatin1Char('0')); }

QJsonObject artist(int i, const QString &name, const QString &country, const QString &begin) {
  return QJsonObject{{"id", mbid(i)}, {"name", name}, {"country", country},
                     {"area", QJsonObject{{"name", country}, {"type", "Country"}}},
                     {"begin-area", QJsonObject{{"name", begin}}},
                     {"tags", QJsonArray{QJsonObject{{"name", "rock"}, {"count", 5}}}}};
}

struct Fake {
  int linkCalls = 0, aridCalls = 0, nameCalls = 0, lookupCalls = 0, busyLeft = 0;
  int maxResources = 0;
  QSet<int> unlinked, ambiguous, homonym, missingFromSearch;
  QHash<QString, int> bySpotify;

  void operator()(const QUrl &url, std::function<void(int, const QJsonDocument &)> done, std::function<bool()>) {
    if (busyLeft > 0) { --busyLeft; done(503, {}); return; }
    const QUrlQuery q(url);
    if (url.path() == "/ws/2/url") {
      ++linkCalls;
      const auto resources = q.allQueryItemValues("resource", QUrl::FullyDecoded);
      maxResources = std::max(maxResources, int(resources.size()));
      QJsonArray urls;
      for (const QString &r : resources) {
        const int i = bySpotify.value(r.section('/', -1), -1);
        if (i < 0 || unlinked.contains(i)) continue;
        QJsonArray rels{QJsonObject{{"artist", QJsonObject{{"id", mbid(i)}}}}};
        if (ambiguous.contains(i)) rels.append(QJsonObject{{"artist", QJsonObject{{"id", mbid(9000 + i)}}}});
        urls.append(QJsonObject{{"resource", r}, {"relations", rels}});
      }
      if (urls.isEmpty()) { done(404, {}); return; }
      done(200, QJsonDocument(urls.size() == 1 && resources.size() == 1 ? urls.first().toObject() : QJsonObject{{"urls", urls}}));
      return;
    }
    const QString query = q.queryItemValue("query", QUrl::FullyDecoded);
    if (url.path() == "/ws/2/artist/" && query.startsWith("arid:")) {
      ++aridCalls;
      QJsonArray artists;
      for (const QString &term : query.split(" OR ")) {
        const QString id = term.mid(5);
        const int i = id.right(12).toInt();
        if (!missingFromSearch.contains(i)) artists.append(artist(i, QStringLiteral("Banda %1").arg(i), i % 2 ? "JP" : "US", i % 2 ? "Tokyo" : "Seattle"));
      }
      done(200, QJsonDocument(QJsonObject{{"artists", artists}}));
      return;
    }
    if (url.path() == "/ws/2/artist/") {
      ++nameCalls;
      const QString name = query.section('"', 1, 1);
      const int i = name.section(' ', -1).toInt();
      QJsonArray artists{artist(i, name, "BR", "Recife")};
      if (homonym.contains(i)) artists.append(artist(7000 + i, name, "GB", "Leeds"));
      done(200, QJsonDocument(QJsonObject{{"artists", artists}}));
      return;
    }
    if (url.path().startsWith("/ws/2/artist/")) {
      ++lookupCalls;
      const int i = url.path().right(12).toInt();
      done(200, QJsonDocument(artist(i, QStringLiteral("Banda %1").arg(i), "FI", "Helsinki")));
      return;
    }
    done(400, {});
  }
};

QVariantList artistsFor(Fake &fake, int from, int to) {
  QVariantList out;
  for (int i = from; i < to; ++i) {
    fake.bySpotify.insert(spotify(i), i);
    out << QVariantMap{{"id", spotify(i)}, {"name", QStringLiteral("Banda %1").arg(i)}};
  }
  return out;
}
} // namespace

int main(int argc, char **argv) {
  QCoreApplication app(argc, argv);

  // Respostas de /url: um único resource devolve o objeto; vários, a lista "urls".
  {
    const auto single = ArtistOrigins::parseLinks(QJsonDocument::fromJson(
        R"({"resource":"https://open.spotify.com/artist/abc","relations":[{"artist":{"id":"m1"}}]})"));
    check(single.value("abc") == QStringList{"m1"}, "parseLinks objeto único");
    const auto many = ArtistOrigins::parseLinks(QJsonDocument::fromJson(
        R"({"urls":[{"resource":"https://open.spotify.com/artist/a","relations":[{"artist":{"id":"m1"}},{"artist":{"id":"m2"}}]},{"resource":"https://open.spotify.com/artist/b","relations":[]}]})"));
    check(many.value("a").size() == 2 && many.contains("b") && many.value("b").isEmpty(), "parseLinks lista");
    const QUrl link = ArtistOrigins::linkUrl({"a", "b"});
    check(QUrlQuery(link).allQueryItemValues("resource").size() == 2, "linkUrl com dois resource");
    check(QUrlQuery(ArtistOrigins::aridUrl({"x", "y"})).queryItemValue("query", QUrl::FullyDecoded) == "arid:x OR arid:y", "aridUrl");
  }

  // 74 artistas (o caso relatado): 3 lotes de links + 3 buscas arid, em vez de ~150 pedidos.
  {
    Fake fake;
    fake.unlinked = {3, 40};
    fake.ambiguous = {7};
    fake.homonym = {40};
    fake.missingFromSearch = {12};
    ArtistOrigins origins([&fake](const QUrl &u, auto done, auto alive) { fake(u, done, alive); }, QString());
    origins.request(artistsFor(fake, 0, 74));
    check(fake.linkCalls == 3, "três pedidos de links para 74 artistas");
    check(fake.maxResources == ArtistOrigins::kLinkBatch, "lote de 25 links");
    check(fake.aridCalls == 3, "uma busca arid por lote");
    check(fake.nameCalls == 2, "busca por nome só para os sem link");
    check(fake.lookupCalls == 1, "consulta direta para id fora da busca");
    check(!origins.busy(), "terminou");
    check(origins.origin(spotify(1)).value("country").toString() == "JP", "origem pelo link");
    check(origins.origin(spotify(1)).value("city").toString() == "Tokyo", "cidade pelo begin-area");
    check(origins.origin(spotify(3)).value("country").toString() == "BR", "origem pelo nome único");
    check(origins.origin(spotify(7)).value("known").toBool() && !origins.origin(spotify(7)).contains("country"), "link ambíguo: abster");
    check(origins.origin(spotify(40)).value("known").toBool() && !origins.origin(spotify(40)).contains("country"), "homônimos: abster");
    check(origins.origin(spotify(12)).value("country").toString() == "FI", "id fora do índice: consulta direta");
    check(origins.status() == "Origem e gênero conhecidos para 72 de 74 artistas da fila (MusicBrainz).", "status final");
  }

  // Serviço ocupado: duas novas tentativas resolvem; sem resposta, fica para o próximo pedido.
  {
    Fake fake;
    fake.busyLeft = 2;
    ArtistOrigins origins([&fake](const QUrl &u, auto done, auto alive) { fake(u, done, alive); }, QString());
    origins.request(artistsFor(fake, 100, 110));
    check(origins.origin(spotify(105)).value("country").toString() == "JP", "503 repetido");

    Fake down;
    down.busyLeft = 1000;
    ArtistOrigins offline([&down](const QUrl &u, auto done, auto alive) { down(u, done, alive); }, QString());
    const auto list = artistsFor(down, 200, 204);
    offline.request(list);
    check(down.linkCalls == 0 && !offline.busy(), "sem resposta, sem laço");
    check(offline.status().contains("4 artistas ficaram sem resposta"), "status de falha");
    down.busyLeft = 0;
    offline.request(list);
    check(offline.origin(spotify(201)).value("country").toString() == "JP", "novo pedido tenta de novo");
  }

  // Porcentagem enquanto consulta.
  check(ArtistOrigins::statusText(74, 37, 30, 0, true) == "Origem e gênero (MusicBrainz): 50% · 37 de 74 artistas da fila consultados…", "porcentagem");
  check(ArtistOrigins::statusText(0, 0, 0, 0, true).isEmpty(), "fila vazia");

  if (failures) return 1;
  std::printf("ARTIST_ORIGINS_PASS lotes de 25, arid, nome só sem link, abstenção, 503, porcentagem\n");
  return 0;
}
