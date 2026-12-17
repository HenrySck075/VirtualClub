#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QStringList>
#include <QThread>

static QString argumentValue(const QStringList& arguments, const QString& name) {
  const int index = arguments.indexOf(name);
  return index >= 0 && index + 1 < arguments.size() ? arguments.at(index + 1) : QString();
}

static bool processIsRunning(qint64 pid) {
#ifdef Q_OS_WIN
  QProcess process;
  process.start("tasklist", {"/FI", QString("PID eq %1").arg(pid), "/FO", "CSV", "/NH"});
  if (!process.waitForFinished(3000)) return true;
  return QString::fromLocal8Bit(process.readAllStandardOutput()).contains(QString::number(pid));
#else
  return QFileInfo::exists("/proc/" + QString::number(pid));
#endif
}

int main(int argc, char* argv[]) {
  QCoreApplication app(argc, argv);
  const QStringList arguments = app.arguments();
  const QString installerPath = argumentValue(arguments, "--installer");
  bool pidOk = false;
  const qint64 waitPid = argumentValue(arguments, "--wait-pid").toLongLong(&pidOk);
  if (installerPath.isEmpty() || !QFileInfo(installerPath).isFile() ||
      !pidOk || waitPid <= 0) {
    return 2;
  }

  for (int i = 0; i < 6000 && processIsRunning(waitPid); ++i) {
    QThread::msleep(100);
  }
  if (processIsRunning(waitPid)) return 3;

  QProcess installer;
  installer.start(installerPath);
  if (!installer.waitForStarted(30000)) return 4;
  if (!installer.waitForFinished(-1)) return 5;

  const QString tempDirectory = QFileInfo(installerPath).absolutePath();
  QFile::remove(installerPath);
  QDir().rmdir(tempDirectory);
  return installer.exitStatus() == QProcess::NormalExit ? installer.exitCode() : 6;
}
