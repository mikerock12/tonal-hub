#include "LibrespotProcess.h"
#include "diagnostics/DevNote.hpp"
#include "audio/AudioEngine.hpp"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLoggingCategory>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <algorithm>
#include <QSettings>
#include <QStandardPaths>
#include <QSysInfo>
#include <QUrl>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace {
// Erros sempre aparecem; o log completo só com
// QT_LOGGING_RULES="tonal.librespot.debug=true".
Q_LOGGING_CATEGORY(lcLibrespot, "tonal.librespot", QtInfoMsg)
} // namespace

LibrespotProcess::LibrespotProcess(QObject *parent, const QString &storageRoot)
    : QObject(parent), m_storageRoot(storageRoot) {
  QString host = QSysInfo::machineHostName();
  if (host.isEmpty())
    host = QStringLiteral("PC");
  m_deviceName = QStringLiteral("Tonal @ %1").arg(host);

  QSettings s;
  m_bitrate = s.value(QStringLiteral("librespot/bitrate"), 320).toInt();
  m_exe = s.value(QStringLiteral("librespot/path")).toString();
  if (m_exe.isEmpty() || !QFileInfo::exists(m_exe))
    m_exe = findExecutable();

  m_process.setProcessChannelMode(QProcess::SeparateChannels);
#ifdef Q_OS_WIN
  // Garante que nenhuma janela de console apareça.
  m_process.setCreateProcessArgumentsModifier(
      [this](QProcess::CreateProcessArguments *args) {
        args->flags |= CREATE_NO_WINDOW;
        if (m_pcmWriter) {
          args->inheritHandles = true;
          args->startupInfo->dwFlags |= STARTF_USESTDHANDLES;
          args->startupInfo->hStdOutput = reinterpret_cast<HANDLE>(m_pcmWriter);
        }
      });
#endif
  connect(&m_process, &QProcess::readyReadStandardError, this,
          &LibrespotProcess::onReadyRead);
  connect(&m_process, &QProcess::readyReadStandardOutput, this,
          &LibrespotProcess::onReadyRead);
  connect(&m_process, &QProcess::started, this, [this] {
    if (m_audio && m_pcmWriter)
      m_audio->spotifyStarted();
    m_lastPcmFrames = 0;
    m_pcmProgressClock.start();
    if (m_pcmWriter)
      m_healthTimer.start();
    logDiagnostic("process started");
  });
  connect(&m_process, &QProcess::finished, this, &LibrespotProcess::onFinished);
  connect(&m_process, &QProcess::started, this, &LibrespotProcess::attachToJob);
  connect(&m_process, &QProcess::errorOccurred, this,
          [this](QProcess::ProcessError err) {
            if (err == QProcess::FailedToStart) {
              if (m_audio) {
                m_audio->spotifyStarted();
                m_audio->stopSpotify();
              }
              m_pcmWriter = 0;
              m_healthTimer.stop();
              logDiagnostic("process failed to start");
              setState(NotFound, tr("Não consegui iniciar o librespot: %1")
                                     .arg(m_process.errorString()));
            }
          });

  m_restartTimer.setSingleShot(true);
  connect(&m_restartTimer, &QTimer::timeout, this, &LibrespotProcess::start);
  m_terminateTimer.setSingleShot(true);
  connect(&m_terminateTimer, &QTimer::timeout, this, [this] {
    if (m_restartRequested && m_process.state() != QProcess::NotRunning)
      m_process.kill();
  });
  m_healthTimer.setInterval(1000);
  connect(&m_healthTimer, &QTimer::timeout, this,
          &LibrespotProcess::checkPlaybackHealth);
}

LibrespotProcess::~LibrespotProcess() { stop(); }

void LibrespotProcess::setAudioEngine(tonal::audio::AudioEngine *engine) {
  m_audio = engine;
  connect(engine, &tonal::audio::AudioEngine::streamConfigurationChanged, this,
          [this] {
            if (m_process.state() != QProcess::NotRunning)
              restart();
          });
  connect(engine, &tonal::audio::AudioEngine::backendFailed, this,
          [this](const QString &) {
            if (m_process.state() != QProcess::NotRunning)
              beginRestart(true, "audio output failure");
          });
  connect(engine, &tonal::audio::AudioEngine::spotifyInputEnded, this, [this] {
    if (m_process.state() != QProcess::NotRunning)
      beginRestart(true, "PCM input closed unexpectedly");
  });
  connect(engine, &tonal::audio::AudioEngine::spotifyInputInvalid, this,
          [this](const QString &reason) {
            if (m_process.state() != QProcess::NotRunning)
              beginRestart(true, "invalid PCM: " + reason);
          });
}

QString LibrespotProcess::findExecutable() const {
#ifdef Q_OS_WIN
  const QString name = QStringLiteral("librespot.exe");
#else
  const QString name = QStringLiteral("librespot");
#endif
  // 1) ao lado do Tonal.exe
  const QString local =
      QDir(QCoreApplication::applicationDirPath()).filePath(name);
  if (QFileInfo::exists(local))
    return local;
  // 2) no PATH
  const QString inPath =
      QStandardPaths::findExecutable(QStringLiteral("librespot"));
  if (!inPath.isEmpty())
    return inPath;
  // 3) onde o "cargo install librespot" coloca
  const QString cargo =
      QDir::home().filePath(QStringLiteral(".cargo/bin/") + name);
  if (QFileInfo::exists(cargo))
    return cargo;
  return {};
}

QString LibrespotProcess::cacheDir() const {
  const QString dir =
      (m_storageRoot.isEmpty() ? QStandardPaths::writableLocation(
                                     QStandardPaths::AppLocalDataLocation)
                               : m_storageRoot) +
      QStringLiteral("/librespot");
  QDir().mkpath(dir);
  return dir;
}

bool LibrespotProcess::hasCachedCredentials() const {
  return QFileInfo::exists(
      QDir(cacheDir()).filePath(QStringLiteral("credentials.json")));
}

void LibrespotProcess::setExecutablePath(const QString &path) {
  QString p = path;
  if (p.startsWith(QLatin1String("file:")))
    p = QUrl(p).toLocalFile();
  m_exe = p;
  QSettings().setValue(QStringLiteral("librespot/path"), m_exe);
  emit executablePathChanged();
  restart();
}

void LibrespotProcess::setBitrate(int kbps) {
  if (kbps != 96 && kbps != 160 && kbps != 320)
    kbps = 320;
  if (kbps == m_bitrate)
    return;
  m_bitrate = kbps;
  QSettings().setValue(QStringLiteral("librespot/bitrate"), m_bitrate);
  emit bitrateChanged();
  if (m_process.state() != QProcess::NotRunning)
    restart();
}

void LibrespotProcess::start() {
  if (m_audio && m_audio->localActive())
    return;
  if (m_process.state() != QProcess::NotRunning)
    return;
  m_restartTimer.stop();
  m_restartRequested = false;
  m_queueControlReady = false;
  m_queueLoadReady = false;
  m_queueResumeReady = false;

  if (m_exe.isEmpty() || !QFileInfo::exists(m_exe))
    m_exe = findExecutable();
  if (m_exe.isEmpty()) {
    setState(NotFound, tr("librespot não encontrado. Rode \"cargo install "
                          "librespot --locked\" "
                          "ou coloque o librespot.exe ao lado do Tonal.exe."));
    return;
  }

  const QString cache = cacheDir();
  QStringList args{
      QStringLiteral("--name"),
      m_deviceName,
      QStringLiteral("--device-type"),
      QStringLiteral("computer"),
      QStringLiteral("--bitrate"),
      QString::number(m_bitrate),
      QStringLiteral("--cache"),
      cache,
      QStringLiteral("--system-cache"),
      cache,
      QStringLiteral("--cache-size-limit"),
      QStringLiteral("1G"),
      QStringLiteral("--disable-discovery"),
      QStringLiteral("--initial-volume"),
      QString::number(
          QSettings().value(QStringLiteral("player/volume"), 60).toInt()),
  };
  if (!m_audio || m_audio->normalizationEnabled())
    args << QStringLiteral("--enable-volume-normalisation");
  m_pcmWriter = 0;
  // OAuth prints text to stdout. Complete first-time login in the original
  // backend, then restart with cached credentials before accepting raw PCM on
  // stdout.
  m_deferPcm = m_audio && m_audio->advancedEnabled() && !hasCachedCredentials();
  if (m_audio && m_audio->advancedEnabled() && !m_deferPcm)
    m_pcmWriter = m_audio->prepareSpotifyPipe();
  if (m_pcmWriter)
    args << QStringLiteral("--backend") << QStringLiteral("pipe")
         << QStringLiteral("--format") << QStringLiteral("F32");

  if (!hasCachedCredentials()) {
    // Primeiro uso: o librespot faz o próprio login OAuth no navegador
    // (é o mesmo fluxo do app oficial) e salva credentials.json no cache.
    args << QStringLiteral("--enable-oauth");
  }

  m_stopping = false;
  m_expectedPlayback = false;
  m_buffer.clear();
  auto environment = QProcessEnvironment::systemEnvironment();
  // State detection must keep working with a user's RUST_LOG=warn/error/off.
  // librespot-core 0.8 emits its authentication/ready event at INFO.
  QString logging =
      environment.value(QStringLiteral("RUST_LOG"), QStringLiteral("info")) +
      QStringLiteral(",librespot_core::session=info,librespot_connect=info");
  if (m_pcmWriter) {
    // Transport commands are emitted at debug level by the pinned librespot.
    // They go to stderr, separate from raw PCM, and cover Spotify Connect
    // controls too.
    logging += QStringLiteral(",librespot_playback::player=debug");
  }
  environment.insert(QStringLiteral("RUST_LOG"), logging);
  environment.insert(QStringLiteral("TONAL_QUEUE_STDIN"), QStringLiteral("1"));
  m_process.setProcessEnvironment(environment);
  setState(Starting, tr("Iniciando o motor de áudio..."));
  m_process.start(m_exe, args);
}

bool LibrespotProcess::queueEditingAvailable() const {
  return m_queueControlReady && m_state == Ready && m_process.state() == QProcess::Running;
}

bool LibrespotProcess::queueResumeAvailable() const {
  return m_queueResumeReady && queueEditingAvailable();
}

bool LibrespotProcess::writeQueueEdit(quint64 serial, const QStringList &uris) {
  if (!queueEditingAvailable() || m_process.bytesToWrite() > 0 ||
      uris.isEmpty() || uris.size() > 500)
    return false;
  const auto command = "editqueue|" + QByteArray::number(serial) + "|" +
                       uris.join(QLatin1Char(',')).toLatin1() + "\n";
  return m_process.write(command) == command.size();
}

bool LibrespotProcess::playQueue(const QStringList &uris) {
  static const QRegularExpression valid("^spotify:track:[A-Za-z0-9]{22}$");
  if (!m_queueLoadReady || !queueEditingAvailable() || uris.isEmpty() || uris.size() > 500 ||
      !std::all_of(uris.cbegin(), uris.cend(), [](const QString &uri){ return valid.match(uri).hasMatch(); }))
    return false;
  const auto command = "playqueue|" + uris.join(QLatin1Char(',')).toLatin1() + "\n";
  return m_process.write(command) == command.size();
}

bool LibrespotProcess::playQueueAt(const QStringList &uris, int index, int positionMs,
                                   const QString &repeatMode) {
  static const QRegularExpression valid("^spotify:(track|episode):[A-Za-z0-9]{22}$");
  if (!queueResumeAvailable() || uris.isEmpty() || uris.size() > 500 ||
      index < 0 || index >= uris.size() ||
      !std::all_of(uris.cbegin(), uris.cend(), [](const QString &uri){ return valid.match(uri).hasMatch(); }))
    return false;
  const QString repeat = (repeatMode == QLatin1String("context") || repeatMode == QLatin1String("track"))
                             ? repeatMode
                             : QStringLiteral("off");
  const auto command = "playqueue_at|" + QByteArray::number(qMax(0, positionMs)) + "|" +
                       QByteArray::number(index) + "|" + repeat.toLatin1() + "|" +
                       uris.join(QLatin1Char(',')).toLatin1() + "\n";
  return m_process.write(command) == command.size();
}

bool LibrespotProcess::playContextAt(const QString &contextUri, const QString &offsetUri,
                                     int offsetIndex, bool useOffsetIndex, int positionMs,
                                     bool shuffle, const QString &repeatMode) {
  static const QRegularExpression validCtx("^spotify:(album|playlist|artist|show):[A-Za-z0-9]{22}$");
  static const QRegularExpression validTrack("^spotify:(track|episode):[A-Za-z0-9]{22}$");
  const bool likedCtx = contextUri.startsWith(QLatin1String("spotify:user:")) &&
                        contextUri.endsWith(QLatin1String(":collection")) &&
                        contextUri.size() <= 160;
  if (!queueResumeAvailable() || (!validCtx.match(contextUri).hasMatch() && !likedCtx))
    return false;
  QByteArray offsetKind;
  QByteArray offsetValue;
  if (useOffsetIndex && offsetIndex >= 0) {
    offsetKind = "index";
    offsetValue = QByteArray::number(offsetIndex);
  } else if (validTrack.match(offsetUri).hasMatch()) {
    offsetKind = "uri";
    offsetValue = offsetUri.toLatin1();
  } else if (offsetIndex >= 0) {
    offsetKind = "index";
    offsetValue = QByteArray::number(offsetIndex);
  }
  const QString repeat = (repeatMode == QLatin1String("context") || repeatMode == QLatin1String("track"))
                             ? repeatMode
                             : QStringLiteral("off");
  const auto command = "playcontext_at|" + QByteArray::number(qMax(0, positionMs)) + "|" +
                       (shuffle ? "1" : "0") + "|" + repeat.toLatin1() + "|" +
                       offsetKind + "|" + offsetValue + "|" + contextUri.toLatin1() + "\n";
  return m_process.write(command) == command.size();
}

void LibrespotProcess::stop() {
  m_restartTimer.stop();
  m_terminateTimer.stop();
  m_healthTimer.stop();
  m_restartRequested = false;
  m_expectedPlayback = false;
  m_autoRestartBlocked = false;
  m_crashCount = 0;
  m_recoveryWindow.invalidate();
  m_stopping = true;
  // Primeiro pede para sair com Ctrl+C: o librespot avisa o Spotify que o
  // dispositivo saiu. Morto à força, a sessão antiga continua no servidor e,
  // quando ela expira (~2 min), o servidor derruba a sessão nova do mesmo
  // dispositivo.
  if (m_process.state() != QProcess::NotRunning &&
      (!requestGracefulExit() || !m_process.waitForFinished(3000))) {
    // librespot é um app de console: no Windows terminate() (WM_CLOSE) é
    // ignorado.
    m_process.kill();
    m_process.waitForFinished(2000);
  }
#ifdef Q_OS_WIN
  // Só agora, com o librespot já fora, o Tonal volta a aceitar Ctrl+C (ver
  // requestGracefulExit).
  SetConsoleCtrlHandler(nullptr, FALSE);
#endif
  setState(Stopped);
  m_pcmWriter = 0;
  if (m_audio)
    m_audio->stopSpotify();
  m_stopping = false;
}

bool LibrespotProcess::requestGracefulExit() {
#ifdef Q_OS_WIN
  // O Tonal é app GUI, sem console próprio: ele se anexa ao console oculto do
  // librespot (CREATE_NO_WINDOW), manda Ctrl+C para os processos desse console
  // e se desanexa. Enquanto isso o Tonal ignora o Ctrl+C, que também chega para
  // ele. O "ignorar" é herdado por processos filhos, por isso stop() só o
  // desfaz depois que o librespot terminou.
  if (!AttachConsole(static_cast<DWORD>(m_process.processId())))
    return false;
  SetConsoleCtrlHandler(nullptr, TRUE);
  const bool sent = GenerateConsoleCtrlEvent(CTRL_C_EVENT, 0);
  FreeConsole();
  return sent;
#else
  return false; // fora do Windows fica o kill(), como antes
#endif
}

void LibrespotProcess::restart() {
  m_crashCount = 0;
  m_recoveryWindow.invalidate();
  m_autoRestartBlocked = false;
  beginRestart(false, "requested restart");
}

void LibrespotProcess::beginRestart(bool automatic, const QString &reason) {
  if (m_stopping || m_restartRequested || m_restartTimer.isActive())
    return;
  if (automatic) {
    if (m_autoRestartBlocked)
      return;
    if (!m_recoveryWindow.isValid() || m_recoveryWindow.elapsed() > 300000) {
      m_recoveryWindow.start();
      m_crashCount = 0;
    }
    ++m_crashCount;
    m_autoRestartBlocked = m_crashCount > 3;
  }
  // Capture intent before changing Ready/local-device state or disposing PCM.
  emit sessionLost();
  m_expectedPlayback = false;
  m_healthTimer.stop();
  m_restartDelay = automatic ? m_restartBaseMs * m_crashCount : 0;
  logDiagnostic(QString("recovery reason=%1 attempt=%2 blocked=%3")
                    .arg(reason)
                    .arg(m_crashCount)
                    .arg(m_autoRestartBlocked));
  setState(
      m_autoRestartBlocked ? Crashed : Starting,
      m_autoRestartBlocked
          ? tr("O motor falhou repetidamente. Use Reiniciar motor de áudio.")
          : tr("Reconectando o motor de áudio…"));
  if (m_autoRestartBlocked) {
    if (m_process.state() != QProcess::NotRunning)
      m_process.kill();
    return;
  }
  m_restartRequested = true;
  if (m_process.state() == QProcess::NotRunning) {
    m_restartRequested = false;
    m_pcmWriter = 0;
    if (m_audio)
      m_audio->stopSpotify();
    m_restartTimer.start(m_restartDelay);
  } else {
    // Recovery never waits for a child on the GUI thread.
    if (!requestGracefulExit())
      m_process.kill();
    else
      m_terminateTimer.start(1500);
  }
}

void LibrespotProcess::setPlaybackExpected(bool playing) {
  if (playing != m_expectedPlayback) {
    m_expectedPlayback = playing;
    m_pcmProgressClock.start();
    m_lastPcmFrames = m_audio ? m_audio->spotifyFramesRead() : 0;
  }
}

void LibrespotProcess::checkPlaybackHealth() {
  if (!m_audio || !m_pcmWriter || !m_expectedPlayback || m_state != Ready ||
      m_process.state() != QProcess::Running || m_audio->localActive())
    return;
  const auto frames = m_audio->spotifyFramesRead();
  if (frames != m_lastPcmFrames) {
    m_lastPcmFrames = frames;
    m_pcmProgressClock.start();
  } else if (m_pcmProgressClock.isValid() &&
             m_pcmProgressClock.elapsed() >= m_stallTimeoutMs)
    beginRestart(true, "playback expected but no PCM progress");
}

// Nível no log de sistema. As linhas do librespot trazem o próprio nível.
static tonal::diagnostics::Level engineLevel(const QString &event) {
  using tonal::diagnostics::Level;
  if (event.contains(QLatin1String("panicked at")) || event.contains(QLatin1String("crash=1")) ||
      event.contains(QLatin1String("failed to start")) || event.contains(QLatin1String(" ERROR ")))
    return Level::Error;
  if (event.contains(QLatin1String(" WARN ")) || event.startsWith(QLatin1String("recovery ")))
    return Level::Warn;
  return event.contains(QLatin1String("engine ready")) ? Level::Ok : Level::Info;
}

QString LibrespotProcess::safeLog(QString line) {
  line.replace(QRegularExpression("https?://[^\\s<>\\\"]+"), "[URL]");
  line.replace(QRegularExpression("(?i)(bearer\\s+)[^\\s,;]+"),
               "\\1[redacted]");
  line.replace(QRegularExpression(
                   "(?i)((?:access_token|refresh_token|password|authorization|"
                   "code_verifier)[\\\"']?\\s*[:=]\\s*[\\\"']?)[^\\s,;\\\"']+"),
               "\\1[redacted]");
  return line.left(4096);
}

void LibrespotProcess::logDiagnostic(const QString &event) {
  const QByteArray text = safeLog(event).toUtf8();
  tonal::diagnostics::note(engineLevel(event), "motor Spotify", text.constData());
  const QString root =
      (m_storageRoot.isEmpty() ? QStandardPaths::writableLocation(
                                     QStandardPaths::AppLocalDataLocation)
                               : m_storageRoot) +
      "/diagnostics";
  if (!QDir().mkpath(root))
    return;
  const QString path = root + "/playback.log";
  if (QFileInfo(path).size() > 256 * 1024) {
    QFile::remove(path + ".1");
    QFile::rename(path, path + ".1");
  }
  QFile file(path);
  if (file.open(QIODevice::Append))
    file.write((QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs) +
                " " + safeLog(event) + "\n")
                   .toUtf8());
}

void LibrespotProcess::resetLogin() {
  stop();
  QFile::remove(QDir(cacheDir()).filePath(QStringLiteral("credentials.json")));
  m_crashCount = 0;
  start();
}

void LibrespotProcess::onReadyRead() {
  m_buffer += m_process.readAllStandardError();
  if (!m_pcmWriter)
    m_buffer += m_process.readAllStandardOutput();
  if (m_buffer.size() > 65536) {
    m_buffer = m_buffer.right(65536);
    logDiagnostic("oversized diagnostic line truncated");
  }
  int idx;
  while ((idx = m_buffer.indexOf('\n')) >= 0) {
    const QString line = QString::fromUtf8(m_buffer.left(idx)).trimmed();
    m_buffer.remove(0, idx + 1);
    if (!line.isEmpty())
      handleLine(line);
  }
}

void LibrespotProcess::handleLine(const QString &line) {
  if (line == QLatin1String("tonal-queue-ready") || line == QLatin1String("tonal-queue-ready-v2") ||
      line == QLatin1String("tonal-queue-ready-v3")) {
    m_queueControlReady = true;
    m_queueLoadReady = line.endsWith(QLatin1String("-v2")) || line.endsWith(QLatin1String("-v3"));
    m_queueResumeReady = line.endsWith(QLatin1String("-v3"));
    emit stateChanged();
    return;
  }
  if (line.startsWith(QLatin1String("tonal-queue-result|"))) {
    const auto fields = line.split(QLatin1Char('|'));
    bool valid = false;
    const auto serial = fields.value(1).toULongLong(&valid);
    if (valid && fields.size() == 3 && (fields[2] == "ok" || fields[2] == "rejected"))
      emit queueEditFinished(serial, fields[2] == "ok");
    return;
  }

  m_log << safeLog(line);
  if (m_log.size() > 300)
    m_log.removeFirst();

  const bool isError = line.contains(QLatin1String(" ERROR "));
  if (isError)
    qCWarning(lcLibrespot).noquote() << safeLog(line);
  else
    qCDebug(lcLibrespot).noquote() << safeLog(line);
  if (isError || line.contains("panicked at") ||
      (line.contains(" WARN ") &&
       (line.contains("librespot_playback") || line.contains("librespot_audio"))))
    logDiagnostic(line);
  if (m_stopping || m_restartRequested || m_autoRestartBlocked)
    return;

  // Login interativo do librespot: "Browse to:
  // https://accounts.spotify.com/authorize?..." O próprio librespot (0.8) já
  // abre essa URL no navegador antes de imprimir a linha; abrir de novo aqui
  // criaria uma segunda aba. Só atualizamos o estado.
  if (line.contains(QLatin1String("Browse to:"))) {
    setState(NeedsLogin,
             tr("Autorize o motor de áudio na aba que abriu no navegador."));
    return;
  }

  if (line.contains(QLatin1String("Authenticated as"))) {
    setState(Ready, tr("Pronto para tocar"));
    logDiagnostic("authenticated; engine ready");
    if (m_deferPcm && hasCachedCredentials()) {
      m_deferPcm = false;
      QTimer::singleShot(100, this, &LibrespotProcess::restart);
    }
    return;
  }

  // O librespot só se reconecta sozinho quando o Spirc cai. Se cair só a
  // conexão com o AP (rede, hibernação, servidor), ele fica "meio vivo":
  // continua listado como dispositivo, mas o próximo play falha sem a chave de
  // áudio. Reiniciamos na hora.
  if (line.contains(QLatin1String("Connection to server closed"))) {
    beginRestart(true, "Spotify server connection closed");
    return;
  }
  // Aqui o próprio librespot abre uma sessão nova; só avisamos que a reprodução
  // se perdeu. O "Authenticated as" seguinte volta o estado para Ready.
  // Sem chave de áudio (sessão com o canal de chaves travado), o librespot pula
  // para a próxima a cada ~4 s e varre a fila inteira. Três cargas perdidas
  // assim (o motor tenta cada faixa três vezes antes de trocar) encerram a
  // cascata: reinicia a sessão e retoma pela primeira.
  if (line.contains(QLatin1String("Audio key response timeout")))
    m_keyTimeoutClock.start();
  // Só a falta de chave (sessão meio quebrada) conta; faixa de fato
  // indisponível continua sendo pulada pelo librespot, sem reinício.
  if (line.contains(QLatin1String("Skipping to next track, unable to load track")) &&
      m_keyTimeoutClock.isValid() && m_keyTimeoutClock.elapsed() < 10000) {
    const int start = line.indexOf(QLatin1String("spotify:track:"));
    const QString uri = start < 0 ? QString() : line.mid(start, 36);
    if (!m_loadFailureClock.isValid() || m_loadFailureClock.elapsed() > 30000) {
      m_loadFailureClock.start();
      m_loadFailures = 0;
      m_firstFailedTrack = uri;
    }
    if (++m_loadFailures >= 3) {
      m_failedTrack = m_firstFailedTrack;
      m_loadFailures = 0;
      m_loadFailureClock.invalidate();
      beginRestart(true, "audio keys unavailable; tracks were being skipped");
    }
    return;
  }
  if (line.contains(QLatin1String(") loaded")))
    m_loadFailures = 0;
  if (line.contains(QLatin1String("Spirc shut down unexpectedly"))) {
    beginRestart(true, "Spotify Connect session stopped unexpectedly");
    return;
  }
  if (line.contains("panicked at") ||
      (isError && (line.contains("Sink error", Qt::CaseInsensitive) ||
                   line.contains("audio sink", Qt::CaseInsensitive)))) {
    beginRestart(true, "fatal audio sink/player error");
    return;
  }

  if (line.contains(QLatin1String("librespot_playback::player")) ||
      line.contains(QLatin1String("librespot_connect"))) {
    // NaturalStop (fim da fila): não se espera mais PCM, mas o fim já lido
    // continua tocando; por isso não pausa o motor de áudio abaixo.
    if (line.contains("command=Pause") || line.contains("command=Stop") ||
        line.contains("command=NaturalStop"))
      setPlaybackExpected(false);
    else if (line.contains("command=Play"))
      setPlaybackExpected(true);
    else if (line.contains("command=Load {")) {
      setPlaybackExpected(!line.contains("play: false"));
      m_pcmProgressClock.start();
      logDiagnostic("transport load");
    }
    if (m_audio) {
      // Exact player commands: "Preload" and connection metadata aren't
      // transport events.
      if (line.contains(QLatin1String("command=Pause")) ||
          line.contains(QLatin1String("command=Stop")))
        m_audio->setSpotifyPaused(true);
      else if (line.contains(QLatin1String("command=Play")))
        m_audio->setSpotifyPaused(false);
      else if (line.contains(QLatin1String("command=Load {")))
        m_audio->setSpotifyPaused(line.contains(QLatin1String("play: false")));
      // Flush/cancel vem dos eventos tipados no PCM (NativePcmPipe), aplicados
      // pelo player nesta geração. Logs continuam só como diagnóstico/estado;
      // uma linha Load natural ou atrasada nunca decide descartar áudio.
    }
    if (line.contains(QLatin1String("Loading <")) ||
        line.contains(QLatin1String(") loaded")) ||
        line.contains(QLatin1String("Pause")) ||
        line.contains(QLatin1String("Play"))) {
      emit playbackEvent();
    }
  }

  // Loading also describes background preloads. Record it for track/cache
  // diagnosis, but never reset the currently audible stream because of it.
  if (line.contains("librespot_playback::player") && line.contains("Loading <"))
    logDiagnostic(line);

  if (isError && m_state == Starting)
    setState(Starting, line.section(QLatin1Char(']'), 1).trimmed());
}

void LibrespotProcess::onFinished(int exitCode, QProcess::ExitStatus status) {
  onReadyRead();
  m_terminateTimer.stop();
  m_healthTimer.stop();
  logDiagnostic(QString("process exit=%1 crash=%2 requested=%3")
                    .arg(exitCode)
                    .arg(status == QProcess::CrashExit)
                    .arg(m_stopping || m_restartRequested));
#ifdef Q_OS_WIN
  SetConsoleCtrlHandler(nullptr, FALSE);
#endif
  if (m_stopping) {
    return;
  }
  if (m_restartRequested) {
    m_restartRequested = false;
    if (m_audio)
      m_audio->stopSpotify();
    m_pcmWriter = 0;
    m_restartTimer.start(m_restartDelay);
    return;
  }
  if (!m_autoRestartBlocked)
    beginRestart(true, "unexpected process exit");
  else {
    if (m_audio)
      m_audio->stopSpotify();
    m_pcmWriter = 0;
  }
}

void LibrespotProcess::setState(State s, const QString &text) {
  if (m_state == s && m_statusText == text)
    return;
  m_state = s;
  m_statusText = text;
  emit stateChanged();
}

void LibrespotProcess::attachToJob() {
#ifdef Q_OS_WIN
  // Job Object com KILL_ON_JOB_CLOSE: se o Tonal fechar ou travar,
  // o Windows encerra o librespot junto. Nada de processo órfão.
  static HANDLE job = [] {
    HANDLE j = CreateJobObjectW(nullptr, nullptr);
    if (j) {
      JOBOBJECT_EXTENDED_LIMIT_INFORMATION info{};
      info.BasicLimitInformation.LimitFlags =
          JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
      SetInformationJobObject(j, JobObjectExtendedLimitInformation, &info,
                              sizeof(info));
    }
    return j;
  }();
  if (!job)
    return;
  HANDLE proc = OpenProcess(PROCESS_SET_QUOTA | PROCESS_TERMINATE, FALSE,
                            static_cast<DWORD>(m_process.processId()));
  if (proc) {
    AssignProcessToJobObject(job, proc);
    CloseHandle(proc);
  }
#endif
}
