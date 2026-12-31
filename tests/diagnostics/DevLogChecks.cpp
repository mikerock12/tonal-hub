// Verificações portáteis do log de sistema (Logs dev), sem Qt nem JVM.
#include "diagnostics/DevLog.hpp"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <thread>

using namespace tonal::diagnostics;
namespace fs = std::filesystem;

static int checks = 0, failures = 0;
static void require(bool ok, const char *what) {
    ++checks;
    if (!ok) {
        ++failures;
        std::cerr << "FALHOU: " << what << "\n";
    }
}
static bool has(const std::string &text, const char *part) { return text.find(part) != std::string::npos; }
static int count(const std::vector<Entry> &all, Level level, const char *part) {
    int n = 0;
    for (const auto &e : all)
        n += e.level == level && has(e.text, part);
    return n;
}
static void sleepMs(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }

int main() {
    // 1. Nada pessoal ou secreto chega ao arquivo.
    const auto s = sanitize("GET https://api.spotify.com/v1/me?x=1 Authorization: Bearer abc.def-1 access_token=\"zzz9\"\nfim");
    require(!has(s, "spotify.com") && !has(s, "abc.def") && !has(s, "zzz9") && !has(s, "\n") && has(s, "fim"), "endereço e credenciais ocultos");
    require(!has(sanitize("conta fulano.silva@gmail.com entrou"), "fulano"), "e-mail oculto");
    require(!has(sanitize("C:\\Users\\Fulano de Tal\\AppData\\x.log"), "Fulano") && has(sanitize("C:\\Users\\Fulano de Tal\\AppData\\x.log"), "AppData"), "pasta pessoal oculta");
    require(!has(sanitize("spotify:user:fulano123:playlist:abc"), "fulano"), "conta Spotify oculta");
    require(!has(sanitize("id 0123456789abcdef0123456789abcdef01"), "0123456789abcdef"), "código longo oculto");
    require(has(sanitize("spotify:track:4uLU6hMCjMI75M1A2tKUQC"), "4uLU6hMCjMI75M1A2tKUQC"), "faixa continua identificável");
    require(sanitize("token expirado") == "token expirado", "texto comum preservado");
    require(sanitize("Bearer segredo123") == "Bearer <oculto>", "bearer solto");
    const auto big = sanitize(std::string(599, 'a') + "ção e mais texto");
    require(big.size() <= kMaxText + 3 && has(big, "…"), "limite por evento sem partir acento");

    // 2. Formato de ida e volta.
    Entry e{1798675445000, Level::Warn, "motor", "Recuperação 1"}, back;
    require(parseLine(formatLine(e), back) && back.atMs == e.atMs && back.level == e.level && back.area == e.area && back.text == e.text, "linha lida como foi escrita");
    require(!parseLine("lixo", back) && !parseLine("123 NADA [x] y", back) && !parseLine("", back), "linha inválida recusada");
    require(localTime(0, 0) == "1970-01-01 00:00:00" && localTime(1709164800000, 0) == "2024-02-29 00:00:00" && localTime(1798675445000, -180) == "2026-12-30 21:04:05", "data local");

    // 3. Nível de mensagens soltas.
    require(guessLevel("[2026 ERROR librespot] x") == Level::Error && guessLevel("Não foi possível abrir") == Level::Error, "erros reconhecidos");
    require(guessLevel("Audio key response timeout") == Level::Warn && guessLevel("Recuperação 1: rede") == Level::Warn, "avisos reconhecidos");
    require(guessLevel("Reproduzindo") == Level::Info, "estado normal é informação");

    // 4. Relatório.
    std::vector<Entry> all{{1000, Level::Info, "sessão", "Aberto: Tonalify"}, {2000, Level::Ok, "áudio", "Tudo bem"}};
    require(headline(summarize(all)) == "Tudo bem: nenhuma falha registrada.", "tudo bem sem falhas");
    all.push_back({3000, Level::Warn, "api", "HTTP 429"});
    require(has(headline(summarize(all)), "Tudo bem") && has(headline(summarize(all)), "1 aviso."), "aviso não vira falha");
    all.push_back({4000, Level::Error, "motor", "x"});
    all.push_back({5000, Level::Error, "motor", "x"});
    all.push_back({6000, Level::Crash, "travamento", "y"});
    require(headline(summarize(all)) == "1 queda ou travamento, 2 erros, 1 aviso.", "contagem de falhas");
    const auto text = toText({"Tonalify 0.29.0", "Windows", 0, 7000}, all);
    require(has(text, "ERRO [motor] x (2 vezes") && text.find("QUEDA [travamento]") < text.find("ERRO [motor]") && has(text, "em 1 abertura"), "falhas agrupadas e ordenadas");
    require(has(toText({"A", "B", 0, 1}, {}), "Nenhum evento"), "relatório vazio");
    require(fileName("Tonalify 0.29.0", 1798675445000, -180) == "log-dev - Tonalify 0.29.0 - 2026-12-30 21-04-05.txt", "nome do arquivo");

    // 5. Diário em disco.
    const auto root = fs::temp_directory_path() / "tonal-devlog-checks";
    fs::remove_all(root);
    bool unexpected = true;
    {
        Journal j;
        require(!j.isOpen(), "fechado antes de abrir");
        j.add(Level::Error, "x", "ignorado");
        require(j.open(root.string(), "Teste 1", &unexpected) && !unexpected, "primeira abertura é normal");
        require(!j.open(root.string(), "Teste 1"), "não abre duas vezes");
        for (int i = 0; i < 5; ++i)
            j.add(Level::Warn, "api", "mesma falha");
        j.add(Level::Info, "motor", "pronto");
        const auto read = j.read();
        require(count(read, Level::Warn, "mesma falha") == 1 && count(read, Level::Info, "Repetido mais 4 vezes") == 1, "repetição agrupada");
        require(count(read, Level::Error, "ignorado") == 0 && count(read, Level::Info, "Aberto: Teste 1") == 1, "sessão registrada");
        j.close("Encerrado normalmente");
        require(!j.isOpen(), "encerrado");
    }
    {
        Journal j;
        require(j.open(root.string(), "Teste 2", &unexpected) && !unexpected, "encerramento normal reconhecido");
        j.addNow(Level::Crash, "queda", "Exceção");
        require(count(j.read(), Level::Crash, "Exceção") == 1, "queda gravada na hora");
        j.close({});   // como um processo que morreu
    }
    {
        Journal j;
        require(j.open(root.string(), "Teste 3", &unexpected) && unexpected, "sessão interrompida reconhecida");

        // Travamento: a interface para de bater e depois volta.
        j.setFreezeMsForTests(1000);
        j.watch(true);
        for (int i = 0; i < 8; ++i) {
            j.beat();
            sleepMs(200);
        }
        require(count(j.read(), Level::Crash, "sem responder") == 0, "interface viva não é travamento");
        sleepMs(2500);
        j.beat();
        auto read = j.read();
        require(count(read, Level::Crash, "sem responder") == 1 && count(read, Level::Info, "voltou a responder") == 1, "travamento registrado uma vez, com a volta");
        j.watch(false);
        sleepMs(1600);
        require(count(j.read(), Level::Crash, "sem responder") == 1, "sem vigia com a janela oculta");

        // Interrupções de áudio.
        j.health(true, 3);
        j.health(true, 3);
        j.health(true, 5);
        j.health(true, 0);
        read = j.read();
        require(count(read, Level::Warn, "2 vezes no último minuto") == 1, "só as interrupções novas contam");

        // Limites: fila cheia não bloqueia quem registra, arquivo gira.
        const auto start = std::chrono::steady_clock::now();
        for (int i = 0; i < 20000; ++i)
            j.add(Level::Info, "carga", "evento " + std::to_string(i) + std::string(300, 'x'));
        const auto spent = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
        require(spent < 2000, "registrar não espera o disco");
        require(count(j.read(), Level::Info, "por excesso") >= 1, "descarte contado");
        std::string line;
        for (int i = 0; i < 140; ++i)
            line += " abc";
        for (int round = 0; round < 12; ++round) {
            for (int i = 0; i < 250; ++i)
                j.add(Level::Info, "carga", std::to_string(round) + "/" + std::to_string(i) + line);
            j.flush();
        }
        require(fs::exists(root / "system.log.1") && fs::file_size(root / "system.log") < kMaxFileBytes + 400 * 1024, "arquivo limitado");
        require(j.read(10).size() == 10, "leitura limitada");
        j.clear();
        read = j.read();
        require(read.size() == 1 && has(read[0].text, "apagado"), "apagar deixa só o aviso");
        j.close("Encerrado");
    }
    fs::remove_all(root);
    std::cout << (failures ? "DEV_LOG_CHECKS_FAIL " : "DEV_LOG_CHECKS_PASS ") << checks << " checks, " << failures << " failures\n";
    return failures ? 1 : 0;
}
