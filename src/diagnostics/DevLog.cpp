#include "DevLog.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#else
#include <sys/resource.h>
#endif

namespace tonal::diagnostics {
namespace {
namespace fs = std::filesystem;

fs::path pathOf(const std::string &utf8) {
#ifdef _WIN32
    return fs::path(std::u8string(utf8.begin(), utf8.end()));
#else
    return fs::path(utf8);
#endif
}

char lower(char c) { return c >= 'A' && c <= 'Z' ? char(c + 32) : c; }
bool isAlnum(char c) {
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}
bool isSpace(char c) { return c == ' ' || c == '\t'; }

std::size_t findText(std::string_view text, std::string_view needle, std::size_t from = 0) {
    if (needle.empty() || text.size() < needle.size())
        return std::string_view::npos;
    for (std::size_t i = from; i + needle.size() <= text.size(); ++i) {
        std::size_t n = 0;
        while (n < needle.size() && lower(text[i + n]) == needle[n])
            ++n;
        if (n == needle.size())
            return i;
    }
    return std::string_view::npos;
}

// Troca de [from, to) por `with`.
void cut(std::string &text, std::size_t from, std::size_t to, std::string_view with) {
    text.replace(from, to - from, with);
}

void hideUrls(std::string &text) {
    for (std::string_view scheme : {"https://", "http://", "wss://", "content://", "file://"}) {
        std::size_t at = 0;
        while ((at = findText(text, scheme, at)) != std::string::npos) {
            std::size_t end = at;
            while (end < text.size() && !isSpace(text[end]) && text[end] != '"' && text[end] != '<' &&
                   text[end] != '>' && text[end] != ')')
                ++end;
            cut(text, at, end, "<endereço>");
            at += std::string_view("<endereço>").size();
        }
    }
}

void hideSecrets(std::string &text) {
    static constexpr std::array<std::string_view, 14> keys{
        "access_token", "refresh_token", "id_token", "token", "password", "senha", "authorization",
        "code_verifier", "client_secret", "secret", "api_key", "apikey", "cookie", "bearer"};
    for (auto key : keys) {
        std::size_t at = 0;
        while ((at = findText(text, key, at)) != std::string::npos) {
            std::size_t p = at + key.size();
            bool separated = false;
            while (p < text.size() && (isSpace(text[p]) || text[p] == '"' || text[p] == '\'' ||
                                       text[p] == ':' || text[p] == '=')) {
                separated |= text[p] == ':' || text[p] == '=';
                ++p;
            }
            // "token expirado" é texto comum; "token=abc" e "Bearer abc" não.
            if (!separated && !(key == "bearer" && p > at + key.size())) {
                at += key.size();
                continue;
            }
            std::size_t end = p;
            while (end < text.size() && !isSpace(text[end]) && text[end] != ',' && text[end] != ';' &&
                   text[end] != '}' && text[end] != '"' && text[end] != '\'')
                ++end;
            // "Authorization: Bearer abc": o valor vem depois da palavra.
            if (end > p && findText(std::string_view(text).substr(p, end - p), "bearer") == 0) {
                at = p;
                continue;
            }
            cut(text, p, end, "<oculto>");
            at = p + std::string_view("<oculto>").size();
        }
    }
}

void hideEmails(std::string &text) {
    std::size_t at = 0;
    const auto part = [](char c) { return isAlnum(c) || c == '.' || c == '_' || c == '-' || c == '+' || c == '%'; };
    while ((at = text.find('@', at)) != std::string::npos) {
        std::size_t begin = at, end = at + 1;
        while (begin > 0 && part(text[begin - 1]))
            --begin;
        while (end < text.size() && part(text[end]))
            ++end;
        if (begin == at || text.find('.', at) >= end) {
            ++at;
            continue;
        }
        cut(text, begin, end, "<e-mail>");
        at = begin + std::string_view("<e-mail>").size();
    }
}

void hidePeople(std::string &text) {
    // spotify:user:<conta> e a pasta pessoal do Windows ou do Linux.
    for (std::string_view prefix : {"spotify:user:", ":\\users\\", ":/users/", "/home/"}) {
        std::size_t at = 0;
        while ((at = findText(text, prefix, at)) != std::string::npos) {
            const std::size_t from = at + prefix.size();
            std::size_t end = from;
            while (end < text.size() && text[end] != ':' && text[end] != '\\' && text[end] != '/' &&
                   text[end] != '"' && !(prefix[0] == 's' && isSpace(text[end])))
                ++end;
            cut(text, from, end, "<usuário>");
            at = from + std::string_view("<usuário>").size();
        }
    }
}

void hideLongCodes(std::string &text) {
    const auto part = [](char c) { return isAlnum(c) || c == '_' || c == '-' || c == '+' || c == '='; };
    for (std::size_t at = 0; at < text.size();) {
        if (!part(text[at])) {
            ++at;
            continue;
        }
        std::size_t end = at;
        bool digit = false;
        while (end < text.size() && part(text[end])) {
            digit |= text[end] >= '0' && text[end] <= '9';
            ++end;
        }
        if (end - at >= 32 && digit) {
            cut(text, at, end, "<oculto>");
            end = at + std::string_view("<oculto>").size();
        }
        at = end;
    }
}

void clip(std::string &text, std::size_t limit) {
    if (text.size() <= limit)
        return;
    std::size_t end = limit;
    while (end > 0 && (static_cast<unsigned char>(text[end]) & 0xC0) == 0x80)
        --end;
    text.resize(end);
    text += "…";
}

std::string number(long long value) { return std::to_string(value); }

std::string plural(int n, const char *one, const char *many) {
    return number(n) + " " + (n == 1 ? one : many);
}
}

const char *levelName(Level level) {
    switch (level) {
    case Level::Ok: return "OK";
    case Level::Warn: return "AVISO";
    case Level::Error: return "ERRO";
    case Level::Crash: return "QUEDA";
    default: return "INFO";
    }
}

std::string sanitize(std::string_view source) {
    std::string text(source.substr(0, std::min<std::size_t>(source.size(), 8192)));
    for (char &c : text)
        if (static_cast<unsigned char>(c) < 0x20 || c == 0x7f)
            c = ' ';
    hideUrls(text);
    hideSecrets(text);
    hideEmails(text);
    hidePeople(text);
    hideLongCodes(text);
    const auto first = text.find_first_not_of(' ');
    if (first == std::string::npos)
        return {};
    text = text.substr(first, text.find_last_not_of(' ') - first + 1);
    clip(text, kMaxText);
    return text;
}

Level guessLevel(std::string_view text) {
    for (std::string_view word : {"panicked", " error ", " error]", "fatal", "exception", "falha", "falhou",
                                  "erro ", "erro:", "não foi possível", "não consegui", "interrompida após",
                                  "indisponível", "recusou", "crash=1", "failed to start"})
        if (findText(text, word) != std::string_view::npos)
            return Level::Error;
    for (std::string_view word : {" warn ", "timeout", "recupera", "limite", "bloquead", "ignorad", "sem resposta",
                                  "tente novamente", "tentar novamente", "skipping", "inacess", "recovery"})
        if (findText(text, word) != std::string_view::npos)
            return Level::Warn;
    return Level::Info;
}

// <época em ms> <nível> [<área>] <texto>
std::string formatLine(const Entry &entry) {
    std::string area = sanitize(entry.area.empty() ? "app" : entry.area);
    std::replace(area.begin(), area.end(), ']', ')');
    return number(entry.atMs) + " " + levelName(entry.level) + " [" + area + "] " + sanitize(entry.text) + "\n";
}

bool parseLine(std::string_view line, Entry &out) {
    while (!line.empty() && (line.back() == '\n' || line.back() == '\r'))
        line.remove_suffix(1);
    std::int64_t at = 0;
    const auto time = std::from_chars(line.data(), line.data() + line.size(), at);
    if (time.ec != std::errc() || at <= 0)
        return false;
    line.remove_prefix(std::size_t(time.ptr - line.data()));
    if (line.empty() || line[0] != ' ')
        return false;
    line.remove_prefix(1);
    const auto space = line.find(" [");
    const auto close = line.find("] ", space == std::string_view::npos ? 0 : space);
    if (space == std::string_view::npos || close == std::string_view::npos)
        return false;
    const auto name = line.substr(0, space);
    for (Level level : {Level::Ok, Level::Info, Level::Warn, Level::Error, Level::Crash})
        if (name == levelName(level)) {
            out = {at, level, std::string(line.substr(space + 2, close - space - 2)), std::string(line.substr(close + 2))};
            return true;
        }
    return false;
}

std::string localTime(std::int64_t atMs, int utcOffsetMinutes) {
    std::int64_t seconds = atMs / 1000 + std::int64_t(utcOffsetMinutes) * 60;
    std::int64_t days = seconds / 86400, rest = seconds % 86400;
    if (rest < 0) {
        rest += 86400;
        --days;
    }
    // Dias desde 1970-01-01 para data civil (Howard Hinnant, domínio público).
    days += 719468;
    const std::int64_t era = (days >= 0 ? days : days - 146096) / 146097;
    const auto doe = unsigned(days - era * 146097);
    const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const unsigned mp = (5 * doy + 2) / 153;
    const unsigned day = doy - (153 * mp + 2) / 5 + 1, month = mp < 10 ? mp + 3 : mp - 9;
    const int year = int(yoe + era * 400) + (month <= 2 ? 1 : 0);
    char out[40];
    std::snprintf(out, sizeof out, "%04d-%02u-%02u %02d:%02d:%02d", year, month, day, int(rest / 3600),
                  int(rest / 60 % 60), int(rest % 60));
    return out;
}

Summary summarize(const std::vector<Entry> &entries) {
    Summary out;
    for (const auto &entry : entries) {
        out.ok += entry.level == Level::Ok;
        out.warnings += entry.level == Level::Warn;
        out.errors += entry.level == Level::Error;
        out.crashes += entry.level == Level::Crash;
        out.sessions += entry.area == "sessão" && entry.text.rfind("Aberto", 0) == 0;
    }
    return out;
}

std::string headline(const Summary &summary) {
    std::string out;
    if (summary.healthy()) {
        out = "Tudo bem: nenhuma falha registrada.";
        if (summary.warnings)
            out += " " + plural(summary.warnings, "aviso", "avisos") + ".";
        return out;
    }
    if (summary.crashes)
        out = plural(summary.crashes, "queda ou travamento", "quedas ou travamentos");
    if (summary.errors)
        out += (out.empty() ? "" : ", ") + plural(summary.errors, "erro", "erros");
    if (summary.warnings)
        out += ", " + plural(summary.warnings, "aviso", "avisos");
    return out + ".";
}

std::string toText(const Info &info, const std::vector<Entry> &entries) {
    const Summary summary = summarize(entries);
    std::string out = "\xEF\xBB\xBF" "LOG DE SISTEMA\r\n";   // BOM: o Bloco de Notas antigo lê os acentos
    const auto line = [&](const std::string &text) { out += text + "\r\n"; };
    line("Aplicativo: " + sanitize(info.app));
    line("Sistema: " + sanitize(info.system));
    line("Gerado em: " + localTime(info.nowMs, info.utcOffsetMinutes));
    if (!entries.empty())
        line("Período: " + localTime(entries.front().atMs, info.utcOffsetMinutes) + " até " +
             localTime(entries.back().atMs, info.utcOffsetMinutes));
    line("Eventos: " + number(static_cast<long long>(entries.size())) + " em " + plural(summary.sessions, "abertura", "aberturas"));
    line("");
    line("RESULTADO");
    line(headline(summary));
    line("Este arquivo não leva conta, senha, token, e-mail nem endereço de internet.");
    line("");

    // Problemas iguais juntos, dos mais graves aos mais frequentes.
    struct Group { Level level; std::string area, text; int count = 0; std::int64_t last = 0; };
    std::map<std::string, Group> groups;
    for (const auto &entry : entries) {
        if (entry.level < Level::Warn)
            continue;
        auto &group = groups[std::string(levelName(entry.level)) + entry.area + "\n" + entry.text];
        group.level = entry.level;
        group.area = entry.area;
        group.text = entry.text;
        ++group.count;
        group.last = entry.atMs;
    }
    if (!groups.empty()) {
        std::vector<Group> sorted;
        for (auto &[key, group] : groups)
            sorted.push_back(std::move(group));
        std::stable_sort(sorted.begin(), sorted.end(), [](const Group &a, const Group &b) {
            if (a.level != b.level)
                return a.level > b.level;
            return a.count != b.count ? a.count > b.count : a.last > b.last;
        });
        line("FALHAS E AVISOS");
        for (const auto &group : sorted)
            line(std::string(levelName(group.level)) + " [" + group.area + "] " + group.text + " (" +
                 plural(group.count, "vez", "vezes") + ", última em " + localTime(group.last, info.utcOffsetMinutes) + ")");
        line("");
    }
    line("TODOS OS EVENTOS");
    if (entries.empty())
        line("Nenhum evento registrado ainda.");
    for (const auto &entry : entries)
        line(localTime(entry.atMs, info.utcOffsetMinutes) + " " + levelName(entry.level) + " [" + entry.area + "] " + entry.text);
    return out;
}

std::string fileName(std::string_view app, std::int64_t atMs, int utcOffsetMinutes) {
    std::string stamp = localTime(atMs, utcOffsetMinutes);
    std::replace(stamp.begin(), stamp.end(), ':', '-');
    std::string name;
    for (char c : app)
        name += isAlnum(c) || c == ' ' || c == '.' || c == '-' ? c : '-';
    return "log-dev - " + (name.empty() ? "Tonal" : name) + " - " + stamp + ".txt";
}

// ------------------------------------------------------------------ diário

std::int64_t Journal::steadyMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
std::int64_t Journal::nowMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
}

Journal::~Journal() { close({}); }

bool Journal::isOpen() const {
    std::lock_guard lock(m_mutex);
    return m_open;
}

bool Journal::open(const std::string &directory, const std::string &title, bool *unexpected) {
    if (unexpected)
        *unexpected = false;
    if (directory.empty() || isOpen())
        return false;
    std::error_code error;
    const auto root = pathOf(directory);
    fs::create_directories(root, error);
    if (!fs::is_directory(root, error))
        return false;
    {
        std::lock_guard files(m_fileMutex);
        if (unexpected)
            *unexpected = fs::exists(root / "session.open", error);
        std::ofstream(root / "session.open", std::ios::binary | std::ios::trunc) << nowMs();
    }
    {
        std::lock_guard lock(m_mutex);
        m_directory = directory;
        m_open = true;
        m_stop = false;
        m_beat = steadyMs();
    }
    m_worker = std::thread([this] { run(); });
    add(Level::Info, "sessão", "Aberto: " + title);
    return true;
}

void Journal::close(const std::string &reason) {
    if (!isOpen())
        return;
    if (!reason.empty())
        add(Level::Ok, "sessão", reason);
    {
        std::lock_guard lock(m_mutex);
        m_stop = true;
        m_open = false;
    }
    m_wake.notify_all();
    if (m_worker.joinable())
        m_worker.join();
    if (!reason.empty())
        markClean();
}

void Journal::markClean() {
    std::lock_guard files(m_fileMutex);
    std::error_code error;
    if (!m_directory.empty())
        fs::remove(pathOf(m_directory) / "session.open", error);
}

void Journal::push(Entry entry) {
    // Com m_mutex. Repetições seguidas só aumentam a contagem.
    if (m_last.atMs && m_last.level == entry.level && m_last.area == entry.area && m_last.text == entry.text &&
        entry.atMs - m_last.atMs < 60000) {
        ++m_repeats;
        return;
    }
    if (m_repeats > 0) {
        Entry again = m_last;
        again.atMs = entry.atMs;
        again.level = Level::Info;
        again.text = "Repetido mais " + plural(m_repeats, "vez", "vezes") + ": " + m_last.text;
        m_repeats = 0;
        m_pending.push_back(std::move(again));
    }
    if (m_pending.size() >= kMaxPending) {
        ++m_dropped;
        return;
    }
    if (entry.level >= Level::Warn)
        ++m_healthIssues;
    m_last = entry;
    m_pending.push_back(std::move(entry));
}

void Journal::add(Level level, std::string_view area, std::string_view text) {
    Entry entry{nowMs(), level, std::string(area.substr(0, 40)), std::string(text.substr(0, 2048))};
    {
        std::lock_guard lock(m_mutex);
        if (!m_open)
            return;
        push(std::move(entry));
    }
    m_wake.notify_one();
}

void Journal::addNow(Level level, std::string_view area, std::string_view text) {
    std::vector<Entry> all;
    {
        std::unique_lock lock(m_mutex, std::try_to_lock);
        if (lock.owns_lock()) {
            if (!m_open)
                return;
            all.assign(m_pending.begin(), m_pending.end());
            m_pending.clear();
        }
    }
    all.push_back({nowMs(), level, std::string(area.substr(0, 40)), std::string(text.substr(0, 2048))});
    write(all);
}

void Journal::flush() {
    std::unique_lock lock(m_mutex);
    if (!m_open)
        return;
    m_wake.notify_one();
    m_idle.wait_for(lock, std::chrono::seconds(3), [this] { return m_pending.empty() && !m_busy; });
}

void Journal::watch(bool enabled) {
    {
        std::lock_guard lock(m_mutex);
        m_watch = enabled;
        m_frozen = false;
        m_beat = steadyMs();
    }
    m_wake.notify_one();
}

void Journal::beat() {
    std::int64_t stalled = 0;
    {
        std::lock_guard lock(m_mutex);
        const auto now = steadyMs();
        if (m_frozen)
            stalled = now - m_beat;
        m_frozen = false;
        m_beat = now;
    }
    if (stalled)
        add(Level::Info, "travamento", "A interface voltou a responder depois de " + number(stalled / 1000) + " s");
}

void Journal::health(bool playing, std::int64_t underruns) {
    std::int64_t played = 0, broken = 0, issues = 0;
    {
        std::lock_guard lock(m_mutex);
        const auto now = steadyMs();
        const auto elapsed = m_healthAt ? now - m_healthAt : 0;
        m_healthAt = now;
        if (playing && elapsed > 0 && elapsed < 5 * 60 * 1000)
            m_healthPlayed += elapsed;
        // O contador do motor recomeça quando ele reinicia.
        if (m_healthUnderruns >= 0 && underruns > m_healthUnderruns)
            broken = underruns - m_healthUnderruns;
        m_healthUnderruns = underruns;
        if (!broken && m_healthPlayed >= kHealthMs) {
            played = m_healthPlayed;
            issues = m_healthIssues;
            m_healthPlayed = 0;
            m_healthIssues = 0;
        }
    }
    if (broken)
        add(Level::Warn, "áudio", "Áudio interrompido por falta de dados: " + plural(int(broken), "vez", "vezes") + " no último minuto");
    else if (played && !issues)
        add(Level::Ok, "áudio", "Tudo bem: " + number(played / 60000) + " min tocando sem falhas");
    else if (played)
        add(Level::Info, "áudio", number(played / 60000) + " min tocando, com " + plural(int(issues), "aviso ou falha", "avisos ou falhas") + " no período");
}

void Journal::write(const std::vector<Entry> &entries) {
    if (entries.empty())
        return;
    std::lock_guard files(m_fileMutex);
    std::error_code error;
    const auto file = pathOf(m_directory) / "system.log";
    if (fs::file_size(file, error) > kMaxFileBytes && !error) {
        auto old = file;
        old += ".1";
        fs::remove(old, error);
        fs::rename(file, old, error);
    }
    std::ofstream out(file, std::ios::binary | std::ios::app);
    for (const auto &entry : entries)
        out << formatLine(entry);
}

void Journal::run() {
#ifdef _WIN32
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
#else
    setpriority(PRIO_PROCESS, 0, 10);
#endif
    std::unique_lock lock(m_mutex);
    auto checked = steadyMs();
    while (true) {
        if (m_pending.empty() && !m_stop) {
            if (m_watch)
                m_wake.wait_for(lock, std::chrono::milliseconds(std::clamp<std::int64_t>(m_freezeMs / 2, 20, 2000)));
            else
                m_wake.wait(lock, [this] { return m_stop || m_watch || !m_pending.empty(); });
        }
        const auto now = steadyMs();
        if (now - checked > m_freezeMs) {
            // Esta thread também ficou parada: o computador dormiu, não foi a interface.
            m_beat = std::max(m_beat, now);
        }
        checked = now;
        if (m_watch && !m_frozen && now - m_beat > m_freezeMs) {
            m_frozen = true;
            push({nowMs(), Level::Crash, "travamento", "Interface sem responder há " + number((now - m_beat) / 1000) + " s"});
        }
        std::vector<Entry> batch(std::make_move_iterator(m_pending.begin()), std::make_move_iterator(m_pending.end()));
        m_pending.clear();
        if (m_dropped > 0) {
            batch.push_back({nowMs(), Level::Info, "log", plural(m_dropped, "evento descartado", "eventos descartados") + " por excesso"});
            m_dropped = 0;
        }
        m_busy = !batch.empty();
        const bool stop = m_stop;
        lock.unlock();
        write(batch);
        lock.lock();
        m_busy = false;
        if (m_pending.empty())
            m_idle.notify_all();
        if (stop && m_pending.empty())
            return;
        // Vários eventos juntos numa só gravação, em vez de abrir o arquivo a cada linha.
        if (!m_stop && !batch.empty())
            m_wake.wait_for(lock, std::chrono::milliseconds(150), [this] { return m_stop; });
        checked = steadyMs();
    }
}

std::vector<Entry> Journal::read(std::size_t limit) {
    flush();
    std::vector<Entry> out;
    std::string directory;
    {
        std::lock_guard lock(m_mutex);
        directory = m_directory;
    }
    if (directory.empty())
        return out;
    std::lock_guard files(m_fileMutex);
    for (const char *name : {"system.log.1", "system.log"}) {
        std::ifstream in(pathOf(directory) / name, std::ios::binary);
        std::string line;
        Entry entry;
        while (std::getline(in, line))
            if (parseLine(line, entry))
                out.push_back(entry);
    }
    if (limit && out.size() > limit)
        out.erase(out.begin(), out.end() - std::ptrdiff_t(limit));
    return out;
}

void Journal::clear() {
    flush();
    {
        std::lock_guard files(m_fileMutex);
        std::error_code error;
        fs::remove(pathOf(m_directory) / "system.log.1", error);
        fs::remove(pathOf(m_directory) / "system.log", error);
    }
    add(Level::Info, "log", "Registro anterior apagado a pedido");
}
}
