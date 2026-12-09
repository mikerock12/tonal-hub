#pragma once

// Tonal Lyrics Engine — núcleo portátil de letras e traduções (0.24.0; fontes livres na 0.25.0).
//
// Compartilhado sem duplicação entre Windows (Tonalify, IndieTonal e Tonal Hub, via Qt) e
// Android (Java via JNI em libtonal_muse.so). Não usa Qt, Android, rede, disco nem relógio:
// decide o que pedir, valida o que voltou e monta a exibição. As plataformas só executam
// os pedidos HTTP que este núcleo descreve e guardam o que ele autoriza guardar.
//
// Regras centrais (docs/LYRICS_ENGINE_0240.md):
//  - Três modos de exibição: original, bilingual e translation_only. Padrão "original";
//    migração da antiga tradução automática: desligada -> original, ligada -> bilingual.
//  - Identidade: artista (com apelidos oficiais e grafia nativa), título, álbum, duração,
//    ISRC quando houver e etiquetas de versão (ao vivo, acústica, remix, instrumental...).
//    Na dúvida, rejeita: não associa banda homônima nem outra versão.
//  - Letras (0.25.0): LRCLIB -> Unison -> NetEase/QQ Music (herdadas, com título japonês ou álbum)
//    -> Karalyr -> KuGou/Migu/lyrics.ovh (herdadas, executadas pela plataforma).
//  - Tradução sem chave, sem conta e sem modelo: importada pelo usuário -> Google Tradutor web
//    (legado, em blocos) -> MyMemory (memória de tradução pública). Nenhuma IA generativa.
//  - A letra é dado não confiável; respostas são validadas por linha.
//  - Nada de letra ou tradução em log.

#include "lyrics/LyricsJson.hpp"

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace tonal::lyrics::engine {

inline constexpr int kEngineVersion = 1;
inline constexpr std::string_view kPromptVersion = "";
inline constexpr std::string_view kDefaultTarget = "pt-BR";
inline constexpr std::size_t kMaxLyricBytes = 256 * 1024;
inline constexpr std::size_t kMaxLines = 1000;
inline constexpr std::size_t kMaxResponseBytes = 1024 * 1024;

// ---------------------------------------------------------------- modos de exibição
enum class ViewMode { Original, Bilingual, TranslationOnly };
std::string_view viewModeId(ViewMode mode);
std::string_view viewModeLabel(ViewMode mode);
std::optional<ViewMode> parseViewMode(std::string_view id);
// stored: valor salvo ("" = nenhum). legacyAutoTranslate: -1 sem preferência antiga, 0 desligada, 1 ligada.
// Idempotente: um valor válido já salvo sempre prevalece; inválido volta ao padrão.
ViewMode migrateViewMode(std::string_view stored, int legacyAutoTranslate);
bool modeNeedsTranslation(ViewMode mode);

// ---------------------------------------------------------------- texto e escrita
std::u32string decodeUtf8(std::string_view text);
std::string encodeUtf8(std::u32string_view text);
// Só para comparação: NFKC parcial (largura total -> ASCII), minúsculas, acentos latinos
// removidos, katakana -> hiragana, pontuação e símbolos viram espaço. Nunca é exibido.
std::string foldForCompare(std::string_view text);
// foldForCompare sem espaços: "えぇ どうも" == "えぇどうも".
std::string compactKey(std::string_view text);
// Romanização Hepburn simples de hiragana/katakana (só para comparar títulos: "バリバリBuddy" ->
// "baribaribuddy"). Kanji não é romanizado (devolve vazio se houver kanji). Vogais longas reduzidas.
std::string romajiKey(std::string_view text);

struct ScriptMix {
    int latin = 0, kana = 0, han = 0, hangul = 0, cyrillic = 0, other = 0;
    int total() const { return latin + kana + han + hangul + cyrillic + other; }
};
ScriptMix scriptMix(std::string_view text);
// "ja", "ko", "zh", "pt", "en", "es", "fr", "de", "it", "ru" ou "und". Heurística local,
// sem rede: decide se a letra já está em português e sugere o idioma de origem.
std::string detectLanguage(const std::vector<std::string> &lines);
bool isPortuguese(std::string_view lang);

// ---------------------------------------------------------------- identidade da faixa
struct AliasGroup {
    std::vector<std::string> names; // o primeiro é a grafia exibida; os demais são apelidos de busca
};
struct AliasTable {
    std::vector<AliasGroup> groups;
    // Todos os nomes do grupo de `artist` (inclui o próprio); vazio quando não há grupo.
    std::vector<std::string> aliasesOf(std::string_view artist) const;
    bool sameArtist(std::string_view a, std::string_view b) const;
};
// Lê o recurso resources/lyrics/aliases.json (cópia idêntica nos assets Android).
AliasTable parseAliasTable(std::string_view jsonText);

enum VersionTag : unsigned {
    TagLive = 1u << 0, TagAcoustic = 1u << 1, TagRemix = 1u << 2, TagInstrumental = 1u << 3,
    TagKaraoke = 1u << 4, TagDemo = 1u << 5, TagSpeed = 1u << 6, TagCover = 1u << 7,
    TagRemaster = 1u << 8, TagEdit = 1u << 9, TagCensored = 1u << 10,
};
// Etiquetas que mudam a gravação (e portanto a letra ou o tempo). Remaster/edit/clean não contam.
inline constexpr unsigned kIncompatibleTags = TagLive | TagAcoustic | TagRemix | TagInstrumental | TagKaraoke | TagDemo | TagSpeed | TagCover;
unsigned versionTags(std::string_view title);
// Título sem " - Remastered 2011", "(feat. X)", "[Live]"...: para busca, nunca para exibir.
std::string searchTitle(std::string_view title);

struct TrackIdentity {
    std::string title, artist, album, isrc, releaseDate; // releaseDate ISO (AAAA[-MM[-DD]])
    std::vector<std::string> artists;                    // créditos completos, se houver
    int durationMs = 0;
};

struct SearchVariant {
    std::string title, artist;
    bool exact = false; // variante original: pode usar /api/get com álbum e duração
};
// Até `limit` variantes distintas: original, título limpo, apelidos do artista (grafia nativa
// e romanizada), artista sem pontuação estilizada (HANABIE. -> HANABIE).
std::vector<SearchVariant> searchVariants(const TrackIdentity &track, const AliasTable &aliases, std::size_t limit = 4);

struct Candidate {
    std::string title, artist, album, isrc;
    int durationMs = 0;
    bool synced = false, hasText = false, instrumental = false;
};
struct MatchVerdict {
    bool accepted = false;
    int score = 0;
    std::string reason; // código curto, ex.: "artist_mismatch", "version_mismatch", "duration"
};
// toleranceMs: 5000 para letra sincronizada, 8000 para texto simples (base calibrada na 0.19.0).
// Título em kana que romaniza exatamente para o título pedido conta como o mesmo título.
MatchVerdict evaluateCandidate(const TrackIdentity &track, const Candidate &candidate,
                               const AliasTable &aliases, int toleranceMs = 5000);

// Identidade pelo álbum (0.25.0): catálogos asiáticos publicam o título original ("抹茶日和") onde o
// player mostra o romanizado ou traduzido ("Perfect Matcha Day"). Aceita só quando o artista
// confere (apelidos), o álbum é o mesmo, a duração difere no máximo 2 s e nenhuma outra faixa do
// mesmo álbum, entre as devolvidas, cabe nessa janela. Retorna o índice aceito ou -1.
int albumIdentityMatch(const TrackIdentity &track, const std::vector<Candidate> &candidates, const AliasTable &aliases);

// ---------------------------------------------------------------- letra original
struct Line {
    std::string id;   // "L1".."Ln": estável dentro da revisão
    std::string text; // vazio = pausa instrumental
    int startMs = -1;
    int endMs = -1;
};
struct ParsedLyrics {
    std::vector<Line> lines;
    bool synced = false;
    int offsetMs = 0;
    bool wordTimesRemoved = false; // LRC estendido: marcas por palavra viram tempo de linha
    std::string revision;          // hash da sequência (texto + tempos)
};
// LRC ([mm:ss.xx], várias marcas por linha, [offset:+/-ms], marcas fora de ordem), TTML (Unison),
// SRT (importação) ou texto.
ParsedLyrics parseLyrics(std::string_view text);
// TTML -> LRC por linha (<p begin>). Recusa DOCTYPE/ENTITY, limita tamanho e profundidade; palavras
// (richsync) viram só texto. Vazio se o documento for inválido.
std::string ttmlToLrc(std::string_view ttml);
// SRT (blocos "n / hh:mm:ss,mmm --> ... / texto") -> LRC. Vazio se não for SRT.
std::string srtToLrc(std::string_view srt);
std::string revisionOf(const std::vector<Line> &lines);

enum class TextVerdict { Ok, Empty, Instrumental, Placeholder, Truncated };
std::string_view textVerdictId(TextVerdict verdict);
// Placeholder ("lyrics not available", "暂无歌词"), aviso de trecho parcial ou marcador de
// faixa instrumental ("纯音乐，请欣赏"). Letra curta legítima não é truncada por isso.
TextVerdict classifyLyricsText(std::string_view text);

// ---------------------------------------------------------------- registro de provedores
enum class Role { Lyrics, Translation };
enum class Activation { Enabled, Disabled, NotConfigured, PendingLicense, Degraded, ExternalOnly };
std::string_view activationId(Activation a);

struct RightsPolicy {
    bool displayAllowed = true;
    bool translationAllowed = true;
    bool thirdPartyProcessingAllowed = true; // pode enviar a letra a um serviço de tradução
    bool cacheAllowed = true;                // cache persistente privado no aparelho
    int maxCacheTtlSeconds = 7 * 24 * 3600;
    bool attributionRequired = true;
    bool exportAllowed = false;              // backup, sincronização e exportação: nunca por padrão
    std::string_view policyVersion = "2026-12-08";
};

struct ProviderInfo {
    std::string_view id, label;
    Role role = Role::Lyrics;
    std::string_view kind;       // letra: community|local_user|external; tradução: TranslationKind
    bool implemented = false;    // false = só consulta externa (link), nunca fonte automática
    bool needsCredential = false; // sempre false desde a 0.25.0 (nenhuma fonte com chave)
    bool licenseRequired = false;
    bool defaultEnabled = false;
    bool unofficial = false;     // endpoint não documentado herdado de versões anteriores
    int timeoutMs = 7000;
    std::string_view hosts;      // allowlist separada por vírgula
    std::string_view docsUrl;
    std::string_view note;       // estado/limite exibido nas configurações
    std::string_view attribution; // crédito exigido pela fonte (ex.: "Letra do Unison")
    RightsPolicy rights;
};
const std::vector<ProviderInfo> &providerRegistry();
const ProviderInfo *findProvider(std::string_view id);
Activation activationOf(const ProviderInfo &info, bool userEnabled, bool hasCredential, bool degraded);
bool hostAllowed(const ProviderInfo &info, std::string_view host);

// ---------------------------------------------------------------- HTTP, limites e falhas
struct HttpOutcome {
    enum class Kind { Ok, NotFound, Auth, Quota, RateLimited, Transient, Invalid };
    Kind kind = Kind::Ok;
    int retryAfterMs = 0;
    bool retryable = false;
};
std::string_view outcomeId(HttpOutcome::Kind kind);
// 401/403 = credencial ou licença (sem nova tentativa); 402/456 = cota; 429 = Retry-After;
// 0/408/5xx/529 = transitório com espera exponencial e jitter decidido pela plataforma.
HttpOutcome classifyHttp(int status, std::string_view retryAfter);
int backoffMs(int attempt, int retryAfterMs, std::uint32_t jitterSeed);

// Disjuntor por provedor: 3 falhas transitórias seguidas abrem por 5 min; cota abre 1 h;
// credencial/licença fica degradada até a configuração mudar; 429 respeita Retry-After.
struct CircuitBreaker {
    int consecutiveFailures = 0;
    std::int64_t openUntilMs = 0;
    bool credentialRejected = false;
    bool isOpen(std::int64_t nowMs) const { return credentialRejected || nowMs < openUntilMs; }
    void success() { consecutiveFailures = 0; openUntilMs = 0; }
    void failure(const HttpOutcome &outcome, std::int64_t nowMs);
    void reset() { *this = {}; }
};

// ---------------------------------------------------------------- cache
enum class CacheOutcome { Found, NotFound, Transient, RateLimited, Unconfigured };
// TTL em ms: positivo 7 dias (limitado pela política); ausência de lançamento com <30 dias,
// 6 h; ausência antiga, 24 h; erro transitório, 2 min; 429, o Retry-After; sem credencial, 0.
std::int64_t cacheTtlMs(CacheOutcome outcome, std::string_view releaseDate, int todayDays,
                        int retryAfterMs = 0, const RightsPolicy *policy = nullptr);
// Dias desde 1970-01-01 para AAAA[-MM[-DD]]; -1 se inválida.
int civilDays(std::string_view isoDate);
bool isRecentRelease(std::string_view releaseDate, int todayDays);
std::string lyricsCacheKey(const TrackIdentity &track);
std::string translationCacheKey(std::string_view revision, std::string_view target, std::string_view providerId,
                                std::string_view model, std::string_view promptVersion, std::string_view policyVersion);
std::string fnv1a64Hex(std::string_view data);

// ---------------------------------------------------------------- LRCLIB (API documentada)
struct HttpRequest {
    std::string providerId;
    std::string method = "GET"; // GET | POST | LEGACY (a plataforma roda KuGou, Migu e lyrics.ovh)
    std::string url;
    std::vector<std::pair<std::string, std::string>> headers; // podem conter chave: nunca registrar
    std::string body;
    int timeoutMs = 7000;
    int delayBeforeMs = 0;
    std::size_t billableChars = 0;
};
std::string urlEncode(std::string_view text);

struct LookupResult {
    bool found = false, instrumental = false, synced = false;
    std::string providerId, providerLabel, sourceKind;
    std::string text; // LRC ou texto simples, nunca registrado em log
    std::string matchedTitle, matchedArtist, matchedAlbum;
    int matchedDurationMs = 0;
    int score = 0;
    std::string status;   // ready | not_found | instrumental | unavailable | rate_limited | invalid_match
    std::string detail;   // motivo curto, sem conteúdo da letra
    int retryAfterMs = 0;
    std::vector<std::string> attempts; // "lrclib:get:404", "lrclib:search:rejected:version_mismatch"...
    // Crédito da fonte (Unison exige "Letra do Unison" + quem enviou, com links).
    std::string sourceUrl, contributor, contributorUrl;
    std::string matchedBy; // isrc | title | romaji | album | song_artist | linked_video
};

struct LookupConfig {
    bool lrclib = true;
    bool unison = true;   // Unison (Better Lyrics): leitura sem chave, licença comunitária
    bool netease = true;  // herdada (0.19.0): endpoint não documentado, só memória
    bool qqmusic = true;  // herdada (0.19.0): endpoint não documentado, só memória
    bool karalyr = true;  // Karalyr: API aberta compatível com LRCLIB (karaokê por palavra)
    bool legacy = true;   // KuGou, Migu, lyrics.ovh (código de cada plataforma)
    int maxRequests = 6;  // orçamento do LRCLIB por faixa
    int timeoutMs = 4000; // por pedido (meta de 3–4 s por fonte)
    std::string userAgent = "TonalHub (https://github.com/mikerock12/tonal-hub)";
};

// Máquina de estados da busca: LRCLIB /api/get -> Unison -> LRCLIB /api/search por variante ->
// NetEase -> QQ Music -> Karalyr -> fontes herdadas da plataforma.
// A plataforma chama next(), executa, entrega consume()/consumeLegacy() e repete até done().
class LyricsLookup {
public:
    LyricsLookup(TrackIdentity track, AliasTable aliases, LookupConfig config);
    std::optional<HttpRequest> next();
    void consume(int status, std::string_view retryAfter, std::string_view body);
    // Resultado das fontes herdadas: valida texto e etiqueta antes de aceitar.
    void consumeLegacy(bool found, bool instrumental, std::string_view providerId, std::string_view providerLabel,
                       std::string_view synced, std::string_view plain, bool hadNetworkError);
    // Orçamento total esgotado (meta de 8 s por faixa): encerra sem inventar ausência quando houve erro.
    void expire(std::string_view why);
    bool done() const { return m_done; }
    const LookupResult &result() const { return m_result; }

private:
    enum class Step { Get, Unison, Search, NetEase, NetEaseLyric, Qq, QqLyric, Karalyr, Legacy, Finished };
    void finish(std::string status, std::string detail = {});
    bool acceptRecord(const json::Value &record, std::string_view how, std::string_view provider = "lrclib");
    bool acceptUnison(const json::Value &data);
    void acceptText(std::string_view providerId, std::string_view label, std::string text, bool synced, const Candidate &c,
                    int score, std::string_view matchedBy);
    Step afterSearch() const;
    void advanceFrom(Step step);
    TrackIdentity m_track;
    AliasTable m_aliases;
    LookupConfig m_config;
    std::vector<SearchVariant> m_variants;
    Step m_step = Step::Get;
    Step m_pending = Step::Get; // passo do pedido em curso
    std::size_t m_variant = 0;
    int m_requests = 0, m_stepQueries = 0;
    std::string m_pickedId, m_pickedTitle, m_pickedArtist, m_pickedAlbum, m_pickedHow;
    int m_pickedDurationMs = 0;
    bool m_hadError = false, m_rateLimited = false, m_awaiting = false, m_done = false;
    LookupResult m_result;
};

// Escolha de candidato em respostas de busca NetEase/QQ (exposta para testes): artista com apelidos,
// título (inclusive kana romanizado) ou identidade pelo álbum. Retorna índice ou -1 e o motivo.
int pickCatalogCandidate(const TrackIdentity &track, const std::vector<Candidate> &candidates, const AliasTable &aliases,
                         std::string &how);

// ---------------------------------------------------------------- traduções
// ContextualAi e DeepL só existem para ler traduções guardadas pela 0.24.0; nenhuma é pedida.
enum class TranslationKind { Official, Human, PublishedUnknown, ContextualAi, DeepL, Google, LocalUser, TranslationMemory };
std::string_view translationKindId(TranslationKind kind);
std::string_view translationKindLabel(TranslationKind kind);

enum class Alignment { Exact, Block, Unavailable };
std::string_view alignmentId(Alignment a);

struct TranslatedBlock {
    std::vector<std::string> lineIds;
    std::string text;
    Alignment alignment = Alignment::Exact;
};

struct Translation {
    std::string originalRevision, language = std::string(kDefaultTarget), sourceLanguage;
    TranslationKind kind = TranslationKind::Google;
    std::string providerId, providerLabel, model, promptVersion;
    std::vector<TranslatedBlock> blocks;
    std::string unalignedText;
    std::string status = "unavailable"; // ready | partial | unavailable | unconfigured | rate_limited | not_needed | rights_restricted
    double completeness = 0;            // 0..1 das linhas com texto
    std::vector<std::string> warnings;  // códigos curtos, sem trechos da letra
    std::vector<std::string> attempts;  // "mymemory:quota", "google_web:ok", "google_web:chars:528"...
    std::string detail;
};
std::string serializeTranslation(const Translation &t);
std::optional<Translation> parseTranslation(std::string_view jsonText);

struct ProviderSettings {
    std::string id;     // google_web | mymemory
    bool enabled = false;
};

struct ChainConfig {
    std::vector<ProviderSettings> providers; // na ordem automática; a plataforma inclui só os habilitados
    std::string manualProvider;              // "" = automático
    std::string target = std::string(kDefaultTarget);
    std::string title, artist;               // só para diagnóstico; nunca enviados ao tradutor
    int budgetMs = 10000;                    // meta: tentativa automática em até 8–10 s
    std::size_t maxChars = 60000;            // proteção por faixa
    // Cota gratuita do MyMemory que ainda resta hoje neste aparelho (a plataforma conta e guarda por
    // dia UTC). Sem saldo para a letra, a cadeia pula para o Google e registra "mymemory:daily_quota".
    std::size_t myMemoryCharsLeft = 5000;
    // Identificação enviada aos tradutores. O Google manda o User-Agent padrão do Android ("Dalvik/…")
    // para a página de captcha (HTTP 302 para /sorry): todo pedido da cadeia leva este cabeçalho.
    std::string userAgent = "TonalHub (https://github.com/mikerock12/tonal-hub)";
    const RightsPolicy *sourceRights = nullptr;
};

// Ordem automática (pedido do usuário, 09/12/2026): MyMemory até a cota diária gratuita acabar ->
// Google Tradutor web (legado, em blocos). A tradução importada pelo
// usuário e o cache são aplicados pela plataforma antes da cadeia.
std::vector<std::string> automaticTranslationOrder();
// Par de idiomas do MyMemory para a letra ("ja" -> "ja|pt-BR"); vazio se o idioma não foi detectado.
std::string myMemoryLangPair(std::string_view sourceLanguage, std::string_view target);

// Pedido de tradução por provedor: blocos de linhas (sem uma chamada por linha), versos repetidos
// enviados uma vez. Se o serviço não devolver o mesmo número de linhas, o bloco vira lacuna marcada.
class TranslationJob {
public:
    TranslationJob(std::vector<Line> lines, ProviderSettings provider, std::string target,
                   std::string title, std::string artist, std::string sourceLanguage);
    std::optional<HttpRequest> next();
    void consume(int status, std::string_view retryAfter, std::string_view body);
    bool done() const { return m_done; }
    bool succeeded() const { return m_ok; }
    HttpOutcome lastOutcome() const { return m_outcome; }
    Translation result() const;
    std::string failure() const { return m_failure; }
    void setUserAgent(std::string userAgent) { m_userAgent = std::move(userAgent); }

private:
    std::string m_userAgent;
    void buildBatches();
    bool parseGoogleWeb(std::string_view body, std::size_t batch);
    bool parseMyMemory(std::string_view body, std::size_t batch);
    bool applyBatch(const std::vector<std::string> &translated, std::size_t batch);
    std::vector<Line> m_lines;
    ProviderSettings m_provider;
    std::string m_target, m_title, m_artist, m_source;
    struct Batch { std::vector<std::size_t> lines; std::vector<std::size_t> context; std::vector<std::string> unique; };
    std::vector<Batch> m_batches;
    std::size_t m_batch = 0;
    int m_attempt = 0;
    bool m_done = false, m_ok = false;
    std::vector<TranslatedBlock> m_blocks;
    std::vector<std::string> m_warnings;
    HttpOutcome m_outcome;
    std::string m_failure;
};

// Cadeia de fallback: tenta cada provedor permitido; para no primeiro resultado aceito.
class TranslationChain {
public:
    TranslationChain(std::vector<Line> lines, ChainConfig config);
    std::optional<HttpRequest> next(std::int64_t elapsedMs);
    void consume(int status, std::string_view retryAfter, std::string_view body);
    bool done() const { return m_done; }
    const Translation &result() const { return m_result; }
    // Provedor do pedido em curso e desfecho do último (para o disjuntor da plataforma).
    std::string currentProvider() const;
    HttpOutcome lastOutcome() const { return m_lastOutcome; }

private:
    void advance();
    void finish();
    std::vector<Line> m_lines;
    ChainConfig m_config;
    std::vector<ProviderSettings> m_queue;
    std::size_t m_index = 0;
    std::optional<TranslationJob> m_job;
    std::size_t m_charsSent = 0;
    bool m_done = false;
    Translation m_result;
    HttpOutcome m_lastOutcome;
    std::vector<std::string> m_attempts;
    std::map<std::string, std::size_t> m_sentBy;
};

// Valida blocos contra as linhas (IDs conhecidos, ordem, duplicatas, cobertura, tamanho, cópia
// do original, marcas de instrução) e calcula completude. Usada por todos os provedores e pela
// tradução importada pelo usuário.
struct ValidationReport {
    bool ok = false;
    double completeness = 0;
    std::vector<std::string> warnings;
};
ValidationReport validateBlocks(const std::vector<Line> &lines, std::vector<TranslatedBlock> &blocks);

// Tradução colada pelo usuário: uma linha por linha não vazia da letra (ou por linha total).
Translation importUserTranslation(const std::vector<Line> &lines, std::string_view text);

// ---------------------------------------------------------------- exibição
struct DisplayLine {
    std::string id;
    int startMs = -1;
    std::string original;
    std::string bilingual;   // tradução sob esta linha no modo bilíngue (última linha do bloco)
    std::string only;        // texto desta linha no modo só tradução (primeira linha do bloco)
    int blockStart = 0;      // índice da primeira linha do bloco (destaque no só tradução)
    bool continuation = false; // linha interna de bloco N:1: oculta no só tradução
    bool gap = false;        // linha com texto e sem tradução (lacuna marcada, nunca inventada)
};
std::vector<DisplayLine> alignForDisplay(const std::vector<Line> &lines, const Translation *translation);
// Linha exibida (índice) que deve ficar em destaque para a linha original ativa.
int activeRow(const std::vector<DisplayLine> &rows, int originalIndex, ViewMode mode);

// ---------------------------------------------------------------- referências externas
struct ReferenceLink { std::string providerId, label, url; };
// Links de consulta humana (abrem no navegador; o app não lê o conteúdo dessas páginas).
// lyricsLanguage: idioma detectado da letra carregada ("ja" inclui Uta-Net/UtaTen).
std::vector<ReferenceLink> referenceLinks(const TrackIdentity &track, std::string_view lyricsLanguage = {});

// ---------------------------------------------------------------- ponte JSON (JNI)
// Rótulo da fonte com crédito ("Letra do Unison · enviada por X"), sem conteúdo da letra.
std::string attributionText(const LookupResult &result);
// Aviso para o painel quando a cadeia trocou de serviço (ex.: cota diária do MyMemory esgotada e a
// tradução veio do Google). Vazio quando não há nada a informar.
std::string translationNotice(const Translation &t);
// Caracteres efetivamente enviados ao MyMemory por esta cadeia (a plataforma soma à cota do dia).
std::size_t charsSentTo(const Translation &t, std::string_view providerId);
// A cadeia informou cota do MyMemory esgotada (resposta do serviço ou saldo local zerado).
bool myMemoryQuotaHit(const Translation &t);

// Uma entrada para o Android: op + argumentos JSON -> resultado JSON. Windows usa a API C++.
std::string dispatch(std::string_view op, std::string_view argsJson);

} // namespace tonal::lyrics::engine
