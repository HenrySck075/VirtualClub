#include <QApplication>
#include <QFontDatabase>
#include "MainWindow.hpp"
#include "consts.hpp"
#include "screens/UserSetupDialog.hpp"
#include "ui/MESWidgets.hpp"
#include "utils/BackgroundLoader.hpp"
#include "utils/RenpyArchive.hpp"
#include <QMediaDevices>
#include <QAudioDevice>
#include <QFileDialog>
#include <QCommandLineParser>
#include <QCommandLineOption>
#include <QImageReader>
#include <QSet>
#include <QScrollArea>
#include <QTimer>
#include <algorithm>
#include <filesystem>
#include <functional>
#include <iostream>
#include <map>
#include <memory>
#include <set>

#include "utils/ProfileSettings.hpp"
#include "utils/ProfileSingleApp.hpp"
#include "utils/ModIndex.hpp"
#include "utils/SessionManager.hpp"
#include "utils/i18n.hpp"
#include "utils/macros.h"
#include "utils/utils.hpp"
#include "utils/AutoUpdater.hpp"

#include <pybind11/embed.h>
#include <QTranslator>
#include <pylifecycle.h>
#include <qsettings.h>
#include <QDateTime>

#ifdef WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#ifdef MVC_DEBUG
#include <cpptrace/from_current_macros.hpp>
#include <cpptrace/from_current.hpp>
#endif

namespace py = pybind11;

namespace fs = std::filesystem;

namespace {

using MissingModGroups = std::map<QString, std::vector<ModsIndex::Mod>>;

MissingModGroups findMissingModDirectories() {
  MissingModGroups groups;
  for (const auto& mod : ModsIndex::get()->getMods()) {
    const fs::path path(mod.modPath);
    std::error_code error;
    const bool isDirectory =
        !mod.modPath.empty() && fs::is_directory(path, error);
    if (error.value() != ENOENT) {
      qWarning() << "Could not check mod directory for"
                 << QString::fromStdString(mod.name) << ":"
                 << QString::fromStdString(error.message());
      continue;
    }
    if (error.value() == ENOENT && !isDirectory) {
      const QString key =
          mod.modPath.empty()
              ? QString()
              : QString::fromStdString(path.lexically_normal().string());
      groups[key].push_back(mod);
    }
  }
  return groups;
}

class MissingModDirectoriesDialogContent : public DialogContent {
  Q_OBJECT

  QVBoxLayout* m_groupsLayout = nullptr;
  int m_pendingGroups = 0;

  void resolveGroup(QWidget* row) {
    m_groupsLayout->removeWidget(row);
    row->deleteLater();
    if (--m_pendingGroups == 0) {
      closeDialog();
    }
  }

public:
  explicit MissingModDirectoriesDialogContent(
      const MissingModGroups& groups, QWidget* parent = nullptr)
      : DialogContent(parent), m_pendingGroups(static_cast<int>(groups.size())) {
    setWindowTitle(tr("Missing mod folders"));

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(24, 18, 24, 18);
    layout->setSpacing(12);

    auto* description = new QLabel(
        tr("Some registered mods point to folders that could not be found. "
           "Choose the folder if you moved it, or remove the registration if "
           "you did not move the mod."), this);
    description->setWordWrap(true);
    layout->addWidget(description);

    auto* scrollArea = new QScrollArea(this);
    scrollArea->setWidgetResizable(true);
    scrollArea->setFrameShape(QFrame::NoFrame);
    auto* groupsWidget = new QWidget(scrollArea);
    m_groupsLayout = new QVBoxLayout(groupsWidget);
    m_groupsLayout->setContentsMargins(2, 2, 2, 2);
    m_groupsLayout->setSpacing(10);

    for (const auto& [missingPath, mods] : groups) {
      auto* row = new QWidget(groupsWidget);
      row->setObjectName("missingModGroup");
      auto* rowLayout = new QVBoxLayout(row);
      rowLayout->setContentsMargins(12, 10, 12, 10);
      rowLayout->setSpacing(8);

      auto* pathLabel = new QLabel(
          missingPath.isEmpty() ? tr("(no folder path)") : missingPath, row);
      pathLabel->setWordWrap(true);
      pathLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
      pathLabel->setStyleSheet("font-weight: bold;");
      rowLayout->addWidget(pathLabel);

      auto* modListLayout = new QVBoxLayout();
      modListLayout->setSpacing(4);
      for (const auto& mod : mods) {
        auto* modRow = new QWidget(row);
        auto* modRowLayout = new QHBoxLayout(modRow);
        modRowLayout->setContentsMargins(0, 0, 0, 0);
        auto* icon = new QLabel(modRow);
        icon->setFixedSize(36, 36);
        const QPixmap pixmap(QString::fromStdString(mod.getIconPath()));
        icon->setPixmap(pixmap.scaled(36, 36, Qt::KeepAspectRatio,
                                      Qt::SmoothTransformation));
        modRowLayout->addWidget(icon);
        auto* name = new QLabel(QString::fromStdString(mod.name), modRow);
        name->setToolTip(QString::fromStdString(mod.id));
        modRowLayout->addWidget(name, 1);
        modListLayout->addWidget(modRow);
      }
      rowLayout->addLayout(modListLayout);

      auto* actionsLayout = new QHBoxLayout();
      actionsLayout->addStretch();
      auto* chooseButton = new Button(tr("Choose new folder"), row);
      auto* removeButton = new Button(tr("Remove mod(s)"), row);
      actionsLayout->addWidget(chooseButton);
      actionsLayout->addWidget(removeButton);
      rowLayout->addLayout(actionsLayout);

      connect(chooseButton, &QPushButton::clicked, this,
              [this, missingPath, mods, row]() {
                const QString selectedPath = QFileDialog::getExistingDirectory(
                    dialog(), tr("Select the moved mod folder"), missingPath);
                if (selectedPath.isEmpty())
                  return;

                try {
                  for (auto mod : mods) {
                    mod.modPath = selectedPath.toStdString();
                    ModsIndex::get()->updateMod(mod);
                  }
                } catch (const std::exception& error) {
                  Dialog::showActionDialog(
                      dialog(), tr("Could not update mod folder"),
                      tr("Failed to update the registered mod folder: %1")
                          .arg(error.what()),
                      QString(), Dialog::Confirm);
                  return;
                }
                resolveGroup(row);
              });
      connect(removeButton, &QPushButton::clicked, this,
              [this, mods, row]() {
                Dialog::showActionDialog(
                    dialog(), tr("Remove registered mods?"),
                    tr("Remove these %1 mod(s) from this profile? Their "
                       "missing folder will not be restored.")
                        .arg(mods.size()),
                    QString(), Dialog::YesNo, true)
                    .then(dialog(), [this, mods, row](bool confirmed) {
                      if (!confirmed)
                        return;
                      try {
                        for (auto mod : mods)
                          ModsIndex::get()->removeMod(mod);
                      } catch (const std::exception& error) {
                        Dialog::showActionDialog(
                            dialog(), tr("Could not remove mods"),
                            tr("Failed to remove a registered mod: %1")
                                .arg(error.what()),
                            QString(), Dialog::Confirm);
                        return;
                      }
                      resolveGroup(row);
                    });
              });

      row->setStyleSheet(
          "QWidget#missingModGroup { border: 1px solid rgba(255, 255, 255, 70); "
          "border-radius: 6px; }");
      m_groupsLayout->addWidget(row);
    }
    m_groupsLayout->addStretch();
    scrollArea->setWidget(groupsWidget);
    layout->addWidget(scrollArea, 1);
  }
};

} // namespace

int main(int argc, char *argv[]) {

#ifdef WIN32
  // DLLs for optional/runtime-loaded components may be kept in a bin directory.
  // Add it to the process DLL search path before Pybind/Python and WinFsp are
  // initialized. Linked DLLs (Qt, Python, LibArchive) still need to be beside
  // the executable because the OS loader resolves import-table dependencies
  // before main().
  wchar_t executablePath[MAX_PATH];
  if (GetModuleFileNameW(nullptr, executablePath, MAX_PATH) != 0) {
    std::wstring executable(executablePath);
    const auto separator = executable.find_last_of(L"\\/");
    if (separator != std::wstring::npos) {
      const std::wstring binDir = executable.substr(0, separator) + L"\\bin";
      SetDllDirectoryW(binDir.c_str());
    }
  }
#endif

#ifdef WIN32
  // Enable long paths, because the launcher's delta path folder can possibly 
  // easily exceed that length 
  HKEY hKey = nullptr;
  LONG status = RegOpenKeyExW(
      HKEY_LOCAL_MACHINE,
      L"SYSTEM\\CurrentControlSet\\Control\\FileSystem",
      0,
      KEY_SET_VALUE | KEY_WOW64_64KEY,
      &hKey
  );
  if (status != ERROR_SUCCESS) {
    qWarning() << "Could not open registry key to enable long paths. The mods may not work correctly.";
  }

  DWORD value = 1;
  status = RegSetValueExW(
      hKey,
      L"LongPathsEnabled",
      0,
      REG_DWORD,
      reinterpret_cast<const BYTE*>(&value),
      sizeof(value)
  );
  RegCloseKey(hKey);

  if (status != ERROR_SUCCESS) {
    qWarning() << "Could not enable long paths in registry. The mods may not work correctly.";
  }
#endif

  ProfileSingleApp app(argc, argv);

  QCoreApplication::setApplicationName("VirtualClub");
  QCoreApplication::setOrganizationName("henrysck075");
  QCoreApplication::setOrganizationDomain("henrysck.sh");


  QCommandLineParser parser;
  QCommandLineOption profileOption(
      QStringList() << "p" << "profile", 
      "Specify profile name", 
      "profile", 
      "" // Default profile fallback
  );
  parser.addOption(profileOption);
  QCommandLineOption modOption(
      "mod",
      "Launch a mod in the background (modid is the launcher's internal ID assigned for the mod)",
      "modid"
  );
  parser.addOption(modOption);
  parser.addHelpOption();
  parser.process(app);

  QSettings qsettings;

  QString selectedProfile = parser.value(profileOption).trimmed();
  if (selectedProfile.isEmpty()) {
    selectedProfile = qsettings.value("lastUsedProfile","").toString();
    // this is to skip querying the profiles list if selectedProfile is already set
    if (selectedProfile.isEmpty()) {
      selectedProfile = ProfileSettings::list().value(0, "default"); 
    }
  }
  app.setProfileId(selectedProfile);

  // If this instance is secondary for this profile, pass args to primary and exit
  if (app.isSecondary()) {
      if (app.notifyPrimaryInstance(app.arguments())) {
        return 0; // Terminate secondary instance cleanly
      }
  }

  if (!qsettings.contains(GSTK_STORAGE_PATH)) {
    QString defaultPath = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/storage";
    qsettings.setValue(GSTK_STORAGE_PATH, defaultPath);
  }
  // create storage folder 
  if (!QDir(qsettings.value(GSTK_STORAGE_PATH).toString()).exists()) {
    QDir().mkpath(qsettings.value(GSTK_STORAGE_PATH).toString());
  }

  PyConfig config;
  PyConfig_InitPythonConfig(&config);

  auto appDir = QCoreApplication::applicationDirPath();
  if (QDir(appDir + "/lib").exists() || QDir(appDir + "/Lib").exists()) {
    if (PyStatus_Exception(PyConfig_SetString(&config, &config.home, appDir.toStdWString().c_str()))) {
      throw std::runtime_error("Failed to set Python home directory");
    };
  }

  py::initialize_interpreter(&config);

  QFontDatabase::addApplicationFont(":/Quicksand-Bold.ttf");
  QFontDatabase::addApplicationFont(":/Quicksand-Light.ttf");
  QFontDatabase::addApplicationFont(":/Quicksand-Medium.ttf");
  QFontDatabase::addApplicationFont(":/Quicksand-Regular.ttf");
  QFontDatabase::addApplicationFont(":/Quicksand-SemiBold.ttf");

  ArchiveReader::loadArchiveReaderModules();
  //LucideIcons::initializeIcons();
  //
  QAudioDevice defaultDevice = QMediaDevices::defaultAudioOutput();
  

  initGlobalSfx();

  setupDesignStylesheet();


  QSet<QString> launchedMods;
  std::unique_ptr<MainWindow> window;
  std::function<void(const QString&)> launchMod;
  const auto initialModId = parser.value(modOption);

  showUserSetupDialogIfNeeded().then(&app, [&]() {
    auto settings = ProfileSettings::get();

    if (!settings->contains(STK_BASEGAMEID) &&
        settings->contains(STK_BASEPATH)) {
      const auto baseGamePath =
          fs::path(settings->value(STK_BASEPATH).toString().toStdString()) /
          "game";
      try {
        settings->setValue(
            STK_BASEGAMEID,
            QString::fromStdString(ArchiveReader::readBuildId(baseGamePath)));
      } catch (const std::exception &error) {
        qWarning() << "Could not determine base game build ID:" << error.what();
      }
    }

    if (!settings->contains(STK_BGPACK)) {
      auto packs = BackgroundLoader::getPacks();
      if (!packs.isEmpty()) {
        settings->setValue(STK_BGPACK, packs.first());
      }
    }

    if (!settings->contains(STK_LANGUAGE)) {
      auto systemLocale = QLocale::system();
      QLocale targetLocale(QLocale::Language::English);
      if (getAvailableLocales().contains(systemLocale))
        targetLocale = systemLocale;

      settings->setValue(STK_LANGUAGE, targetLocale.name());
    }

    settings->save();

    setLanguage(QLocale(settings->value(STK_LANGUAGE).toString()));
    setupReTLHandler();

    launchMod = [&launchedMods](const QString &modId) {
      const auto normalizedModId = modId.trimmed();
      if (normalizedModId.isEmpty() || launchedMods.contains(normalizedModId)) {
        return;
      }

      const auto &mods = ModsIndex::get()->getMods();
      const auto mod = std::find_if(
          mods.begin(), mods.end(),
          [&normalizedModId](const ModsIndex::Mod &candidate) {
            return QString::fromStdString(candidate.id) == normalizedModId;
          });
      if (mod == mods.end()) {
        qWarning() << "Could not launch mod; no installed mod has ID:"
                   << normalizedModId;
        return;
      }

      launchedMods.insert(normalizedModId);
      try {
        auto modToLaunch = *mod;
        SessionManager::launch(
            modToLaunch, []() {},
            [normalizedModId, &launchedMods]() {
              launchedMods.remove(normalizedModId);
            });
      } catch (const std::exception &exception) {
        launchedMods.remove(normalizedModId);
        qWarning() << "Could not launch mod" << normalizedModId << ":"
                   << exception.what();
      }
    };

    window = std::make_unique<MainWindow>();
    window->setWindowIcon(QIcon(":/app-icon.png"));
    if (initialModId.isEmpty()) {
      window->show();

      const auto missingModGroups = findMissingModDirectories();
      if (!missingModGroups.empty()) {
        QTimer::singleShot(0, window.get(), [missingModGroups]() {
          if (auto* mainWindow = getMainWindow()) {
            Dialog::showContentDialog(
                mainWindow,
                new MissingModDirectoriesDialogContent(missingModGroups),
                Dialog::Options{.size = {640, 520}});
          }
        });
      }
    }

    if (!initialModId.isEmpty()) {
      launchMod(initialModId);
    }

    auto *autoUpdater = new AutoUpdater(window.get());
    QObject::connect(autoUpdater, &AutoUpdater::updateAvailable, window.get(),
                     [](const nlohmann::json &manifest) {
                       if (auto *mainWindow = getMainWindow()) {
                         mainWindow->showUpdateAvailable(manifest);
                       }
                     });
    QObject::connect(autoUpdater, &AutoUpdater::checkFailed, window.get(),
                     [](const QString &error) {
                       qWarning() << "Update check failed:" << error;
                     });

    const QString frequency =
        qsettings.value(GSTK_UPDATE_FREQUENCY, "daily").toString();
    const QString channel =
        qsettings.value(GSTK_UPDATE_CHANNEL, QStringLiteral(MVC_CHANNEL))
            .toString();
    const QDateTime lastCheck =
        qsettings.value(GSTK_UPDATE_LAST_CHECK).toDateTime();
    bool checkDue = frequency == "startup";
    if (frequency == "daily")
      checkDue = !lastCheck.isValid() ||
                 lastCheck.addDays(1) <= QDateTime::currentDateTime();
    if (frequency == "weekly")
      checkDue = !lastCheck.isValid() ||
                 lastCheck.addDays(7) <= QDateTime::currentDateTime();
    if (checkDue && initialModId.isEmpty() && channel != "local") {
      qsettings.setValue(GSTK_UPDATE_LAST_CHECK, QDateTime::currentDateTime());
      autoUpdater->checkForUpdate();
    }

    // Handle messages when a user attempts to re-open the app under this
    // profile
    QObject::connect(&app, &ProfileSingleApp::messageReceivedFromSecondary,
                     [&](const QStringList &args) {
                       QCommandLineParser secondaryParser;
                       secondaryParser.addOption(modOption);
                       secondaryParser.process(args);

                       const auto secondaryModId =
                           secondaryParser.value(modOption);
                       if (!secondaryModId.isEmpty()) {
                         launchMod(secondaryModId);
                       }

                       else if (window) {
                         if (window->isMinimized()) {
                           window->showNormal();
                         }
                         window->show();
                         window->raise();
                         window->activateWindow();
                       }
                     });

    QObject::connect(&app, &QCoreApplication::aboutToQuit, [selectedProfile]() {
      QSettings().setValue("lastUsedProfile", selectedProfile);
    });
  });

  int exitcodemethink = 0;
#ifdef MVC_DEBUG
  CPPTRACE_TRY 
#endif
  {
  // Keep the embedded interpreter available to worker threads while Qt owns
  // the event loop. Python work acquires/releases the GIL explicitly.
  py::gil_scoped_release gilRelease;
  std::cout << "==== Welcome to VirtualClub " MVC_VERSION " ====" << std::endl;
  exitcodemethink = app.exec();
  }
#ifdef MVC_DEBUG
  CPPTRACE_CATCH (std::exception& e) {  
    cpptrace::from_current_exception().print();
  }
#endif

  py::finalize_interpreter();

  return exitcodemethink;
}

#include "main.moc"
