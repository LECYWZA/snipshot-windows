#include "recorder.h"
#include "settings.h"

#include <QDir>
#include <QDateTime>
#include <QFileInfo>
#include <QDebug>
#include <QStandardPaths>
#include <QTimer>

#ifdef Q_OS_WIN
#  include <QCoreApplication>
#  include <QProcess>
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
#else
#  include <QDBusConnection>
#  include <QDBusMessage>
#  include <QDBusPendingCallWatcher>
#  include <QDBusPendingReply>
#  include <QDBusArgument>
#  include <QVariantMap>
#endif

ScreenRecorder::ScreenRecorder(QObject* parent) : QObject(parent) {}

#ifdef Q_OS_WIN

static QString findFfmpeg(const Settings& st) {
    QStringList candidates;
    if (!st.ffmpegPath.trimmed().isEmpty())
        candidates << st.ffmpegPath.trimmed();
    candidates << QCoreApplication::applicationDirPath() + "/ffmpeg.exe";
    const QString onPath = QStandardPaths::findExecutable("ffmpeg");
    if (!onPath.isEmpty())
        candidates << onPath;
    candidates << "E:/Tools/ffmpeg/ffmpeg.exe";
    for (const QString& c : candidates) {
        if (QFileInfo(c).isFile())
            return c;
    }
    return QString();
}

QString ScreenRecorder::newFilePath() {
    Settings st = Settings::load();
    QString dir = st.recordDir;
    if (dir.isEmpty())
        dir = Settings::defaultRecordDir();
    QDir().mkpath(dir);
    return dir + "/SnipShot_" +
           QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss_zzz") + ".mp4";
}

bool ScreenRecorder::start() {
    if (m_recording)
        return true;
    const Settings st = Settings::load();
    const QString ffmpeg = findFfmpeg(st);
    if (ffmpeg.isEmpty()) {
        emit error(QStringLiteral("找不到 ffmpeg.exe：请放到程序目录，或在设置里指定路径"));
        return false;
    }

    const QString file = newFilePath();
    const QString outDir = QFileInfo(file).absolutePath();
    if (!QDir().mkpath(outDir)) {
        emit error(QStringLiteral("无法创建录屏保存目录：") + outDir);
        return false;
    }
    QStringList args{
        "-hide_banner", "-loglevel", "warning", "-y",
        "-f", "gdigrab",
        "-framerate", QString::number(qBound(5, st.recordFps, 60)),
        "-draw_mouse", st.recordCursor ? "1" : "0",
        "-i", "desktop",
        "-c:v", "libx264",
        "-preset", "veryfast",
        "-crf", "20",
        "-pix_fmt", "yuv420p",
        // 多显示器虚拟桌面可能是奇数宽/高（本机 3840x1083），
        // yuv420p + libx264 要求宽高均为偶数，否则编码器直接失败产出 0 字节文件。
        "-vf", "pad=ceil(iw/2)*2:ceil(ih/2)*2",
        "-movflags", "+faststart",
        file
    };

    QProcess* proc = new QProcess(this);
    m_proc = proc;
    proc->setProcessChannelMode(QProcess::MergedChannels);
    connect(proc, &QProcess::readyReadStandardOutput, this, [this, proc]() {
        if (m_proc != proc)
            return;
        const QString out = QString::fromLocal8Bit(proc->readAll()).trimmed();
        if (!out.isEmpty())
            qInfo() << "[ffmpeg]" << out;
    });
    connect(proc, &QProcess::finished, this, [this, proc](int code, QProcess::ExitStatus status) {
        // 只处理当前这一次录制进程的信号，旧的/迟到的信号不能清掉新录制的状态。
        if (m_proc != proc)
            return;
        const bool wasStopping = m_stopping;
        const bool forced = m_forcedStop;
        const bool normalExit = status == QProcess::NormalExit && code == 0;
        m_recording = false;
        m_stopping = false;
        m_forcedStop = false;
        proc->deleteLater();
        m_proc = nullptr;
        // 无论正常结束、被强制结束还是异常崩溃，都要释放防息屏/防睡眠。
        SetThreadExecutionState(ES_CONTINUOUS);
        if (wasStopping) {
            if (forced || !normalExit) {
                qWarning() << "录屏未正常收尾:" << m_file << "code" << code << "forced" << forced;
                emit error(QStringLiteral("录屏已停止，但 ffmpeg 未正常收尾，文件可能不完整：") + m_file);
            } else {
                m_lastFile = m_file;
                qInfo() << "录屏结束:" << m_lastFile;
                emit finished(m_lastFile);
            }
        } else if (status == QProcess::CrashExit || code != 0) {
            emit error(QStringLiteral("录屏进程意外退出（代码 %1），文件可能不完整：%2").arg(code).arg(m_file));
        } else {
            m_lastFile = m_file;
            emit finished(m_lastFile);
        }
    });

    m_stopping = false;
    m_forcedStop = false;
    proc->start(ffmpeg, args);
    if (!proc->waitForStarted(4000)) {
        const QString why = proc->errorString();
        proc->disconnect(this);
        proc->deleteLater();
        m_proc = nullptr;
        m_recording = false;
        SetThreadExecutionState(ES_CONTINUOUS);
        emit error(QStringLiteral("ffmpeg 启动失败：") + why);
        return false;
    }

    // 录屏时不让系统息屏/睡眠
    SetThreadExecutionState(ES_CONTINUOUS | ES_DISPLAY_REQUIRED | ES_SYSTEM_REQUIRED);

    m_recording = true;
    m_file = file;
    qInfo() << "录屏开始:" << file << "ffmpeg:" << ffmpeg;
    emit started(file);
    return true;
}

bool ScreenRecorder::stop() {
    if (!m_recording || !m_proc || m_stopping)
        return false;
    m_stopping = true;
    QProcess* proc = m_proc;
    // ffmpeg 交互命令：q 正常收尾并写 moov，避免 mp4 损坏
    proc->write("q\n");
    proc->closeWriteChannel();
    // 不给 UI 线程死等：正常情况由 finished 信号收尾；8 秒仍未退出再强制结束。
    QTimer::singleShot(8000, this, [this, proc]() {
        if (m_proc == proc && proc->state() != QProcess::NotRunning) {
            qWarning() << "ffmpeg 未在 8 秒内退出，强制结束";
            m_forcedStop = true;
            proc->kill();
        }
    });
    return true;
}

void ScreenRecorder::stopAndWait(int timeoutMs) {
    if (!m_proc)
        return;
    QProcess* proc = m_proc;
    if (!m_stopping)
        stop();
    if (proc->state() != QProcess::NotRunning) {
        if (!proc->waitForFinished(timeoutMs)) {
            m_forcedStop = true;
            proc->kill();
            proc->waitForFinished(2000);
        }
    }
}

#else  // ---------------- Linux (GNOME Shell) ----------------

QString ScreenRecorder::newFilePath() {
    Settings st = Settings::load();
    QString dir = st.recordDir;
    if (dir.isEmpty())
        dir = Settings::defaultRecordDir();
    QDir().mkpath(dir);
    return dir + "/SnipShot_" +
           QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss") + ".webm";
}

bool ScreenRecorder::start() {
    if (m_recording)
        return true;
    const Settings st = Settings::load();
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        emit error(QStringLiteral("D-Bus 会话不可用，无法录屏"));
        return false;
    }
    const QString file = newFilePath();
    QVariantMap opts;
    opts.insert("framerate", qBound(5, st.recordFps, 60));
    opts.insert("draw-cursor", st.recordCursor);

    QDBusMessage msg = QDBusMessage::createMethodCall(
        "org.gnome.Shell.Screencast",
        "/org/gnome/Shell/Screencast",
        "org.gnome.Shell.Screencast",
        "Screencast");
    msg << file << opts;
    auto* watcher = new QDBusPendingCallWatcher(bus.asyncCall(msg), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this,
            [this, watcher, file]() {
        QDBusPendingReply<bool, QString> reply = *watcher;
        watcher->deleteLater();
        if (reply.isError()) {
            emit error(QStringLiteral("录屏启动失败: ") + reply.error().message());
            return;
        }
        const bool ok = reply.argumentAt<0>();
        const QString used = reply.argumentAt<1>();
        if (!ok) {
            emit error(QStringLiteral("GNOME Shell 拒绝了录屏请求"));
            return;
        }
        m_recording = true;
        m_file = used.isEmpty() ? file : used;
        qInfo() << "录屏开始:" << m_file;
        emit started(m_file);
    });
    return true;
}

bool ScreenRecorder::stop() {
    if (!m_recording)
        return false;
    QDBusConnection bus = QDBusConnection::sessionBus();
    QDBusMessage msg = QDBusMessage::createMethodCall(
        "org.gnome.Shell.Screencast",
        "/org/gnome/Shell/Screencast",
        "org.gnome.Shell.Screencast",
        "StopScreencast");
    m_recording = false;
    const QString file = m_file;
    auto* watcher = new QDBusPendingCallWatcher(bus.asyncCall(msg), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this,
            [this, watcher, file]() {
        QDBusPendingReply<bool> reply = *watcher;
        watcher->deleteLater();
        if (reply.isError())
            qWarning() << "StopScreencast:" << reply.error().message();
        m_lastFile = file;
        qInfo() << "录屏结束:" << m_lastFile;
        emit finished(m_lastFile);
    });
    return true;
}

void ScreenRecorder::stopAndWait(int timeoutMs) {
    Q_UNUSED(timeoutMs);
    stop();
}

#endif
