#pragma once

// Arquivo de sincronização de um aparelho (tonal-sync/v1/<modulo>/device-<origin>.tonal-sync).
// Uma linha JSON por registro, cabeçalho e rodapé com a contagem. A plataforma comprime com gzip
// e confere/grava o SHA-256 do arquivo inteiro no index.json (Qt QCryptographicHash, Java
// MessageDigest). Núcleo portátil: sem Qt, sem JVM, sem rede.
//
//   {"format":"tonal-sync","version":1,"origin":"<aparelho>","records":N}
//   {"k":"listen","id":"...","ms":0,"c":0,"o":"...","d":false,"f":{...},"i":[...],"b":"..."}
//   {"end":true,"records":N}
//
// Campos (`f`) chegam e saem como texto JSON já serializado pela plataforma. Campo vazio é
// ausente e não é gravado. Um valor que não seja JSON válido é gravado como texto JSON, para o
// arquivo nunca ficar ilegível.

#include "sync/SyncMerge.hpp"

#include <cstddef>
#include <string>
#include <vector>

namespace tonal::sync {

struct CodecLimits {
    std::size_t maxBytes = 64u * 1024u * 1024u;  // mesmo teto do backup JSON
    std::size_t maxRecords = 500000;
    std::size_t maxItems = 20000;                // itens por playlist
};

std::string serialize(const std::vector<Record> &records, const std::string &origin);

struct Parsed {
    bool ok = false;
    std::string error;   // motivo curto, sem conteúdo do arquivo
    std::string origin;
    std::vector<Record> records;
};

// Recusa o arquivo inteiro se algo estiver errado (truncado, contagem diferente, tipo
// desconhecido, limite excedido): um arquivo parcial nunca entra na mescla.
Parsed parse(const std::string &text, const CodecLimits &limits = {});

// Valida um texto JSON completo (um valor, espaços em volta permitidos).
bool isJson(const std::string &text);

}  // namespace tonal::sync
