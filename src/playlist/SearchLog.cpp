#include "playlist/SearchLog.hpp"
#include "playlist/PlaylistExport.hpp"

#include <algorithm>
#include <array>
#include <string_view>

namespace tonal::playlist::searchlog {
namespace {
using exporting::oneLine;
constexpr std::string_view kEnd = "\r\n";

struct Section {
    std::string_view key, title, hint;
};
// Primeiro o que impede fechar a playlist. As chaves são as mesmas da tela de revisão.
constexpr std::array<Section, 14> kSections{{
    {"notFound", "NÃO ENCONTRADAS", "Confira a grafia em Editar busca ou troque por outra música."},
    {"wrongArtist", "SÓ COM OUTROS ARTISTAS",
     "Existe música com esse título, mas com outro nome de artista. Se for o mesmo artista, fixe o perfil em Gravações; senão, confira o nome em Editar busca ou troque por outra música."},
    {"unavailable", "INDISPONÍVEIS NA REGIÃO DA CONTA", "O Spotify tem a gravação, mas não a libera para esta conta. Troque por outra gravação ou música."},
    {"alternate", "SÓ EM OUTRA VERSÃO", "Só há ao vivo, remix, acústica ou outra versão. Aceite em Gravações ou troque por outra música."},
    {"ambiguous", "ARTISTA COM MAIS DE UM CADASTRO", "Escolha o cadastro certo em Gravações."},
    {"equivalent", "PARECIDAS, FALTA CONFIRMAR", "Abra Gravações e confirme se é a música pedida."},
    {"deep", "BUSCA RÁPIDA NÃO ACHOU", "Só a primeira consulta foi feita. Use Investigar pendências, que tenta outras grafias, antes de trocar."},
    {"error", "BUSCA INCOMPLETA OU COM ERRO", "Não quer dizer que a música não existe. Use Tentar de novo ou Buscar profundamente."},
    {"waiting", "AINDA NÃO BUSCADAS", "Use Buscar pendentes."},
    {"duplicate", "JÁ ESTÃO NA PLAYLIST", "Marque para repetir de propósito."},
    {"ignored", "IGNORADAS POR VOCÊ", ""},
    {"replaced", "SUBSTITUÍDAS POR VOCÊ", ""},
    {"selected", "ENCONTRADAS E SELECIONADAS", ""},
    {"other", "OUTRAS", ""},
}};

std::string_view sectionKey(const Row &row) {
    for (const auto &s : kSections)
        if (s.key == row.section)
            return s.key;
    return "other";
}
// Mesma conta de "pendentes" da tela: tudo que não está selecionado, ignorado ou substituído.
bool pending(const Row &row) {
    const auto key = sectionKey(row);
    return key != "selected" && key != "ignored" && key != "replaced";
}
// Pendências que podem precisar de outra música; as demais só esperam busca ou são repetições.
bool replaceable(const Row &row) {
    const auto key = sectionKey(row);
    return pending(row) && key != "waiting" && key != "duplicate";
}
// O que resolve cada pendência da busca rápida depende da causa: nome do artista ou texto sem resultado.
std::string_view advice(const Row &row) {
    if (sectionKey(row) != "deep")
        return {};
    return row.candidates.empty() ? "Nada veio na primeira consulta. Investigar pendências tenta outras grafias do artista e do título; Editar busca corrige o texto."
                                  : "Há resultados com outro nome de artista. Se for o mesmo artista, fixe o perfil em Gravações, sem nova consulta.";
}
std::string reference(const Row &row) {
    const auto artist = oneLine(row.artist), title = oneLine(row.title);
    return artist.empty() ? title : artist + " - " + title;
}
std::string describe(const Candidate &c) {
    std::string out = oneLine(c.artist) + " - " + oneLine(c.title);
    const auto album = oneLine(c.album), year = oneLine(c.year);
    if (!album.empty())
        out += " (" + album + (year.empty() ? "" : ", " + year) + ")";
    return out;
}
void line(std::string &out, std::string_view text) {
    out += text;
    out += kEnd;
}
void heading(std::string &out, std::string_view title, std::size_t count, std::string_view hint) {
    line(out, "");
    line(out, "=== " + std::string(title) + " (" + std::to_string(count) + ") ===");
    if (!hint.empty())
        line(out, hint);
}
void candidate(std::string &out, const Candidate &c) {
    line(out, "     - " + describe(c));
    const auto label = oneLine(c.label), reason = oneLine(c.reason);
    if (!label.empty() || !reason.empty())
        line(out, "       " + label + (label.empty() || reason.empty() ? "" : ": ") + reason);
    if (const auto url = exporting::spotifyUrl(c.uri); !url.empty())
        line(out, "       " + url);
}
void detail(std::string &out, const Row &row, std::size_t number) {
    line(out, "");
    line(out, std::to_string(number) + ". " + reference(row));
    const auto original = oneLine(row.original), status = oneLine(row.status), reason = oneLine(row.reason), code = oneLine(row.code);
    if (!original.empty() && original != reference(row))
        line(out, "   Linha colada: " + original);
    line(out, "   Resultado: " + (status.empty() ? std::string("sem resultado") : status) + (code.empty() ? "" : " [" + code + "]"));
    if (!reason.empty())
        line(out, "   Motivo: " + reason);
    if (const auto tip = advice(row); !tip.empty())
        line(out, "   O que fazer: " + std::string(tip));
    if (!row.trace.empty()) {
        line(out, "   O que foi consultado:");
        for (const auto &step : row.trace)
            if (const auto text = oneLine(step); !text.empty())
                line(out, "     - " + text);
    } else if (sectionKey(row) != "waiting") {
        line(out, "   O que foi consultado: sem registro (busca feita antes da versão 0.27.0).");
    }
    if (!row.candidates.empty()) {
        line(out, "   Resultados mais próximos:");
        for (std::size_t i = 0; i < std::min(row.candidates.size(), kMaxCandidates); ++i)
            candidate(out, row.candidates[i]);
        if (row.candidates.size() > kMaxCandidates)
            line(out, "     (mais " + std::to_string(row.candidates.size() - kMaxCandidates) + " em Gravações)");
    }
}
void compact(std::string &out, const Row &row, std::size_t number) {
    const bool chosen = row.choice >= 0 && std::size_t(row.choice) < row.candidates.size();
    line(out, std::to_string(number) + ". " + reference(row) + (chosen ? " => " + describe(row.candidates[std::size_t(row.choice)]) : ""));
    const auto status = oneLine(row.status), code = oneLine(row.code);
    const auto reason = oneLine(chosen && !row.candidates[std::size_t(row.choice)].reason.empty() ? row.candidates[std::size_t(row.choice)].reason : row.reason);
    line(out, "   " + status + (code.empty() ? "" : " [" + code + "]") + (reason.empty() ? "" : ": " + reason));
}
} // namespace

std::string toText(const Info &info, const std::vector<Row> &rows) {
    std::string out;
    std::size_t selected = 0, manual = 0, open = 0, ignored = 0, replaced = 0, swap = 0;
    for (const auto &row : rows) {
        const auto key = sectionKey(row);
        selected += key == "selected";
        manual += key == "selected" && row.manual;
        ignored += key == "ignored";
        replaced += key == "replaced";
        open += pending(row);
        swap += replaceable(row);
    }
    line(out, "TEXT TO TONALIFY - LOG DA BUSCA");
    if (const auto name = oneLine(info.list); !name.empty())
        line(out, "Lista: " + name);
    line(out, "Gerado em " + oneLine(info.createdAt) + " por " + oneLine(info.app));
    line(out, std::to_string(rows.size() - replaced) + " músicas: " + std::to_string(selected) + " selecionadas" +
                  (manual ? " (" + std::to_string(selected - manual) + " automáticas + " + std::to_string(manual) + " escolhas manuais)" : "") + ", " + std::to_string(open) +
                  " pendentes, " + std::to_string(ignored) + " ignoradas" + (replaced ? ", mais " + std::to_string(replaced) + " substituídas" : ""));
    if (info.requests > 0)
        line(out, "Consultas ao Spotify nesta sessão: " + std::to_string(info.requests) +
                      (info.limited ? " (" + std::to_string(info.limited) + " recusadas por limite, HTTP 429)" : ""));
    line(out, "O número de cada música é a posição dela na lista.");

    heading(out, "PARA TROCAR OU REVISAR", swap,
            swap ? "Lista simples para copiar. Os motivos estão abaixo. Para trocar, use Adicionar mais músicas > Substituir pendentes."
                 : "Nenhuma música precisa de troca.");
    for (const auto &row : rows)
        if (replaceable(row))
            line(out, reference(row));

    for (const auto &section : kSections) {
        const auto count = std::count_if(rows.begin(), rows.end(), [&](const Row &r) { return sectionKey(r) == section.key; });
        if (!count)
            continue;
        heading(out, section.title, std::size_t(count), section.hint);
        for (std::size_t i = 0; i < rows.size(); ++i) {
            if (sectionKey(rows[i]) != section.key)
                continue;
            if (pending(rows[i]))
                detail(out, rows[i], i + 1);
            else
                compact(out, rows[i], i + 1);
        }
    }
    return out;
}

std::string fileName(const std::string &list, const std::string &stamp) {
    const auto name = exporting::utf8Prefix(oneLine(list), 48);
    return exporting::fileName("log-busca" + (name.empty() ? "" : " - " + name) + " - " + stamp, exporting::Format::Text);
}
}
