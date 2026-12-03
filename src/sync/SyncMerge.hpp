#pragma once

// Mescla sem perda entre aparelhos (Windows e Android) para o backup no Google Drive.
// Núcleo portátil: sem Qt, sem JVM, sem rede, sem banco. Cada plataforma converte as linhas do
// .tonal-backup v2 em Record, chama merge() e grava o resultado numa transação.
// Regras e motivos: docs/GOOGLE_DRIVE_SYNC_DESIGN.md.

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace tonal::sync {

// Relógio lógico híbrido: ordena mudanças mesmo com relógios desacertados entre aparelhos.
struct Stamp {
    std::int64_t ms = 0;        // relógio de parede (UTC) no momento da mudança
    std::uint32_t counter = 0;  // desempate para mudanças no mesmo milissegundo
    std::string origin;         // ID aleatório do aparelho; último desempate
};
int compare(const Stamp &a, const Stamp &b);
inline bool operator<(const Stamp &a, const Stamp &b) { return compare(a, b) < 0; }
inline bool operator==(const Stamp &a, const Stamp &b) { return compare(a, b) == 0; }

// Gera carimbos monotônicos: nunca volta no tempo e avança ao observar carimbos remotos.
class Clock {
public:
    explicit Clock(std::string origin) : m_last{0, 0, std::move(origin)} {}
    Stamp now(std::int64_t wallMs);
    void observe(const Stamp &remote, std::int64_t wallMs);
    const Stamp &last() const { return m_last; }

private:
    Stamp m_last;
};

enum class Kind {
    Listen,        // sessão de escuta (UUID); união, nunca apagada por idade
    Track,         // metadados de faixa; união, campos vazios preenchidos
    Favorite,      // favorita (faixa ou coleção); mais recente vence, com lápide
    Playlist,      // playlist pessoal; metadados mais recentes, itens em três vias
    Preference,    // preferência sincronizável; mais recente vence
    Draft,         // rascunho do Text to Tonalify; mais recente vence, com lápide
    HistoryClear,  // limpeza explícita do histórico até `fields["before"]` (ms)
};

struct Record {
    Kind kind = Kind::Listen;
    std::string id;
    Stamp stamp;
    bool deleted = false;
    // Campos já serializados pela plataforma (valor JSON como texto). Vazio = ausente.
    std::map<std::string, std::string> fields;
    // Playlists: ocorrências em ordem (repetições preservadas) e a impressão digital dos itens
    // na última sincronização bem-sucedida deste aparelho (base da mescla em três vias).
    std::vector<std::string> items;
    std::string itemsBase;
};

struct Conflict {
    std::string id;           // playlist original
    std::string copyId;       // cópia criada para não perder a outra versão
    std::string copyOrigin;   // aparelho que tinha a versão copiada
};

struct Result {
    std::vector<Record> records;  // estado final, ordenado por (kind, id)
    std::vector<Conflict> conflicts;
    std::size_t added = 0;        // registros que só existiam no remoto
    std::size_t updated = 0;      // registros locais substituídos ou completados
    std::size_t removed = 0;      // removidos por lápide ou limpeza explícita
    std::size_t resurrected = 0;  // exclusões anuladas porque o outro lado tinha mudanças novas
};

// Impressão digital estável dos itens de uma playlist (FNV-1a 64, hexadecimal).
std::string itemsFingerprint(const std::vector<std::string> &items);

// Mescla dois conjuntos. Comutativa no conteúdo: merge(a,b) e merge(b,a) produzem os mesmos
// registros, exceto `itemsBase`, que é contabilidade local (as cópias de conflito têm IDs
// determinísticos, então repetir a mescla nos dois aparelhos converge).
Result merge(const std::vector<Record> &local, const std::vector<Record> &remote);

// Depois de enviar o resultado ao Drive, cada playlist registra a base para a próxima mescla.
void markSynced(std::vector<Record> &records);

// Estado atual de um registro, como a plataforma o leu do banco (sem carimbo).
struct Row {
    Kind kind = Kind::Listen;
    std::string id;
    std::map<std::string, std::string> fields;
    std::vector<std::string> items;
};

// Compara o estado atual com o último estado sincronizado deste aparelho (`base`, com carimbos):
// registro igual mantém o carimbo; novo ou alterado recebe `clock.now(wallMs)`; registro que
// sumiu vira lápide para favoritas, playlists e rascunhos. Escutas e faixas que sumiram não viram
// lápide (só a limpeza explícita do histórico apaga escutas). `base` vazio (reinstalação ou
// primeira sincronização) nunca gera lápides.
std::vector<Record> stampChanges(const std::vector<Row> &current, const std::vector<Record> &base,
                                 Clock &clock, std::int64_t wallMs);

const char *kindName(Kind kind);
bool kindFromName(const std::string &name, Kind &out);

}  // namespace tonal::sync
