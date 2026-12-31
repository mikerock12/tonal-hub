#pragma once
// Log de sistema no Windows (Configurações → Logs dev), usado pelo Tonalify e pelo IndieTonal.
// O formato, a limpeza de dados pessoais e o arquivo ficam em DevLog.hpp, iguais aos do Android.
#include "DevLog.hpp"
#include <QObject>
#include <QTimer>
#include <QUrl>
#include <QVariantList>
#include <functional>

class DevLogController : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString headline READ headline NOTIFY changed)
    Q_PROPERTY(bool healthy READ healthy NOTIFY changed)
    Q_PROPERTY(bool loading READ loading NOTIFY changed)
    Q_PROPERTY(QVariantList entries READ entries NOTIFY changed)
    Q_PROPERTY(QString notice READ notice NOTIFY changed)

public:
    // `app` = "Tonalify 0.29.0"; `directory` = pasta privada do app.
    explicit DevLogController(const QString &app, const QString &directory, QObject *parent = nullptr);
    ~DevLogController() override;

    // Lido cerca de uma vez por minuto na thread da interface: {tocando aqui, interrupções do áudio}.
    void setHealthSource(std::function<std::pair<bool, qint64>()> source);

    QString headline() const { return m_headline; }
    bool healthy() const { return m_healthy; }
    bool loading() const { return m_loading; }
    QVariantList entries() const { return m_entries; }
    QString notice() const { return m_notice; }

    Q_INVOKABLE void refresh();
    Q_INVOKABLE QUrl suggestedFile() const;
    Q_INVOKABLE bool save(const QUrl &file);
    Q_INVOKABLE void copy();
    Q_INVOKABLE void clear();

    tonal::diagnostics::Journal &journal() { return m_journal; }

signals:
    void changed();

private:
    tonal::diagnostics::Info info() const;
    void setNotice(const QString &text);

    tonal::diagnostics::Journal m_journal;
    QString m_app;
    QTimer m_beat, m_health;
    std::function<std::pair<bool, qint64>()> m_healthSource;
    QString m_headline, m_notice;
    QVariantList m_entries;
    bool m_healthy = true, m_loading = false;
};
