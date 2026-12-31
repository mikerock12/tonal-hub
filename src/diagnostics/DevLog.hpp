#pragma once
#include "DevNote.hpp"
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

// 0.29.0: log de sistema do Tonalify e do IndieTonal (Configurações → Logs dev).
// Núcleo portátil, sem Qt nem JVM: formato, limpeza de dados pessoais, arquivo e vigia de
// travamento são os mesmos no Windows e no Android. Ver docs/DEV_LOGS_0290.md.
//
// Quem registra só copia um texto curto para uma fila limitada; uma única thread de prioridade
// baixa grava. O arquivo é privado do app, fica fora do backup e só sai pelo seletor de arquivos.
namespace tonal::diagnostics {

inline constexpr std::size_t kMaxText = 600;               // por evento
inline constexpr std::size_t kMaxPending = 256;            // na fila; o excesso é contado
inline constexpr std::size_t kMaxFileBytes = 512 * 1024;   // por arquivo; guarda o atual e o anterior
inline constexpr std::int64_t kFreezeMs = 5000;            // interface sem responder
inline constexpr std::int64_t kHealthMs = 10 * 60 * 1000;  // resumo "tudo bem" durante a reprodução

struct Entry {
    std::int64_t atMs = 0;   // época Unix
    Level level = Level::Info;
    std::string area, text;
};

struct Info {
    std::string app;      // "Tonalify 0.29.0"
    std::string system;   // "Windows 10 Pro 19045" / "Android 15 (API 35), POCO X7 Pro"
    int utcOffsetMinutes = 0;
    std::int64_t nowMs = 0;
};

struct Summary {
    int ok = 0, warnings = 0, errors = 0, crashes = 0, sessions = 0;
    bool healthy() const { return errors == 0 && crashes == 0; }
};

const char *levelName(Level level);              // OK, INFO, AVISO, ERRO, QUEDA
std::string sanitize(std::string_view text);     // uma linha, sem endereço, credencial, e-mail ou pasta pessoal
Level guessLevel(std::string_view text);         // para mensagens soltas do motor e da interface
std::string formatLine(const Entry &entry);
bool parseLine(std::string_view line, Entry &out);
std::string localTime(std::int64_t atMs, int utcOffsetMinutes);   // "2026-12-30 21:04:05"

Summary summarize(const std::vector<Entry> &entries);
std::string headline(const Summary &summary);    // "Tudo bem: nenhuma falha registrada." ou a contagem
std::string toText(const Info &info, const std::vector<Entry> &entries);
std::string fileName(std::string_view app, std::int64_t atMs, int utcOffsetMinutes);

class Journal {
public:
    Journal() = default;
    ~Journal();
    Journal(const Journal &) = delete;
    Journal &operator=(const Journal &) = delete;

    // Abre a pasta do módulo e começa uma sessão. `unexpected` recebe true quando a anterior não
    // foi encerrada por close(): no Windows é queda; no Android o sistema costuma encerrar apps.
    bool open(const std::string &directory, const std::string &title, bool *unexpected = nullptr);
    // Encerramento normal. Sem isto, a próxima abertura avisa que a sessão foi interrompida.
    void close(const std::string &reason);
    // O sistema avisou que vai encerrar: se o processo for finalizado agora, não é queda.
    void markClean();
    bool isOpen() const;

    void add(Level level, std::string_view area, std::string_view text);
    // Grava já, na thread de quem chama: só para o tratamento de exceção fatal.
    void addNow(Level level, std::string_view area, std::string_view text);
    void flush();

    // Vigia da interface: beat() a cada poucos segundos na thread da janela, enquanto visível.
    void watch(bool enabled);
    void beat();

    // Chamado cerca de uma vez por minuto com o contador de interrupções do áudio.
    void health(bool playing, std::int64_t underruns);

    std::vector<Entry> read(std::size_t limit = 0);   // do mais antigo ao mais novo; 0 = tudo
    void clear();

    void setFreezeMsForTests(std::int64_t ms) { m_freezeMs = ms; }

private:
    void run();
    void write(const std::vector<Entry> &entries);
    void push(Entry entry);
    static std::int64_t steadyMs();
    static std::int64_t nowMs();

    mutable std::mutex m_mutex;      // fila e estado
    std::mutex m_fileMutex;          // arquivos
    std::condition_variable m_wake, m_idle;
    std::deque<Entry> m_pending;
    std::thread m_worker;
    std::string m_directory;
    bool m_open = false, m_stop = false, m_busy = false;
    int m_dropped = 0;
    Entry m_last;                    // repetições seguidas viram uma linha com a contagem
    int m_repeats = 0;
    bool m_watch = false, m_frozen = false;
    std::int64_t m_beat = 0, m_freezeMs = kFreezeMs;
    std::int64_t m_healthAt = 0, m_healthPlayed = 0, m_healthUnderruns = -1, m_healthIssues = 0;
};
}
