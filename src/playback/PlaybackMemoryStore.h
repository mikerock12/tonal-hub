#pragma once

#include "playback/PlaybackMemory.hpp"

#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <optional>
#include <string_view>

// Persistência atômica (QSaveFile) sobre o núcleo portátil tonal::playback::PlaybackMemory.
// Compartilhada por Tonalify e IndieTonal no Windows (fora do callback de áudio).
class PlaybackMemoryStore : public QObject {
    Q_OBJECT

public:
    explicit PlaybackMemoryStore(const QString &filePath = {}, QObject *parent = nullptr);

    void setFilePath(const QString &path) { m_filePath = path; }
    QString filePath() const { return m_filePath; }

    bool saveSnapshot(const tonal::playback::PlaybackSnapshot &snapshot) const;
    std::optional<tonal::playback::PlaybackSnapshot> loadSnapshot() const;
    Q_INVOKABLE void clearState() const;

    // Interface QML para o IndieTonal (faixa atual, fila, índice, posição e contexto).
    Q_INVOKABLE bool saveIndieState(const QVariantMap &current,
                                    const QVariantList &queue,
                                    int queueIndex,
                                    int positionMs,
                                    const QString &contextTitle = {},
                                    const QString &contextType = {}) const;
    Q_INVOKABLE QVariantMap loadIndieState() const;
    Q_INVOKABLE void armResumePosition(int ms) { m_armedResumeMs = ms > 0 ? ms : 0; }
    int takeResumePosition() {
        const int v = m_armedResumeMs;
        m_armedResumeMs = 0;
        return v;
    }

    static tonal::playback::MemoryTrack trackFromVariant(const QVariantMap &map,
                                                         std::string_view mode);
    static QVariantMap trackToVariant(const tonal::playback::MemoryTrack &track,
                                      bool spotifyQueueRow = false);
    static QVariantMap trackToOrderedRow(const tonal::playback::MemoryTrack &track);

private:
    QString m_filePath;
    int m_armedResumeMs = 0;
};
