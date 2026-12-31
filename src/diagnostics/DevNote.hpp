#pragma once
#include <atomic>

// Ponto de entrada do log de sistema (Logs dev). Sem dependência de compilação: enquanto nenhum
// diário estiver instalado (testes, ferramentas), note() não faz nada. Nunca chamar no callback PCM.
namespace tonal::diagnostics {

enum class Level { Ok = 0, Info = 1, Warn = 2, Error = 3, Crash = 4 };

using Sink = void (*)(Level level, const char *area, const char *text);
inline std::atomic<Sink> activeSink{nullptr};

inline void note(Level level, const char *area, const char *text) {
    if (const Sink sink = activeSink.load(std::memory_order_acquire))
        sink(level, area, text);
}
}
