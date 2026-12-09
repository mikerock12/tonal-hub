#include "lyrics/LyricsEngine.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <map>
#include <set>

namespace tonal::lyrics::engine {

std::string_view translationKindId(TranslationKind kind) {
    switch (kind) {
    case TranslationKind::Official: return "official";
    case TranslationKind::Human: return "human";
    case TranslationKind::PublishedUnknown: return "published_unknown";
    case TranslationKind::ContextualAi: return "contextual_ai";
    case TranslationKind::DeepL: return "deepl";
    case TranslationKind::Google: return "google";
    case TranslationKind::LocalUser: return "local_user";
    case TranslationKind::TranslationMemory: return "translation_memory";
    }
    return "google";
}
std::string_view translationKindLabel(TranslationKind kind) {
    switch (kind) {
    case TranslationKind::Official: return "Tradução oficial";
    case TranslationKind::Human: return "Tradução humana publicada";
    case TranslationKind::PublishedUnknown: return "Tradução publicada (autoria não informada)";
    case TranslationKind::ContextualAi: return "Tradução por IA guardada pela 0.24.0";
    case TranslationKind::DeepL: return "Tradução DeepL guardada pela 0.24.0";
    case TranslationKind::Google: return "Tradução automática (Google Tradutor)";
    case TranslationKind::LocalUser: return "Tradução fornecida por você";
    case TranslationKind::TranslationMemory: return "Tradução automática (MyMemory)";
    }
    return "";
}
std::string_view alignmentId(Alignment a) {
    switch (a) {
    case Alignment::Exact: return "exact";
    case Alignment::Block: return "block";
    case Alignment::Unavailable: return "unavailable";
    }
    return "unavailable";
}

namespace {

TranslationKind kindOf(std::string_view provider) {
    if (provider == "mymemory") return TranslationKind::TranslationMemory;
    if (provider == "user_import") return TranslationKind::LocalUser;
    return TranslationKind::Google;
}

std::size_t charCount(std::string_view s) {
    std::size_t n = 0;
    for (unsigned char c : s) if ((c & 0xC0) != 0x80) ++n;
    return n;
}

// Limites por pedido (GET): Google aceita blocos de algumas centenas de versos; MyMemory, 500 bytes de q.
constexpr std::size_t kGoogleBatchEncoded = 5500;
constexpr std::size_t kGoogleBatchLines = 60;
constexpr std::size_t kMyMemoryBatchBytes = 480;
constexpr std::size_t kMyMemoryDailyChars = 5000;

std::vector<std::string> splitLines(const std::string &text) {
    std::vector<std::string> out;
    std::size_t start = 0;
    while (start <= text.size()) {
        const auto nl = text.find('\n', start);
        std::string row = text.substr(start, nl == std::string::npos ? std::string::npos : nl - start);
        while (!row.empty() && (row.back() == '\r' || row.back() == ' ')) row.pop_back();
        while (!row.empty() && row.front() == ' ') row.erase(row.begin());
        out.push_back(std::move(row));
        if (nl == std::string::npos) break;
        start = nl + 1;
    }
    while (!out.empty() && out.back().empty()) out.pop_back();
    return out;
}

} // namespace

std::vector<std::string> automaticTranslationOrder() { return {"mymemory", "google_web"}; }

std::string myMemoryLangPair(std::string_view source, std::string_view target) {
    static const std::pair<std::string_view, std::string_view> codes[] = {
        {"ja", "ja"}, {"ko", "ko"}, {"zh", "zh-CN"}, {"en", "en"}, {"es", "es"}, {"fr", "fr"}, {"de", "de"}, {"it", "it"}, {"ru", "ru"}};
    for (const auto &[lang, code] : codes)
        if (source == lang) return std::string(code) + "|" + std::string(target.empty() ? kDefaultTarget : target);
    return {};
}

// ======================================================================== validação
ValidationReport validateBlocks(const std::vector<Line> &lines, std::vector<TranslatedBlock> &blocks) {
    ValidationReport report;
    std::map<std::string, std::size_t> index;
    for (std::size_t i = 0; i < lines.size(); ++i) index[lines[i].id] = i;
    std::set<std::size_t> used;
    std::set<std::string> warn;
    std::vector<std::pair<std::size_t, TranslatedBlock>> kept;
    const std::string lang = [&] { std::vector<std::string> texts; for (const auto &l : lines) texts.push_back(l.text); return detectLanguage(texts); }();
    for (auto &block : blocks) {
        std::vector<std::size_t> idx;
        for (const auto &id : block.lineIds) {
            const auto it = index.find(id);
            if (it == index.end()) { warn.insert("unknown_id"); continue; }
            if (used.count(it->second) || std::find(idx.begin(), idx.end(), it->second) != idx.end()) { warn.insert("duplicate_id"); continue; }
            idx.push_back(it->second);
        }
        std::string text = block.text;
        while (!text.empty() && (text.back() == ' ' || text.back() == '\n' || text.back() == '\r')) text.pop_back();
        while (!text.empty() && (text.front() == ' ' || text.front() == '\n')) text.erase(text.begin());
        if (idx.empty() || text.empty()) { warn.insert("empty_block"); continue; }
        std::sort(idx.begin(), idx.end());
        bool contiguous = true;
        for (std::size_t k = 1; k < idx.size(); ++k) {
            // Linhas vazias (pausas) entre as do bloco não quebram a contiguidade.
            for (std::size_t j = idx[k - 1] + 1; j < idx[k]; ++j) if (!lines[j].text.empty()) contiguous = false;
        }
        if (!contiguous) { warn.insert("non_contiguous"); continue; }
        std::size_t sourceChars = 0;
        std::string source;
        for (auto i : idx) { sourceChars += charCount(lines[i].text); source += lines[i].text; source.push_back(' '); }
        const std::string lowered = foldForCompare(text);
        if (text.find("```") != std::string::npos || text.front() == '{' || text.front() == '[' || text.find("<script") != std::string::npos) { warn.insert("invalid_text"); continue; }
        if (lowered.find("ignore previous") != std::string::npos || lowered.find("ignore all previous") != std::string::npos ||
            lowered.find("as an ai") != std::string::npos || lowered.find("como uma ia") != std::string::npos || lowered.find("system prompt") != std::string::npos) {
            warn.insert("instruction_like");
            continue;
        }
        if (charCount(text) > sourceChars * 4 + 160) { warn.insert("too_long"); continue; }
        if (!isPortuguese(lang) && compactKey(text) == compactKey(source) && compactKey(source).size() >= 6) warn.insert("untranslated_copy");
        for (auto i : idx) used.insert(i);
        TranslatedBlock clean;
        for (auto i : idx) clean.lineIds.push_back(lines[i].id);
        clean.text = text;
        clean.alignment = idx.size() > 1 ? Alignment::Block : (block.alignment == Alignment::Unavailable ? Alignment::Unavailable : Alignment::Exact);
        kept.emplace_back(idx.front(), std::move(clean));
    }
    std::sort(kept.begin(), kept.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
    blocks.clear();
    for (auto &[first, block] : kept) blocks.push_back(std::move(block));
    std::size_t eligible = 0, covered = 0;
    for (std::size_t i = 0; i < lines.size(); ++i) if (!lines[i].text.empty()) { ++eligible; if (used.count(i)) ++covered; }
    report.completeness = eligible ? double(covered) / double(eligible) : 0;
    report.ok = covered > 0;
    report.warnings.assign(warn.begin(), warn.end());
    return report;
}

// ======================================================================== serialização
std::string serializeTranslation(const Translation &t) {
    json::Value v = json::Value::object();
    v.set("v", json::Value::of(1)).set("originalRevision", json::Value::of(t.originalRevision)).set("language", json::Value::of(t.language))
        .set("sourceLanguage", json::Value::of(t.sourceLanguage)).set("kind", json::Value::of(std::string(translationKindId(t.kind))))
        .set("kindLabel", json::Value::of(std::string(translationKindLabel(t.kind))))
        .set("providerId", json::Value::of(t.providerId)).set("providerLabel", json::Value::of(t.providerLabel)).set("model", json::Value::of(t.model))
        .set("promptVersion", json::Value::of(t.promptVersion)).set("status", json::Value::of(t.status)).set("completeness", json::Value::of(t.completeness))
        .set("unalignedText", json::Value::of(t.unalignedText)).set("detail", json::Value::of(t.detail));
    json::Value blocks = json::Value::array();
    for (const auto &b : t.blocks) {
        json::Value ids = json::Value::array();
        for (const auto &id : b.lineIds) ids.push(json::Value::of(id));
        json::Value block = json::Value::object();
        block.set("originalLineIds", ids).set("text", json::Value::of(b.text)).set("alignment", json::Value::of(std::string(alignmentId(b.alignment))));
        blocks.push(block);
    }
    v.set("blocks", blocks);
    json::Value warnings = json::Value::array(), attempts = json::Value::array();
    for (const auto &w : t.warnings) warnings.push(json::Value::of(w));
    for (const auto &a : t.attempts) attempts.push(json::Value::of(a));
    v.set("warnings", warnings).set("attempts", attempts);
    return json::serialize(v);
}

std::optional<Translation> parseTranslation(std::string_view text) {
    const auto doc = json::parse(text.substr(0, std::min(text.size(), kMaxResponseBytes)));
    if (!doc || !doc->isObject()) return std::nullopt;
    const json::Value &v = *doc;
    Translation t;
    t.originalRevision = v["originalRevision"].str();
    t.language = v["language"].str(std::string(kDefaultTarget));
    t.sourceLanguage = v["sourceLanguage"].str();
    const std::string kind = v["kind"].str();
    for (auto k : {TranslationKind::Official, TranslationKind::Human, TranslationKind::PublishedUnknown, TranslationKind::ContextualAi,
                   TranslationKind::DeepL, TranslationKind::Google, TranslationKind::LocalUser})
        if (translationKindId(k) == kind) t.kind = k;
    t.providerId = v["providerId"].str();
    t.providerLabel = v["providerLabel"].str();
    t.model = v["model"].str();
    t.promptVersion = v["promptVersion"].str();
    t.status = v["status"].str("unavailable");
    t.completeness = v["completeness"].num();
    t.unalignedText = v["unalignedText"].str();
    t.detail = v["detail"].str();
    const json::Value &blocks = v["blocks"];
    for (std::size_t i = 0; i < blocks.size() && i < kMaxLines; ++i) {
        TranslatedBlock b;
        const json::Value &ids = blocks.at(i)["originalLineIds"];
        for (std::size_t k = 0; k < ids.size() && k < 64; ++k) if (ids.at(k).isString()) b.lineIds.push_back(ids.at(k).text);
        b.text = blocks.at(i)["text"].str();
        const std::string a = blocks.at(i)["alignment"].str();
        b.alignment = a == "block" ? Alignment::Block : a == "unavailable" ? Alignment::Unavailable : Alignment::Exact;
        t.blocks.push_back(std::move(b));
    }
    for (std::size_t i = 0; i < v["warnings"].size() && i < 32; ++i) t.warnings.push_back(v["warnings"].at(i).str());
    for (std::size_t i = 0; i < v["attempts"].size() && i < 32; ++i) t.attempts.push_back(v["attempts"].at(i).str());
    return t;
}

Translation importUserTranslation(const std::vector<Line> &lines, std::string_view text) {
    Translation t;
    t.kind = TranslationKind::LocalUser;
    t.providerId = "user_import";
    t.providerLabel = "Tradução importada por você";
    t.originalRevision = revisionOf(lines);
    std::vector<std::string> rows;
    std::size_t start = 0;
    const std::string_view bounded = text.substr(0, std::min(text.size(), kMaxLyricBytes));
    while (start <= bounded.size() && rows.size() < 3000) {
        const auto nl = bounded.find('\n', start);
        std::string row(bounded.substr(start, nl == std::string_view::npos ? std::string_view::npos : nl - start));
        while (!row.empty() && (row.back() == '\r' || row.back() == ' ')) row.pop_back();
        rows.push_back(std::move(row));
        if (nl == std::string_view::npos) break;
        start = nl + 1;
    }
    while (!rows.empty() && rows.back().empty()) rows.pop_back();
    std::vector<std::size_t> eligible;
    for (std::size_t i = 0; i < lines.size(); ++i) if (!lines[i].text.empty()) eligible.push_back(i);
    std::vector<std::string> nonEmptyRows;
    for (const auto &r : rows) if (!r.empty()) nonEmptyRows.push_back(r);
    if (rows.size() == lines.size()) {
        for (std::size_t i = 0; i < lines.size(); ++i) if (!lines[i].text.empty() && !rows[i].empty()) t.blocks.push_back({{lines[i].id}, rows[i], Alignment::Exact});
    } else if (nonEmptyRows.size() == eligible.size()) {
        for (std::size_t k = 0; k < eligible.size(); ++k) t.blocks.push_back({{lines[eligible[k]].id}, nonEmptyRows[k], Alignment::Exact});
    } else {
        std::string all;
        for (const auto &r : rows) { all += r; all.push_back('\n'); }
        t.unalignedText = all;
        t.status = all.empty() ? "unavailable" : "ready";
        t.detail = "unaligned_line_count";
        t.completeness = all.empty() ? 0 : 1;
        return t;
    }
    const ValidationReport report = validateBlocks(lines, t.blocks);
    t.completeness = report.completeness;
    t.warnings = report.warnings;
    t.status = !report.ok ? "unavailable" : report.completeness >= 0.98 ? "ready" : "partial";
    return t;
}

// ======================================================================== job por provedor
TranslationJob::TranslationJob(std::vector<Line> lines, ProviderSettings provider, std::string target,
                               std::string title, std::string artist, std::string sourceLanguage)
    : m_lines(std::move(lines)), m_provider(std::move(provider)), m_target(std::move(target)), m_title(std::move(title)),
      m_artist(std::move(artist)), m_source(std::move(sourceLanguage)) {
    const ProviderInfo *info = findProvider(m_provider.id);
    if (!info || !info->implemented || info->role != Role::Translation || m_provider.id == "user_import") { m_done = true; m_failure = "not_implemented"; return; }
    if (m_provider.id == "mymemory" && myMemoryLangPair(m_source, m_target).empty()) { m_done = true; m_failure = "source_language_unknown"; return; }
    buildBatches();
    if (m_batches.empty() && m_failure.empty()) { m_done = true; m_failure = "nothing_to_translate"; }
    else if (m_batches.empty()) m_done = true;
}

void TranslationJob::buildBatches() {
    // Cada verso distinto uma vez (refrões não repetem pedido), em blocos de linhas: o serviço vê o
    // contexto vizinho e a letra sai em poucos pedidos. Tempos nunca são enviados.
    std::vector<std::string> unique;
    std::set<std::string> seen;
    std::size_t total = 0;
    for (const auto &l : m_lines)
        if (!l.text.empty() && seen.insert(l.text).second) { unique.push_back(l.text); total += charCount(l.text); }
    if (unique.empty()) return;
    const bool memory = m_provider.id == "mymemory";
    if (memory && total > kMyMemoryDailyChars) { m_failure = "exceeds_free_quota"; return; }
    Batch batch;
    std::size_t size = 0;
    for (const auto &u : unique) {
        const std::size_t cost = memory ? u.size() + 1 : urlEncode(u).size() + 3;
        if (cost > (memory ? kMyMemoryBatchBytes : kGoogleBatchEncoded)) { m_warnings.push_back("line_too_long"); continue; }
        if (!batch.unique.empty() && (size + cost > (memory ? kMyMemoryBatchBytes : kGoogleBatchEncoded) || batch.unique.size() >= kGoogleBatchLines)) {
            m_batches.push_back(batch);
            batch = Batch();
            size = 0;
        }
        batch.unique.push_back(u);
        size += cost;
    }
    if (!batch.unique.empty()) m_batches.push_back(batch);
}

std::optional<HttpRequest> TranslationJob::next() {
    if (m_done || m_batch >= m_batches.size()) return std::nullopt;
    const Batch &b = m_batches[m_batch];
    const ProviderInfo *info = findProvider(m_provider.id);
    HttpRequest r;
    r.providerId = m_provider.id;
    r.method = "GET";
    r.timeoutMs = info ? info->timeoutMs : 6000;
    if (!m_userAgent.empty()) r.headers.push_back({"User-Agent", m_userAgent});
    if (m_attempt > 0) r.delayBeforeMs = backoffMs(m_attempt - 1, m_outcome.retryAfterMs, static_cast<std::uint32_t>(m_batch * 7919 + m_attempt * 104729));
    else if (m_batch > 0) r.delayBeforeMs = 250; // sem rajadas: um bloco por vez
    std::string joined;
    for (const auto &u : b.unique) { if (!joined.empty()) joined.push_back('\n'); joined += u; r.billableChars += charCount(u); }
    if (m_provider.id == "mymemory") {
        // Só a operação de consulta (/get). Nada de "de" (e-mail), chave ou contribuição (set/TMX).
        r.url = "https://api.mymemory.translated.net/get?q=" + urlEncode(joined) + "&langpair=" + urlEncode(myMemoryLangPair(m_source, m_target));
        return r;
    }
    r.url = "https://translate.googleapis.com/translate_a/single?client=gtx&sl=auto&tl=pt-BR&dt=t&q=" + urlEncode(joined);
    return r;
}

// Devolve as linhas do bloco ao lugar certo. Contagem diferente: o bloco é refeito linha a linha
// (nunca se inventa o alinhamento); um verso único sem resposta vira lacuna marcada.
bool TranslationJob::applyBatch(const std::vector<std::string> &translated, std::size_t batch) {
    const auto &unique = m_batches[batch].unique;
    if (translated.size() != unique.size()) {
        if (unique.size() == 1) return false;
        std::vector<Batch> singles;
        for (const auto &u : unique) { Batch one; one.unique.push_back(u); singles.push_back(std::move(one)); }
        m_batches.erase(m_batches.begin() + static_cast<std::ptrdiff_t>(batch));
        m_batches.insert(m_batches.begin() + static_cast<std::ptrdiff_t>(batch), singles.begin(), singles.end());
        m_warnings.push_back("split_block");
        return true; // o mesmo índice agora aponta para o primeiro verso
    }
    std::map<std::string, std::string> map;
    for (std::size_t i = 0; i < unique.size(); ++i) map[unique[i]] = translated[i];
    for (const auto &l : m_lines) {
        if (l.text.empty()) continue;
        const auto it = map.find(l.text);
        if (it == map.end() || it->second.empty()) continue;
        bool exists = false;
        for (const auto &bl : m_blocks) if (!bl.lineIds.empty() && bl.lineIds.front() == l.id) { exists = true; break; }
        if (!exists) m_blocks.push_back({{l.id}, it->second, Alignment::Exact});
    }
    ++m_batch;
    return true;
}

bool TranslationJob::parseGoogleWeb(std::string_view body, std::size_t batch) {
    const auto doc = json::parse(body.substr(0, std::min(body.size(), kMaxResponseBytes)));
    if (!doc || !doc->isArray()) return false;
    std::string text;
    const json::Value &segments = doc->at(0);
    for (std::size_t i = 0; i < segments.size(); ++i) text += segments.at(i).at(0).str();
    if (text.empty()) return false;
    return applyBatch(splitLines(text), batch);
}

bool TranslationJob::parseMyMemory(std::string_view body, std::size_t batch) {
    const auto doc = json::parse(body.substr(0, std::min(body.size(), kMaxResponseBytes)));
    if (!doc || !doc->isObject()) return false;
    const json::Value &status = (*doc)["responseStatus"];
    const int code = status.isString() ? std::atoi(status.str().c_str()) : static_cast<int>(status.num());
    const std::string text = (*doc)["responseData"]["translatedText"].str();
    // Aviso de cota ou de limite nunca é exibido como tradução.
    if ((*doc)["quotaFinished"].flag(false) || text.rfind("MYMEMORY WARNING", 0) == 0 || code == 429) {
        m_outcome.kind = HttpOutcome::Kind::Quota;
        return false;
    }
    if (code != 200 || text.empty() || text.rfind("QUERY LENGTH LIMIT", 0) == 0 || text.rfind("INVALID ", 0) == 0) {
        m_outcome.kind = HttpOutcome::Kind::Invalid;
        return false;
    }
    return applyBatch(splitLines(text), batch);
}

void TranslationJob::consume(int status, std::string_view retryAfter, std::string_view body) {
    if (m_done) return;
    m_outcome = classifyHttp(status, retryAfter);
    // O MyMemory responde HTTP 429 com "MYMEMORY WARNING ... FOR TODAY" quando a cota gratuita do dia
    // acabou: isso é cota diária (aviso e troca para o Google), não um limite passageiro a repetir.
    if (m_provider.id == "mymemory" && status == 429) {
        const std::string_view head = body.substr(0, std::min<std::size_t>(body.size(), 4096));
        if (head.find("MYMEMORY WARNING") != std::string_view::npos || head.find("FREE TRANSLATIONS") != std::string_view::npos) {
            m_outcome.kind = HttpOutcome::Kind::Quota;
            m_done = true;
            m_failure = "quota";
            return;
        }
    }
    // Redirecionamento (ex.: Google -> /sorry, captcha para robôs): o serviço recusou este cliente agora.
    // Refazer verso a verso só gastaria o orçamento; a cadeia passa ao próximo serviço.
    if (status >= 300 && status < 400) {
        m_done = true;
        m_failure = "redirected";
        return;
    }
    auto finishJob = [&](std::string failure) {
        m_done = true;
        std::vector<TranslatedBlock> blocks = m_blocks;
        m_ok = validateBlocks(m_lines, blocks).ok;
        if (!m_ok) m_failure = failure.empty() ? "no_valid_blocks" : failure;
    };
    if (m_outcome.kind == HttpOutcome::Kind::Ok) {
        const bool parsed = m_provider.id == "mymemory" ? parseMyMemory(body, m_batch) : parseGoogleWeb(body, m_batch);
        if (!parsed) {
            if (m_outcome.kind == HttpOutcome::Kind::Quota) { m_done = true; m_failure = "quota"; return; }
            m_outcome.kind = HttpOutcome::Kind::Invalid;
            m_attempt = 0;
            if (m_batches[m_batch].unique.size() > 1) applyBatch({}, m_batch); // refaz verso a verso
            else { m_warnings.push_back("line_failed"); ++m_batch; } // verso sem resposta utilizável: lacuna marcada
        } else m_attempt = 0;
        if (m_batch >= m_batches.size()) finishJob({});
        return;
    }
    if (m_outcome.retryable && m_attempt < 1 && !(m_outcome.kind == HttpOutcome::Kind::RateLimited && m_outcome.retryAfterMs > 5000)) { ++m_attempt; return; }
    if (m_outcome.kind == HttpOutcome::Kind::Invalid || m_outcome.kind == HttpOutcome::Kind::NotFound) {
        // Bloco recusado (400/404): divide e tenta verso a verso; verso único recusado vira lacuna.
        if (m_batches[m_batch].unique.size() > 1) { applyBatch({}, m_batch); m_attempt = 0; return; }
        m_warnings.push_back("line_failed");
        ++m_batch;
        m_attempt = 0;
        if (m_batch >= m_batches.size()) finishJob("invalid");
        return;
    }
    // Limite, cota, bloqueio ou falha de rede repetida encerram a fonte; a cadeia tenta a próxima.
    m_done = true;
    m_failure = std::string(outcomeId(m_outcome.kind));
}

Translation TranslationJob::result() const {
    Translation t;
    t.kind = kindOf(m_provider.id);
    t.providerId = m_provider.id;
    const ProviderInfo *info = findProvider(m_provider.id);
    t.providerLabel = info ? std::string(info->label) : m_provider.id;
    t.language = m_target;
    t.sourceLanguage = m_source;
    t.originalRevision = revisionOf(m_lines);
    t.blocks = m_blocks;
    const ValidationReport report = validateBlocks(m_lines, t.blocks);
    t.completeness = report.completeness;
    t.warnings = report.warnings;
    for (const auto &w : m_warnings) if (std::find(t.warnings.begin(), t.warnings.end(), w) == t.warnings.end()) t.warnings.push_back(w);
    t.status = !report.ok ? "unavailable" : report.completeness >= 0.98 ? "ready" : "partial";
    t.detail = m_failure;
    return t;
}

// ======================================================================== cadeia
TranslationChain::TranslationChain(std::vector<Line> lines, ChainConfig config) : m_lines(std::move(lines)), m_config(std::move(config)) {
    m_result.originalRevision = revisionOf(m_lines);
    m_result.language = m_config.target;
    std::vector<std::string> texts;
    for (const auto &l : m_lines) texts.push_back(l.text);
    m_result.sourceLanguage = detectLanguage(texts);
    bool any = false;
    for (const auto &l : m_lines) any = any || !l.text.empty();
    if (!any) { m_result.status = "unavailable"; m_result.detail = "no_text"; m_done = true; return; }
    if (isPortuguese(m_result.sourceLanguage) && isPortuguese(m_config.target)) { m_result.status = "not_needed"; m_result.detail = "already_target_language"; m_done = true; return; }
    if (m_config.sourceRights && (!m_config.sourceRights->translationAllowed || !m_config.sourceRights->thirdPartyProcessingAllowed)) {
        m_result.status = "rights_restricted";
        m_done = true;
        return;
    }
    for (const auto &p : m_config.providers) {
        if (!p.enabled) continue;
        if (!m_config.manualProvider.empty() && p.id != m_config.manualProvider) continue;
        m_queue.push_back(p);
    }
    if (m_queue.empty()) { m_result.status = "unconfigured"; m_result.detail = m_config.manualProvider.empty() ? "no_provider" : "manual_provider_unavailable"; m_done = true; }
}

std::string TranslationChain::currentProvider() const { return m_index < m_queue.size() ? m_queue[m_index].id : std::string(); }

void TranslationChain::advance() {
    m_job.reset();
    ++m_index;
}

void TranslationChain::finish() {
    m_done = true;
    for (const auto &[id, chars] : m_sentBy) m_attempts.push_back(id + ":chars:" + std::to_string(chars));
    m_result.attempts = m_attempts;
}

std::optional<HttpRequest> TranslationChain::next(std::int64_t elapsedMs) {
    while (!m_done) {
        if (elapsedMs > m_config.budgetMs) {
            // Orçamento esgotado: guarda o melhor parcial (inclusive do serviço em curso), nunca vendido como completo.
            if (m_job) {
                Translation t = m_job->result();
                if (!t.blocks.empty() && t.completeness > m_result.completeness) {
                    const std::string source = m_result.sourceLanguage;
                    m_result = t;
                    m_result.sourceLanguage = source;
                    m_result.status = t.status == "ready" ? "ready" : "partial";
                }
                m_attempts.push_back(m_queue[m_index].id + ":time_budget");
            }
            if (m_result.blocks.empty()) m_result.status = "unavailable";
            m_result.detail = "time_budget";
            finish();
            return std::nullopt;
        }
        if (m_index >= m_queue.size()) {
            if (m_result.blocks.empty()) {
                bool limited = false;
                for (const auto &a : m_attempts) limited = limited || a.find(":rate_limited") != std::string::npos || a.find(":quota") != std::string::npos;
                m_result.status = limited ? "rate_limited" : "unavailable";
            }
            finish();
            return std::nullopt;
        }
        if (!m_job) {
            const auto &p = m_queue[m_index];
            if (p.id == "mymemory") {
                // Saldo do dia (contado pela plataforma): sem saldo para a letra inteira, vai direto ao próximo.
                std::set<std::string> seen;
                std::size_t need = 0;
                for (const auto &l : m_lines) if (!l.text.empty() && seen.insert(l.text).second) need += charCount(l.text);
                if (need > m_config.myMemoryCharsLeft) {
                    m_attempts.push_back("mymemory:daily_quota");
                    advance();
                    continue;
                }
            }
            m_job.emplace(m_lines, p, m_config.target, m_config.title, m_config.artist, m_result.sourceLanguage);
            m_job->setUserAgent(m_config.userAgent);
        }
        if (auto req = m_job->next()) {
            if (m_charsSent + req->billableChars > m_config.maxChars) {
                m_attempts.push_back(m_queue[m_index].id + ":char_budget");
                advance();
                continue;
            }
            m_charsSent += req->billableChars;
            m_sentBy[req->providerId] += req->billableChars;
            return req;
        }
        // Job terminou: aceita resultado completo, guarda o parcial e tenta o próximo.
        Translation t = m_job->result();
        const std::string id = m_queue[m_index].id;
        if (m_job->succeeded() && t.status == "ready") {
            m_attempts.push_back(id + ":ok");
            t.attempts = m_attempts;
            m_result = t;
            finish();
            return std::nullopt;
        }
        m_attempts.push_back(id + ":" + (m_job->failure().empty() ? t.status : m_job->failure()));
        if (!t.blocks.empty() && t.completeness > m_result.completeness) {
            const std::string source = m_result.sourceLanguage;
            m_result = t;
            m_result.sourceLanguage = source;
            m_result.status = "partial"; // nunca vendida como completa
        }
        advance();
    }
    return std::nullopt;
}

void TranslationChain::consume(int status, std::string_view retryAfter, std::string_view body) {
    if (m_done || !m_job) return;
    m_job->consume(status, retryAfter, body);
    m_lastOutcome = m_job->lastOutcome();
}

// ======================================================================== avisos e cota
bool myMemoryQuotaHit(const Translation &t) {
    for (const auto &a : t.attempts) if (a == "mymemory:quota" || a == "mymemory:daily_quota") return true;
    return false;
}

std::size_t charsSentTo(const Translation &t, std::string_view providerId) {
    const std::string prefix = std::string(providerId) + ":chars:";
    for (const auto &a : t.attempts)
        if (a.rfind(prefix, 0) == 0) return static_cast<std::size_t>(std::strtoull(a.c_str() + prefix.size(), nullptr, 10));
    return 0;
}

std::string translationNotice(const Translation &t) {
    if (t.providerId == "mymemory" || t.providerId == "user_import" || t.status == "not_needed") return {};
    bool tried = false, failed = false;
    for (const auto &a : t.attempts) {
        if (a.rfind("mymemory:", 0) != 0 || a.rfind("mymemory:chars:", 0) == 0) continue;
        tried = true;
        failed = failed || (a != "mymemory:source_language_unknown" && a != "mymemory:ok");
    }
    const bool usedGoogle = t.providerId == "google_web" && (t.status == "ready" || t.status == "partial");
    if (myMemoryQuotaHit(t))
        return usedGoogle ? "Cota diária gratuita do MyMemory esgotada: tradução feita pelo Google Tradutor até a cota renovar."
                          : "Cota diária gratuita do MyMemory esgotada e o Google Tradutor não respondeu agora.";
    bool tooLong = false;
    for (const auto &a : t.attempts) tooLong = tooLong || a == "mymemory:exceeds_free_quota";
    if (tooLong && usedGoogle) return "Letra longa demais para a cota gratuita do MyMemory: tradução feita pelo Google Tradutor.";
    if (tried && failed && usedGoogle) return "MyMemory indisponível agora: tradução feita pelo Google Tradutor.";
    return {};
}

// ======================================================================== ponte JSON
namespace {

std::vector<Line> linesFrom(const json::Value &v) {
    std::vector<Line> lines;
    for (std::size_t i = 0; i < v.size() && i < kMaxLines; ++i) {
        const json::Value &l = v.at(i);
        Line line;
        line.id = l["id"].str("L" + std::to_string(i + 1));
        line.text = l["text"].str();
        line.startMs = static_cast<int>(l["startMs"].num(l["time"].num(-1)));
        lines.push_back(std::move(line));
    }
    return lines;
}

json::Value linesJson(const std::vector<Line> &lines) {
    json::Value arr = json::Value::array();
    for (const auto &l : lines)
        arr.push(json::Value::object().set("id", json::Value::of(l.id)).set("text", json::Value::of(l.text)).set("time", json::Value::of(l.startMs)).set("endMs", json::Value::of(l.endMs)));
    return arr;
}

TrackIdentity identityFrom(const json::Value &v) {
    TrackIdentity t;
    t.title = v["title"].str();
    t.artist = v["artist"].str();
    t.album = v["album"].str();
    t.isrc = v["isrc"].str();
    t.releaseDate = v["releaseDate"].str();
    t.durationMs = static_cast<int>(v["durationMs"].num());
    return t;
}

} // namespace

std::string dispatch(std::string_view op, std::string_view argsJson) {
    const auto parsed = json::parse(argsJson.substr(0, std::min(argsJson.size(), kMaxResponseBytes * 2)));
    const json::Value args = parsed ? *parsed : json::Value::object();
    json::Value out = json::Value::object();
    if (op == "migrateViewMode") {
        const ViewMode mode = migrateViewMode(args["stored"].str(), static_cast<int>(args["legacy"].num(-1)));
        out.set("mode", json::Value::of(std::string(viewModeId(mode))));
    } else if (op == "parseLyrics") {
        const ParsedLyrics p = parseLyrics(args["text"].str());
        out.set("lines", linesJson(p.lines)).set("synced", json::Value::of(p.synced)).set("revision", json::Value::of(p.revision))
            .set("verdict", json::Value::of(std::string(textVerdictId(classifyLyricsText(args["text"].str())))));
    } else if (op == "revision") {
        out.set("revision", json::Value::of(revisionOf(linesFrom(args["lines"]))));
    } else if (op == "detectLanguage") {
        std::vector<std::string> texts;
        for (const auto &l : linesFrom(args["lines"])) texts.push_back(l.text);
        out.set("language", json::Value::of(detectLanguage(texts)));
    } else if (op == "classifyHttp") {
        const HttpOutcome o = classifyHttp(static_cast<int>(args["status"].num()), args["retryAfter"].str());
        out.set("kind", json::Value::of(std::string(outcomeId(o.kind)))).set("retryAfterMs", json::Value::of(o.retryAfterMs)).set("retryable", json::Value::of(o.retryable));
    } else if (op == "breaker") {
        // Circuito por fonte com estado guardado pela plataforma (Android). Mesma regra do Windows.
        CircuitBreaker b;
        b.consecutiveFailures = static_cast<int>(args["failures"].num());
        b.openUntilMs = static_cast<std::int64_t>(args["openUntilMs"].num());
        b.credentialRejected = args["credentialRejected"].flag();
        const std::string kind = args["outcome"].str();
        const auto now = static_cast<std::int64_t>(args["nowMs"].num());
        if (kind == "ok" || kind == "not_found") b.success();
        else {
            HttpOutcome o;
            o.retryAfterMs = static_cast<int>(args["retryAfterMs"].num());
            for (auto k : {HttpOutcome::Kind::Auth, HttpOutcome::Kind::Quota, HttpOutcome::Kind::RateLimited, HttpOutcome::Kind::Transient, HttpOutcome::Kind::Invalid})
                if (outcomeId(k) == kind) o.kind = k;
            if (kind != "invalid" && o.kind != HttpOutcome::Kind::Ok) b.failure(o, now);
        }
        out.set("failures", json::Value::of(b.consecutiveFailures)).set("openUntilMs", json::Value::of(static_cast<double>(b.openUntilMs)))
            .set("credentialRejected", json::Value::of(b.credentialRejected)).set("open", json::Value::of(b.isOpen(now)));
    } else if (op == "registry") {
        json::Value arr = json::Value::array();
        for (const auto &p : providerRegistry()) {
            json::Value v = json::Value::object();
            v.set("id", json::Value::of(std::string(p.id))).set("label", json::Value::of(std::string(p.label)))
                .set("role", json::Value::of(p.role == Role::Lyrics ? "lyrics" : "translation")).set("kind", json::Value::of(std::string(p.kind)))
                .set("implemented", json::Value::of(p.implemented)).set("needsCredential", json::Value::of(p.needsCredential))
                .set("licenseRequired", json::Value::of(p.licenseRequired)).set("defaultEnabled", json::Value::of(p.defaultEnabled))
                .set("unofficial", json::Value::of(p.unofficial)).set("timeoutMs", json::Value::of(p.timeoutMs)).set("hosts", json::Value::of(std::string(p.hosts)))
                .set("docsUrl", json::Value::of(std::string(p.docsUrl))).set("note", json::Value::of(std::string(p.note)))
                .set("attribution", json::Value::of(std::string(p.attribution)))
                .set("cacheAllowed", json::Value::of(p.rights.cacheAllowed)).set("thirdPartyProcessingAllowed", json::Value::of(p.rights.thirdPartyProcessingAllowed));
            const json::Value &state = args["state"][p.id];
            const Activation a = activationOf(p, state["enabled"].flag(p.defaultEnabled), state["hasCredential"].flag(false), state["degraded"].flag(false));
            v.set("activation", json::Value::of(std::string(activationId(a))));
            arr.push(v);
        }
        out.set("providers", arr).set("order", [] { json::Value o = json::Value::array(); for (const auto &id : automaticTranslationOrder()) o.push(json::Value::of(id)); return o; }());
    } else if (op == "notice") {
        // Aviso de troca de serviço e consumo do MyMemory (Android guarda a cota do dia).
        std::optional<Translation> t;
        if (args["translation"].isObject()) t = parseTranslation(json::serialize(args["translation"]));
        out.set("notice", json::Value::of(t ? translationNotice(*t) : std::string()))
            .set("myMemoryChars", json::Value::of(static_cast<std::int64_t>(t ? charsSentTo(*t, "mymemory") : 0)))
            .set("myMemoryQuota", json::Value::of(t && myMemoryQuotaHit(*t)));
    } else if (op == "align") {
        const auto lines = linesFrom(args["lines"]);
        std::optional<Translation> t;
        if (args["translation"].isObject()) t = parseTranslation(json::serialize(args["translation"]));
        const auto rows = alignForDisplay(lines, t ? &*t : nullptr);
        json::Value arr = json::Value::array();
        for (const auto &r : rows)
            arr.push(json::Value::object().set("id", json::Value::of(r.id)).set("time", json::Value::of(r.startMs)).set("text", json::Value::of(r.original))
                         .set("translation", json::Value::of(r.bilingual)).set("only", json::Value::of(r.only)).set("block", json::Value::of(r.blockStart))
                         .set("continuation", json::Value::of(r.continuation)).set("gap", json::Value::of(r.gap)));
        out.set("rows", arr);
    } else if (op == "importTranslation") {
        const Translation t = importUserTranslation(linesFrom(args["lines"]), args["text"].str());
        return serializeTranslation(t);
    } else if (op == "referenceLinks") {
        json::Value arr = json::Value::array();
        for (const auto &l : referenceLinks(identityFrom(args), args["language"].str()))
            arr.push(json::Value::object().set("id", json::Value::of(l.providerId)).set("label", json::Value::of(l.label)).set("url", json::Value::of(l.url)));
        out.set("links", arr);
    } else if (op == "cacheTtl") {
        const std::string outcome = args["outcome"].str();
        const CacheOutcome o = outcome == "found" ? CacheOutcome::Found : outcome == "transient" ? CacheOutcome::Transient
                             : outcome == "rate_limited" ? CacheOutcome::RateLimited : outcome == "unconfigured" ? CacheOutcome::Unconfigured : CacheOutcome::NotFound;
        out.set("ttlMs", json::Value::of(static_cast<std::int64_t>(cacheTtlMs(o, args["releaseDate"].str(), static_cast<int>(args["todayDays"].num()), static_cast<int>(args["retryAfterMs"].num())))));
    } else if (op == "translationKey") {
        out.set("key", json::Value::of(translationCacheKey(args["revision"].str(), args["target"].str(std::string(kDefaultTarget)), args["provider"].str(),
                                                           args["model"].str(), args["prompt"].str(std::string(kPromptVersion)), args["policy"].str("2026-12-08"))));
    } else if (op == "lyricsKey") {
        out.set("key", json::Value::of(lyricsCacheKey(identityFrom(args))));
    } else if (op == "evaluate") {
        const AliasTable aliases = parseAliasTable(args["aliases"].isObject() ? json::serialize(args["aliases"]) : std::string());
        Candidate c;
        c.title = args["candidate"]["title"].str();
        c.artist = args["candidate"]["artist"].str();
        c.album = args["candidate"]["album"].str();
        c.durationMs = static_cast<int>(args["candidate"]["durationMs"].num());
        c.synced = args["candidate"]["synced"].flag();
        const MatchVerdict v = evaluateCandidate(identityFrom(args["track"]), c, aliases, static_cast<int>(args["toleranceMs"].num(5000)));
        out.set("accepted", json::Value::of(v.accepted)).set("score", json::Value::of(v.score)).set("reason", json::Value::of(v.reason));
    } else {
        out.set("error", json::Value::of("unknown_op"));
    }
    return json::serialize(out);
}

} // namespace tonal::lyrics::engine
