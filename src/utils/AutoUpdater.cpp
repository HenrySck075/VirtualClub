#include "AutoUpdater.hpp"

#include "consts.hpp"
#include "ui/MESWidgets.hpp"
#include "MainWindow.hpp"

#include <QCryptographicHash>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcess>
#include <QProgressDialog>
#include <QSaveFile>
#include <QSettings>
#include <QRegularExpression>
#include <QTemporaryDir>

#include <algorithm>
#include <optional>
#include <utility>

namespace {
struct StableVersion {
  QString major;
  QString minor;
  QString patch;
  QStringList prerelease;
};

bool isNumericIdentifier(const QString& identifier) {
  if (identifier.isEmpty()) return false;
  for (const QChar character : identifier) {
    if (character < u'0' || character > u'9') return false;
  }
  return true;
}

int compareNumericIdentifiers(const QString& left, const QString& right) {
  if (left.size() != right.size()) {
    return left.size() < right.size() ? -1 : 1;
  }
  const int comparison = QString::compare(left, right, Qt::CaseSensitive);
  return comparison < 0 ? -1 : comparison > 0 ? 1 : 0;
}

std::optional<StableVersion> parseStableVersion(const QString& version) {
  static const QRegularExpression versionPattern(
      QStringLiteral(
          "^v?(0|[1-9][0-9]*)\\.(0|[1-9][0-9]*)\\.(0|[1-9][0-9]*)"
          "(?:-([0-9A-Za-z-]+(?:\\.[0-9A-Za-z-]+)*))?"
          "(?:\\+[0-9A-Za-z-]+(?:\\.[0-9A-Za-z-]+)*)?$"));
  const auto match = versionPattern.match(version);
  if (!match.hasMatch()) return std::nullopt;

  StableVersion result{
      match.captured(1), match.captured(2), match.captured(3), {}};
  if (!match.captured(4).isEmpty()) {
    result.prerelease = match.captured(4).split('.');
    for (const QString& identifier : result.prerelease) {
      if (isNumericIdentifier(identifier) && identifier.size() > 1 &&
          identifier.startsWith('0')) {
        return std::nullopt;
      }
    }
  }
  return result;
}

int compareStableVersions(const StableVersion& left, const StableVersion& right) {
  for (const auto& [leftPart, rightPart] :
       {std::pair{&left.major, &right.major},
        std::pair{&left.minor, &right.minor},
        std::pair{&left.patch, &right.patch}}) {
    const int comparison = compareNumericIdentifiers(*leftPart, *rightPart);
    if (comparison != 0) return comparison;
  }

  if (left.prerelease.isEmpty() || right.prerelease.isEmpty()) {
    if (left.prerelease.isEmpty() == right.prerelease.isEmpty()) return 0;
    return left.prerelease.isEmpty() ? 1 : -1;
  }

  const qsizetype commonSize = std::min(left.prerelease.size(), right.prerelease.size());
  for (qsizetype i = 0; i < commonSize; ++i) {
    const QString& leftIdentifier = left.prerelease[i];
    const QString& rightIdentifier = right.prerelease[i];
    const bool leftNumeric = isNumericIdentifier(leftIdentifier);
    const bool rightNumeric = isNumericIdentifier(rightIdentifier);
    int comparison = 0;
    if (leftNumeric && rightNumeric) {
      comparison = compareNumericIdentifiers(leftIdentifier, rightIdentifier);
    } else if (leftNumeric != rightNumeric) {
      comparison = leftNumeric ? -1 : 1;
    } else {
      const int lexicalComparison =
          QString::compare(leftIdentifier, rightIdentifier, Qt::CaseSensitive);
      comparison = lexicalComparison < 0 ? -1 : lexicalComparison > 0 ? 1 : 0;
    }
    if (comparison != 0) return comparison;
  }
  if (left.prerelease.size() == right.prerelease.size()) return 0;
  return left.prerelease.size() < right.prerelease.size() ? -1 : 1;
}

QString platformName() {
#ifdef Q_OS_WIN
  return "windows";
#else
  return "linux";
#endif
}
}

AutoUpdater::AutoUpdater(QObject* parent)
  : QObject(parent), m_manager(new QNetworkAccessManager(this)) {}

bool AutoUpdater::isNewerThanCurrent(const nlohmann::json& manifest) {
  const QString channel = QString::fromStdString(manifest.value("channel", ""));
  const QString currentChannel = QStringLiteral(MVC_CHANNEL);
  if (channel == "local" || currentChannel == "local") {
    return false;
  }
  const QString version = QString::fromStdString(manifest.value("version", ""));

  if (channel == "stable" && currentChannel == "stable") {
    const auto current = parseStableVersion(QStringLiteral(MVC_LAUNCHER_VERSION));
    const auto available = parseStableVersion(version);
    return current && available && compareStableVersions(*available, *current) > 0;
  }

  if (channel == "nightly") {
    const QString buildId = QString::fromStdString(manifest.value("build_id", ""));
    return !buildId.isEmpty() && buildId != QStringLiteral(MVC_BUILD_ID);
  }

  return channel == "stable" && currentChannel == "nightly";
}

void AutoUpdater::checkForUpdate() {
  fetchManifest();
}

void AutoUpdater::fetchManifest() {
  QSettings settings;
  const QString channel =
      settings.value(GSTK_UPDATE_CHANNEL, QStringLiteral(MVC_CHANNEL)).toString();
  if (channel == "local") {
    emit noUpdate();
    return;
  }
  QUrl url;
  if (channel == "nightly") {
    url = QUrl("https://github.com/HenrySck075/VirtualClub/releases/download/nightly/update-manifest-" + platformName() + ".json");
  } else {
    url = QUrl("https://github.com/HenrySck075/VirtualClub/releases/latest/download/update-manifest-" + platformName() + ".json");
  }

  QNetworkRequest request(url);
  request.setHeader(QNetworkRequest::UserAgentHeader, "VirtualClub-Updater");
  auto* reply = m_manager->get(request);
  connect(reply, &QNetworkReply::finished, this, [this, reply]() {
    reply->deleteLater();
    if (reply->error() != QNetworkReply::NoError) {
      emit checkFailed(reply->errorString());
      return;
    }
    try {
      auto manifest = nlohmann::json::parse(reply->readAll().toStdString());
      const QString manifestPlatform =
          QString::fromStdString(manifest.value("platform", ""));
      if (manifestPlatform != platformName()) {
        emit checkFailed(tr("The update manifest does not match this platform."));
        return;
      }
      if (manifest.value("update_protocol", 0) != 2 ||
          manifest.value("installer_type", std::string()) != "qtifw-offline") {
        emit checkFailed(tr("This release uses an unsupported update format. Download and run its installer manually."));
        return;
      }
      if (!isNewerThanCurrent(manifest)) {
        emit noUpdate();
        return;
      }
      emit updateAvailable(manifest);
    } catch (const std::exception& error) {
      emit checkFailed(QString::fromLatin1(error.what()));
    }
  });
}

void AutoUpdater::downloadUpdate(const nlohmann::json& manifest) {
  if (manifest.value("update_protocol", 0) != 2 ||
      manifest.value("installer_type", std::string()) != "qtifw-offline") {
    emit checkFailed(tr("This release uses an unsupported update format. Download and run its installer manually."));
    return;
  }
  const QString url = QString::fromStdString(manifest.value("installer_url", ""));
  const QString expectedHash =
      QString::fromStdString(manifest.value("installer_sha256", "")).toLower();
  const QString installerName =
      QString::fromStdString(manifest.value("installer", ""));
  static const QRegularExpression sha256Pattern(QStringLiteral("^[0-9a-f]{64}$"));
  const bool isInstallerForPlatform =
#ifdef Q_OS_WIN
      installerName.endsWith(".exe", Qt::CaseInsensitive);
#else
      installerName.endsWith(".run", Qt::CaseInsensitive);
#endif
  if (url.isEmpty() || installerName.isEmpty() ||
      QFileInfo(installerName).fileName() != installerName ||
      !isInstallerForPlatform || !sha256Pattern.match(expectedHash).hasMatch()) {
    emit checkFailed(tr("The update manifest is incomplete."));
    return;
  }
  if (!manifest.contains("installer_size") ||
      !manifest["installer_size"].is_number_integer()) {
    emit checkFailed(tr("The update manifest contains an invalid installer size."));
    return;
  }
  const qint64 expectedSize = manifest["installer_size"].get<qint64>();
  if (expectedSize <= 0) {
    emit checkFailed(tr("The update manifest contains an invalid installer size."));
    return;
  }

  auto tempDir = std::make_shared<QTemporaryDir>();
  if (!tempDir->isValid()) {
    emit checkFailed(tr("Could not create an update staging directory."));
    return;
  }

  const QString installerPath = tempDir->filePath(installerName);
  QNetworkRequest request(url);
  request.setHeader(QNetworkRequest::UserAgentHeader, "VirtualClub-Updater");
  auto* reply = m_manager->get(request);

  auto* progress = new QProgressDialog(tr("Downloading update..."), tr("Cancel"), 0, 1);
  progress->setWindowModality(Qt::WindowModal);
  progress->setAutoClose(false);
  progress->setAutoReset(false);
  progress->show();

  connect(progress, &QProgressDialog::canceled, reply, &QNetworkReply::abort);
  connect(reply, &QNetworkReply::downloadProgress, progress,
          [progress](qint64 received, qint64 total) {
            progress->setMaximum(total > 0 ? static_cast<int>(total) : 0);
            progress->setValue(static_cast<int>(received));
          });

  connect(reply, &QNetworkReply::finished, this, [this, reply, progress, installerPath, expectedHash, expectedSize, tempDir]() mutable {
    progress->deleteLater();
    reply->deleteLater();
    if (reply->error() != QNetworkReply::NoError) {
      emit checkFailed(reply->errorString());
      return;
    }

    QSaveFile file(installerPath);
    if (!file.open(QIODevice::WriteOnly) || file.write(reply->readAll()) == -1 || !file.commit()) {
      emit checkFailed(tr("Could not save the downloaded update."));
      return;
    }

    QFile digestFile(installerPath);
    if (!digestFile.open(QIODevice::ReadOnly)) {
      emit checkFailed(tr("Could not verify the downloaded update."));
      return;
    }
    if (digestFile.size() != expectedSize) {
      emit checkFailed(tr("Update verification failed: installer size mismatch."));
      return;
    }
    QCryptographicHash digest(QCryptographicHash::Sha256);
    while (!digestFile.atEnd()) {
      digest.addData(digestFile.read(1024 * 1024));
    }
    const QString actualHash = digest.result().toHex();
    if (actualHash != expectedHash) {
      emit checkFailed(tr("Update verification failed: SHA-256 mismatch."));
      return;
    }
#ifndef Q_OS_WIN
    const QFile::Permissions executablePermissions =
        QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner |
        QFileDevice::ReadUser | QFileDevice::ExeUser;
    if (!QFile::setPermissions(installerPath, executablePermissions)) {
      emit checkFailed(tr("Could not make the downloaded installer executable."));
      return;
    }
#endif
    startUpdate(installerPath, tempDir.get());
  });
}

bool AutoUpdater::startUpdate(const QString& installerPath, QTemporaryDir* tempDir) {
  const QString pid = QString::number(QCoreApplication::applicationPid());

  QString helper = QCoreApplication::applicationDirPath() + "/VirtualClub-Updater";
#ifdef Q_OS_WIN
  helper += ".exe";
#endif
  if (!QFileInfo::exists(helper)) {
    emit checkFailed(tr("The update helper is missing."));
    return false;
  }

  QString launchHelper = helper;
#ifdef Q_OS_WIN
  const QString tempHelperDir = QDir::temp().filePath(
      "VirtualClub-Updater-" + QString::number(QCoreApplication::applicationPid()));
  if (!QDir().mkpath(tempHelperDir)) {
    emit checkFailed(tr("Could not prepare the update helper."));
    return false;
  }
  launchHelper = tempHelperDir + "/VirtualClub-Updater.exe";
  QFile::remove(launchHelper);
  if (!QFile::copy(helper, launchHelper)) {
    emit checkFailed(tr("Could not prepare the update helper."));
    return false;
  }
#endif

  QStringList args{
      "--installer", installerPath,
      "--wait-pid", pid
  };

  if (!QProcess::startDetached(launchHelper, args)) {
    emit checkFailed(tr("Could not launch the update helper."));
    return false;
  }
  tempDir->setAutoRemove(false);
  QCoreApplication::quit();
  return true;
}
