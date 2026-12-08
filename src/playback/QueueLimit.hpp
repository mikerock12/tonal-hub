#pragma once
#include <algorithm>
#include <string>

// 0.20.0: teto único da fila de reprodução do Tonalify (Windows e Android, pelo JNI).
//
// 500 entradas, contando a música atual. É o mesmo teto que o motor local, a edição transacional
// (editqueue/requeue), a Descoberta 2+1 e o Jam já respeitam desde a 0.16.0: cada edição reenvia a
// fila inteira ao motor e redesenha a lista, e 500 faixas (~30 h de música) mantêm essa edição e a
// janela da fila leves num celular. Acima disso o app adiciona só o que cabe e avisa.
// Ver docs/PLAYLIST_EXPORT_QUEUE_0200.md.
namespace tonal::playback {

inline constexpr int kQueueMaxEntries = 500;

struct QueueFit {
    int accepted = 0;   // quantas das pedidas entram
    int rejected = 0;   // quantas ficaram de fora pelo teto
    int free = 0;       // vagas antes de adicionar
};

// current: entradas já na fila (inclui a atual); requested: quantas a pessoa pediu para adicionar.
constexpr QueueFit fitQueue(int current, int requested, int maxEntries = kQueueMaxEntries) {
    const int free = (std::max)(0, maxEntries - (std::max)(0, current));
    const int wanted = (std::max)(0, requested);
    const int accepted = (std::min)(free, wanted);
    return {accepted, wanted - accepted, free};
}

// Aviso mostrado quando o teto corta um pedido. Vazio se tudo coube.
inline std::string queueLimitMessage(int added, int requested, int maxEntries = kQueueMaxEntries) {
    if (requested <= 0 || added >= requested)
        return {};
    const std::string limit = std::to_string(maxEntries);
    const std::string advice = "Remova músicas da fila ou limpe a fila para adicionar mais.";
    if (added <= 0)
        return "A fila já está no limite de " + limit + " músicas. Nenhuma música foi adicionada. " + advice;
    return "Limite de " + limit + " músicas na fila excedido: " + std::to_string(added) + " de " +
           std::to_string(requested) + (requested == 1 ? " música adicionada. " : " músicas adicionadas. ") + advice;
}

// Aviso de sucesso quando tudo coube.
inline std::string queueAddedMessage(int added) {
    if (added <= 0)
        return {};
    return added == 1 ? "Música adicionada à fila." : std::to_string(added) + " músicas adicionadas à fila.";
}

} // namespace tonal::playback
