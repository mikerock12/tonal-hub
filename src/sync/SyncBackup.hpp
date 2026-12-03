#pragma once

// Ponte entre o .tonal-backup v2 (o mesmo no Windows e no Android) e a mescla por registro.
// A plataforma exporta o backup v2 da base atual, chama synchronize() com os arquivos baixados
// do Drive e, se `restore` vier verdadeiro, grava `backup` num arquivo temporário e usa a
// restauração transacional que já existe. Núcleo portátil: sem Qt, sem JVM, sem rede, sem banco.

#include "sync/SyncMerge.hpp"

#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace tonal::sync {

// Preferências que ficam só neste aparelho (época da biblioteca, cotas diárias, caminhos de
// arquivos, caches e o próprio estado da sincronização). Todas as outras viajam, inclusive
// chaves criadas em versões futuras.
bool isLocalPreference(const std::string &key);

// Estado atual lido de um backup v2.
struct Snapshot {
    std::string module;                              // "tonalify" ou "indie"
    std::vector<Row> rows;                           // registros sincronizáveis
    std::map<std::string, std::string> localPrefs;   // chave -> JSON, ficam neste aparelho
    std::vector<std::string> favoriteOrder;          // ids de registro na ordem local
    std::vector<std::string> playlistOrder;
    std::int64_t firstListenAt = 0;                  // menor início de escuta (ms), 0 se nenhuma
};

bool readBackup(std::string_view text, Snapshot &out, std::string &error);

// Gera um backup v2 completo (cabeçalho, linhas em ordem de tabela, rodapé com contagens e
// SHA-256) com os registros mesclados e as preferências locais deste aparelho.
std::string writeBackup(const std::vector<Record> &records, const Snapshot &local);

std::string sha256Hex(std::string_view data);

struct SyncRequest {
    std::string module;
    std::string origin;                 // ID aleatório deste aparelho
    std::int64_t wallMs = 0;
    std::string localBackup;            // backup v2 da base atual
    std::string base;                   // último arquivo enviado por este aparelho ("" = primeiro)
    std::string lastHistoryEpoch;       // historyEpoch na última sincronização ("" = desconhecido)
    std::vector<std::string> remotes;   // arquivos dos outros aparelhos
};

struct SyncReport {
    bool ok = false;
    std::string error;
    bool restore = false;      // a base local precisa receber `backup`
    std::string backup;        // backup v2 mesclado (só quando restore)
    std::string upload;        // arquivo deste aparelho para o Drive e nova base
    std::string historyEpoch;  // guardar para a próxima sincronização
    std::size_t devices = 0;   // arquivos remotos aceitos
    std::size_t rejected = 0;  // arquivos remotos recusados (corrompidos ou de outro módulo)
    std::size_t added = 0;     // registros que chegaram de outros aparelhos
    std::size_t changed = 0;   // registros locais alterados pela mescla
    std::size_t removed = 0;   // registros removidos por exclusão feita em outro aparelho
    std::size_t conflicts = 0; // playlists copiadas por edição nos dois lados
};

SyncReport synchronize(const SyncRequest &request);

}  // namespace tonal::sync
