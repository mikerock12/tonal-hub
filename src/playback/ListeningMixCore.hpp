#pragma once
#include <string>
#include <vector>
#include <cstdint>
namespace tonal::mix {
struct Track { std::string id,artist,album,genres; int year=0; bool heard=false,artistHeard=false; unsigned themes=0; bool external=false; };
// Fisher-Yates visual (Shake). Até 10.000 posições: a coleção inteira que a tela ordena.
std::vector<int> order(int count,uint32_t seed);
// Faixas da coleção que entram na fila, em ordem de origem. Sem Aleatório ou com a coleção cabendo
// na fila: janela de `max` a partir da escolhida (ou do início, se ela estiver entre as primeiras).
// Com Aleatório numa coleção maior que a fila: a escolhida e `max`-1 outras sorteadas da coleção
// inteira (0.22.1), para o Aleatório não ficar preso às primeiras páginas.
std::vector<int> window(int count,int selected,bool random,uint32_t seed,int max=500);
// Nonnegative indices refer to source; -(n+1) refers to the external pool.
std::vector<int> plan(const std::vector<Track>& source,const std::vector<Track>& pool,int selected,bool random,bool discover,uint32_t seed,bool album=false);
std::vector<std::string> queries(const std::string& genres,int year);
}
