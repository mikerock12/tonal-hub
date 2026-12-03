#pragma once
// Nome e descrição de playlist para o PUT /playlists/{id} do Spotify, iguais no Windows e no Android.
// O Spotify devolve a descrição com entidades HTML (&amp;, &#x27;, &#x2F;) e às vezes com tags; ao
// editar, o texto volta limpo. Quebras de linha e caracteres de controle viram espaço: o Spotify não
// os mostra e a edição com eles foi recusada com HTTP 400 (captura do usuário, 0.20.0).
#include <string>
#include <string_view>

namespace tonal::playlist::details {

constexpr std::size_t kNameMax = 100;         // limite do diálogo de edição
constexpr std::size_t kDescriptionMax = 300;  // limite documentado do Spotify para a descrição

// Texto exibido: entidades HTML decodificadas, tags removidas, espaços normalizados.
std::string displayText(std::string_view raw);
// Texto que pode ir ao Spotify: displayText, uma linha só, até `limit` caracteres (pontos de código).
std::string cleanLine(std::string_view text, std::size_t limit);

}  // namespace tonal::playlist::details
