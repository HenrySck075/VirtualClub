#pragma once

#if defined(WIN32) || defined(_WIN32) || defined(_WIN64) || defined(WIN64) || defined(__NT__)
#include <windows.h>
#endif


#include <QObject>
#include <QString>
#include <qplatformdefs.h>
#include <nlohmann/json.hpp>

class QNetworkAccessManager;
class QNetworkReply;
class QTemporaryDir;

class AutoUpdater : public QObject {
  Q_OBJECT
public:
  explicit AutoUpdater(QObject* parent = nullptr);

  void checkForUpdate();
  void downloadUpdate(const nlohmann::json& manifest);

  static bool isNewerThanCurrent(const nlohmann::json& manifest);

signals:
  void updateAvailable(const nlohmann::json& manifest);
  void noUpdate();
  void checkFailed(const QString& error);

private:
  QNetworkAccessManager* m_manager = nullptr;
  void fetchManifest();
  bool startUpdate(const QString& installerPath, QTemporaryDir* tempDir);
};
