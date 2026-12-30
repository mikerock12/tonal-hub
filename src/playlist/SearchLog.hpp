#pragma once
#include <string>
#include <vector>

// 0.27.0: log da busca do Text to Tonalify, em TXT, para baixar no celular ou no computador.
// Núcleo portátil, sem Qt, JVM, rede ou relógio: Windows e Android só preenchem as linhas e gravam
// os bytes devolvidos aqui, então o arquivo sai igual nas duas plataformas. Ver
// docs/TEXT_SEARCH_LOG_0270.md. Não recebe conta, token, aparelho ou identificador do rascunho.
namespace tonal::playlist::searchlog {

struct Candidate {
    std::string title, artist, album, year, uri;
    std::string label;    // "Versão alternativa", "Artista errado"...
    std::string reason;   // por que foi aceita, separada ou recusada
};

struct Row {
    std::string artist, title, original;   // como a busca leu e a linha colada
    std::string section;                   // seção da revisão (TextPlaylistImport::sectionOf / TextPlaylistWizard.section)
    std::string code, status, reason;      // código da decisão, rótulo mostrado e motivo
    std::vector<std::string> trace;        // consultas feitas (Lookup::trace); vazio em rascunhos antigos
    std::vector<Candidate> candidates;     // na ordem da revisão
    int choice = -1;                       // índice em candidates; -1 = nenhuma
    bool manual = false;                   // escolhida ou ignorada pela pessoa (UserOverride)
};

struct Info {
    std::string list;        // nome da lista ou do rascunho; vazio se não houver
    std::string app;         // "Tonalify 0.27.0 (Android)"
    std::string createdAt;   // data local já formatada pela plataforma
    int requests = 0;        // consultas ao Spotify nesta sessão de revisão
    int limited = 0;         // respostas HTTP 429 nesta sessão
};

inline constexpr std::size_t kMaxCandidates = 3;   // resultados mais próximos por música pendente

std::string toText(const Info &info, const std::vector<Row> &rows);
// "log-busca - <lista> - <carimbo>.txt", sem caracteres proibidos no Windows ou no Android.
std::string fileName(const std::string &list, const std::string &stamp);
}
