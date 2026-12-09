.pragma library
// Regras de exibição dos três modos da letra (0.24.0), iguais em todos os painéis do Windows:
// Tonalify (LyricsPage), MusicPanel (IndieTonal e Tonalify) e tela cheia. O alinhamento por bloco
// vem pronto do núcleo C++ (src/lyrics): aqui só se escolhe o que mostrar em cada linha.
//
// Linha: {time, text, translation (sob a última linha do bloco), only (primeira linha do bloco),
//         continuation (linha interna de bloco N:1), gap (sem tradução), block (índice do bloco)}.

function translated(info) {
    return !!info && (info.status === "ready" || info.status === "partial")
}

// Modo só tradução: linhas internas de um bloco N:1 somem (a tradução fica na primeira).
function rowVisible(row, mode, info) {
    return !(mode === "translation_only" && translated(info) && row && row.continuation)
}

// Texto principal da linha. Sem tradução disponível, o modo só tradução mostra o original
// (marcado por originalFallback) em vez de uma tela vazia; nunca inventa texto.
function mainText(row, mode, info, synced) {
    if (!row) return ""
    if (mode === "translation_only" && translated(info) && row.only) return row.only
    if (row.text !== "") return row.text
    return synced ? "♪" : " "
}

function originalFallback(row, mode, info) {
    return mode === "translation_only" && !!row && row.text !== "" && (!translated(info) || !row.only)
}

// Segunda linha (modo bilíngue): tradução do bloco ou a lacuna marcada.
function secondText(row, mode, info) {
    if (mode !== "bilingual" || !row) return ""
    if (row.translation) return row.translation
    if (row.gap && translated(info)) return "— sem tradução —"
    return ""
}

// Índice em destaque: no só tradução, a primeira linha do bloco da linha que toca.
function activeIndex(rows, current, mode, info) {
    if (mode === "translation_only" && translated(info) && rows && current >= 0 && current < rows.length) {
        const block = rows[current].block
        if (block !== undefined && block !== null) return block
    }
    return current
}

function sourceText(info, lyricSource) {
    let parts = []
    if (lyricSource) parts.push("Letra: " + lyricSource)
    if (translated(info)) {
        // kindLabel já nomeia o serviço ("Tradução automática (MyMemory)").
        let t = "Tradução: " + info.kindLabel
        if (info.status === "partial") t += " • parcial " + Math.round((info.completeness || 0) * 100) + "%"
        parts.push(t)
    } else if (info && info.statusLabel) {
        parts.push(info.statusLabel)
    }
    // Troca automática de serviço (cota diária do MyMemory esgotada -> Google) sempre aparece.
    if (info && info.notice) parts.push(info.notice)
    return parts.join("  ·  ")
}
