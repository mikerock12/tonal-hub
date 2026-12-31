#include "DevLogController.h"

#include <QClipboard>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QLoggingCategory>
#include <QPointer>
#include <QSaveFile>
#include <QSessionManager>
#include <QStandardPaths>
#include <QSysInfo>
#include <QThreadPool>
#include <cstring>
#include <exception>

#ifdef Q_OS_WIN
#define NOMINMAX
#include <windows.h>
#endif

namespace td = tonal::diagnostics;
namespace {
td::Journal *g_journal = nullptr;
QtMessageHandler g_previousHandler = nullptr;

void sink(td::Level level, const char *area, const char *text) {
    if (g_journal)
        g_journal->add(level, area, text);
}

void messageHandler(QtMsgType type, const QMessageLogContext &context, const QString &message) {
    if (g_journal && type != QtDebugMsg && type != QtInfoMsg) {
        const QByteArray category = context.category ? context.category : "";
        // O motor Spotify já registra as próprias linhas (LibrespotProcess::logDiagnostic).
        if (category != "tonal.librespot") {
            const auto level = type == QtWarningMsg ? td::Level::Warn
                               : type == QtFatalMsg ? td::Level::Crash : td::Level::Error;
            const QByteArray area = category.isEmpty() || category == "default" || category == "qml"
                                        ? QByteArray("interface") : category;
            const QByteArray text = message.left(1500).toUtf8();
            if (type == QtFatalMsg)
                g_journal->addNow(level, area.constData(), text.constData());
            else
                g_journal->add(level, area.constData(), text.constData());
        }
    }
    if (g_previousHandler)
        g_previousHandler(type, context, message);
}

#ifdef Q_OS_WIN
// Durante uma queda a memória do processo pode estar corrompida: nada de heap, Qt ou diário aqui.
// O endereço vai para um arquivo próprio e entra no log na próxima abertura.
wchar_t g_crashFile[MAX_PATH] = L"";
LPTOP_LEVEL_EXCEPTION_FILTER g_previousFilter = nullptr;
std::terminate_handler g_previousTerminate = nullptr;

void writeCrash(const char *text) {
    if (!g_crashFile[0])
        return;
    const HANDLE file = CreateFileW(g_crashFile, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return;
    DWORD done = 0;
    WriteFile(file, text, DWORD(std::strlen(text)), &done, nullptr);
    CloseHandle(file);
}

LONG WINAPI crashFilter(EXCEPTION_POINTERS *info) {
    char line[256] = "";
    char module[MAX_PATH] = "?";
    const void *address = info && info->ExceptionRecord ? info->ExceptionRecord->ExceptionAddress : nullptr;
    const unsigned long code = info && info->ExceptionRecord ? info->ExceptionRecord->ExceptionCode : 0;
    HMODULE handle = nullptr;
    unsigned long offset = 0;
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           static_cast<LPCSTR>(address), &handle)) {
        GetModuleFileNameA(handle, module, MAX_PATH);
        module[MAX_PATH - 1] = 0;
        offset = static_cast<unsigned long>(static_cast<const char *>(address) - reinterpret_cast<const char *>(handle));
    }
    const char *name = module;
    for (const char *p = module; *p; ++p)
        if (*p == '\\')
            name = p + 1;
    wsprintfA(line, "O programa caiu: codigo 0x%08lX em %.80s+0x%lX", code, name, offset);
    writeCrash(line);
    return g_previousFilter ? g_previousFilter(info) : EXCEPTION_CONTINUE_SEARCH;
}

void terminateHandler() {
    writeCrash("O programa caiu: excecao C++ nao tratada");
    if (g_previousTerminate)
        g_previousTerminate();
    std::abort();
}
#endif
}

DevLogController::DevLogController(const QString &app, const QString &directory, QObject *parent)
    : QObject(parent), m_app(app) {
    const QString crashFile = QDir(directory).filePath(QStringLiteral("crash.txt"));
    bool unexpected = false;
    const QString title = QStringLiteral("%1 • %2 • Qt %3").arg(app, QSysInfo::prettyProductName(), QString::fromLatin1(qVersion()));
    if (!m_journal.open(directory.toStdString(), title.toStdString(), &unexpected))
        return;
    QFile crash(crashFile);
    if (crash.open(QIODevice::ReadOnly)) {
        const QByteArray text = "Abertura anterior: " + crash.read(400);
        crash.close();
        crash.remove();
        m_journal.add(td::Level::Crash, "queda", text.constData());
    } else if (unexpected) {
        m_journal.add(td::Level::Crash, "queda",
                      "A abertura anterior terminou sem o encerramento normal (queda, processo finalizado ou falta de energia)");
    }
    g_journal = &m_journal;
    td::activeSink.store(&sink, std::memory_order_release);
    g_previousHandler = qInstallMessageHandler(messageHandler);
#ifdef Q_OS_WIN
    const std::wstring native = QDir::toNativeSeparators(crashFile).toStdWString();
    if (native.size() < MAX_PATH)
        std::wmemcpy(g_crashFile, native.c_str(), native.size() + 1);
    g_previousFilter = SetUnhandledExceptionFilter(crashFilter);
    g_previousTerminate = std::set_terminate(terminateHandler);
#endif

    // A vigia só começa quando o laço de eventos roda: abrir a janela num PC lento não é travamento.
    m_beat.setInterval(2000);
    m_beat.setTimerType(Qt::VeryCoarseTimer);
    connect(&m_beat, &QTimer::timeout, this, [this, started = false]() mutable {
        if (!started) {
            started = true;
            m_journal.watch(true);
        }
        m_journal.beat();
    });
    m_beat.start();
    m_health.setInterval(60000);
    m_health.setTimerType(Qt::VeryCoarseTimer);
    connect(&m_health, &QTimer::timeout, this, [this] {
        if (!m_healthSource)
            return;
        const auto [playing, underruns] = m_healthSource();
        m_journal.health(playing, underruns);
    });
    m_health.start();
    if (auto *gui = qobject_cast<QGuiApplication *>(QCoreApplication::instance()))
        connect(gui, &QGuiApplication::commitDataRequest, this, [this](QSessionManager &) {
            m_journal.add(td::Level::Info, "sessão", "O Windows pediu para encerrar");
            m_journal.markClean();
        }, Qt::DirectConnection);
}

DevLogController::~DevLogController() {
    if (g_journal != &m_journal)
        return;
    td::activeSink.store(nullptr, std::memory_order_release);
    qInstallMessageHandler(g_previousHandler);
    g_previousHandler = nullptr;
#ifdef Q_OS_WIN
    SetUnhandledExceptionFilter(g_previousFilter);
    std::set_terminate(g_previousTerminate);
    g_crashFile[0] = 0;
#endif
    g_journal = nullptr;
    QThreadPool::globalInstance()->waitForDone(3000);   // leituras pendentes da tela
    m_journal.close("Encerrado normalmente");
}

void DevLogController::setHealthSource(std::function<std::pair<bool, qint64>()> source) {
    m_healthSource = std::move(source);
}

td::Info DevLogController::info() const {
    const auto now = QDateTime::currentDateTime();
    return {m_app.toStdString(),
            QStringLiteral("%1 (%2), %3").arg(QSysInfo::prettyProductName(), QSysInfo::kernelVersion(), QSysInfo::currentCpuArchitecture()).toStdString(),
            now.offsetFromUtc() / 60, now.toMSecsSinceEpoch()};
}

void DevLogController::setNotice(const QString &text) {
    m_notice = text;
    emit changed();
}

void DevLogController::refresh() {
    if (m_loading)
        return;
    m_loading = true;
    m_notice.clear();
    emit changed();
    const int offset = QDateTime::currentDateTime().offsetFromUtc() / 60;
    QPointer<DevLogController> self(this);
    QThreadPool::globalInstance()->start([self, offset, journal = &m_journal] {
        const auto all = journal->read();
        const auto summary = td::summarize(all);
        QVariantList rows;
        for (auto it = all.rbegin(); it != all.rend() && rows.size() < 400; ++it)
            rows.append(QVariantMap{{"time", QString::fromStdString(td::localTime(it->atMs, offset))},
                                    {"level", QString::fromUtf8(td::levelName(it->level))},
                                    {"problem", it->level >= td::Level::Warn},
                                    {"area", QString::fromStdString(it->area)},
                                    {"text", QString::fromStdString(it->text)}});
        QMetaObject::invokeMethod(QCoreApplication::instance(), [self, rows, summary] {
            if (!self)
                return;
            self->m_entries = rows;
            self->m_headline = QString::fromStdString(td::headline(summary));
            self->m_healthy = summary.healthy();
            self->m_loading = false;
            emit self->changed();
        });
    });
}

QUrl DevLogController::suggestedFile() const {
    const auto data = info();
    const auto name = QString::fromStdString(td::fileName(data.app, data.nowMs, data.utcOffsetMinutes));
    QString folder = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    if (folder.isEmpty())
        folder = QDir::homePath();
    return QUrl::fromLocalFile(QDir(folder).filePath(name));
}

bool DevLogController::save(const QUrl &file) {
    if (!file.isLocalFile())
        return false;
    const auto text = td::toText(info(), m_journal.read());
    QSaveFile out(file.toLocalFile());
    const bool ok = out.open(QIODevice::WriteOnly) && out.write(text.data(), qint64(text.size())) == qint64(text.size()) && out.commit();
    m_journal.add(ok ? td::Level::Info : td::Level::Error, "log", ok ? "Log exportado" : "Não foi possível salvar o log exportado");
    setNotice(ok ? tr("Log salvo em %1").arg(QDir::toNativeSeparators(file.toLocalFile()))
                 : tr("Não foi possível salvar o arquivo. Escolha outra pasta."));
    return ok;
}

void DevLogController::copy() {
    auto text = QString::fromStdString(td::toText(info(), m_journal.read()));
    if (text.startsWith(QChar(0xFEFF)))
        text.remove(0, 1);
    QGuiApplication::clipboard()->setText(text);
    setNotice(tr("Log copiado."));
}

void DevLogController::clear() {
    m_journal.clear();
    refresh();
}
