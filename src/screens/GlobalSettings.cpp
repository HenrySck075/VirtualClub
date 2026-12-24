#include "GlobalSettings.hpp"

#include <QDir>
#include <QApplication>
#include <QEventLoop>
#include <QFileDialog>
#include <QFile>
#include <QFileInfo>
#include <QLabel>
#include <QLineEdit>
#include <QProgressDialog>
#include <QPushButton>
#include <QSettings>
#include <QStringList>
#include <QVBoxLayout>
#include <QComboBox>
#include <QDateTime>
#include <filesystem>
#include <functional>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

#include "../ui/GradientBackground.hpp"
#include "../ui/MESWidgets.hpp"
#include "MainWindow.hpp"
#include "consts.hpp"
#include "ui/IconButton.hpp"
#include "ui/Router.hpp"
#include "utils/LucideIcons.hpp"
#include "utils/AutoUpdater.hpp"
#include "utils/ModIndex.hpp"

namespace LauncherStorageUtils {
  Q_NAMESPACE;

// have you guys considere
inline QString tr(const char *s, const char *c = nullptr, int n = -1)
{
  return staticMetaObject.tr(s, c, n);
}

std::filesystem::path nativePath(const QString& path) {
#ifdef Q_OS_WIN
  return std::filesystem::path(path.toStdWString());
#else
  const QByteArray encodedPath = path.toUtf8();
  return std::filesystem::path(encodedPath.constData());
#endif
}

struct StorageWork {
  qint64 entries = 0;
  qint64 bytes = 0;
};

StorageWork measureStorageWork(const QString& path) {
  const QFileInfo info(path);
  StorageWork work{1, 0};
  if (info.isSymLink()) {
    return work;
  }
  if (info.isDir()) {
    const QDir directory(path);
    const auto entries = directory.entryInfoList(
        QDir::AllEntries | QDir::NoDotAndDotDot,
        QDir::DirsFirst | QDir::Name
    );
    for (const QFileInfo& entry : entries) {
      const StorageWork child = measureStorageWork(entry.filePath());
      work.entries += child.entries;
      work.bytes += child.bytes;
    }
  } else {
    work.bytes = info.size();
  }
  return work;
}

std::optional<QString> copyStorageEntry(
    const QString& sourcePath,
    const QString& destinationPath,
    const std::function<void(qint64)>& advance
) {
  const QFileInfo sourceInfo(sourcePath);
  if (sourceInfo.isSymLink()) {
    const QString targetPath = sourceInfo.symLinkTarget();
    if (targetPath.isEmpty()) {
      return tr("Could not resolve symbolic link target for \"%1\".").arg(sourcePath);
    }

    std::error_code error;
    if (sourceInfo.isDir()) {
      std::filesystem::create_directory_symlink(
          nativePath(targetPath), nativePath(destinationPath), error);
    } else {
      std::filesystem::create_symlink(
          nativePath(targetPath), nativePath(destinationPath), error);
    }
    if (error) {
      return tr("Could not recreate symbolic link \"%1\" at \"%2\": %3")
          .arg(sourcePath, destinationPath, QString::fromStdString(error.message()));
    }
    advance(1);
    return std::nullopt;
  }

  if (sourceInfo.isDir()) {
    // only create the destination directory if it doesn't exist (for some reason)
    if (!QDir(destinationPath).exists()) {
      if (!QDir().mkdir(destinationPath)) {
        return tr("Could not create destination directory \"%1\".")
            .arg(destinationPath);
      }
    }

    const QDir sourceDirectory(sourcePath);
    const auto entries = sourceDirectory.entryInfoList(
        QDir::AllEntries | QDir::NoDotAndDotDot,
        QDir::DirsFirst | QDir::Name
    );
    for (const QFileInfo& entry : entries) {
      if (const auto error = copyStorageEntry(
              entry.filePath(), QDir(destinationPath).filePath(entry.fileName()), advance)) {
        return error;
      }
    }
    advance(1);
    return std::nullopt;
  }

  QFile sourceFile(sourcePath);
  if (!sourceFile.open(QIODevice::ReadOnly)) {
    return tr("Could not open \"%1\" for reading: %2")
        .arg(sourcePath, sourceFile.errorString());
  }

  QFile destinationFile(destinationPath);
  if (!destinationFile.open(QIODevice::WriteOnly | QIODevice::NewOnly)) {
    return tr("Could not create \"%1\": %2")
        .arg(destinationPath, destinationFile.errorString());
  }

  QByteArray buffer(1024 * 1024, Qt::Uninitialized);
  while (true) {
    const qint64 bytesRead = sourceFile.read(buffer.data(), buffer.size());
    if (bytesRead < 0) {
      return tr("Could not read \"%1\": %2")
          .arg(sourcePath, sourceFile.errorString());
    }
    if (bytesRead == 0) {
      break;
    }

    qint64 bytesWritten = 0;
    while (bytesWritten < bytesRead) {
      const qint64 count = destinationFile.write(
          buffer.constData() + bytesWritten, bytesRead - bytesWritten);
      if (count < 0) {
        return tr("Could not write \"%1\": %2")
            .arg(destinationPath, destinationFile.errorString());
      }
      if (count == 0) {
        return tr("Could not finish writing \"%1\".")
            .arg(destinationPath);
      }
      bytesWritten += count;
    }
    advance(bytesRead);
  }

  if (!destinationFile.setPermissions(sourceInfo.permissions())) {
    return tr("Could not copy \"%1\" to \"%2\": %3")
        .arg(sourcePath, destinationPath, destinationFile.errorString());
  }
  advance(1);
  return std::nullopt;
}

std::optional<QString> removeStorageEntry(
    const QString& path, const std::function<void()>& advance = {}) {
  const QFileInfo info(path);
  if (info.isDir() && !info.isSymLink()) {
    const auto entries = QDir(path).entryInfoList(
        QDir::AllEntries | QDir::NoDotAndDotDot,
        QDir::DirsFirst | QDir::Name
    );
    for (const QFileInfo& entry : entries) {
      if (const auto error = removeStorageEntry(entry.filePath(), advance)) {
        return error;
      }
    }
    if (!QDir().rmdir(path)) {
      return tr("Could not remove source directory \"%1\".").arg(path);
    }
  } else {
    QFile file(path);
    if (!file.remove()) {
      return tr("Could not remove source file \"%1\": %2")
          .arg(path, file.errorString());
    }
  }
  if (advance) {
    advance();
  }
  return std::nullopt;
}

std::optional<QString> relativePathWithin(
    const QString& path, const QString& root) {
  const QString absoluteRoot =
      QDir::cleanPath(QFileInfo(root).absoluteFilePath());
  const QString absolutePath =
      QDir::cleanPath(QFileInfo(path).absoluteFilePath());
  const QString relativePath =
      QDir::fromNativeSeparators(QDir(absoluteRoot).relativeFilePath(absolutePath));
  if (relativePath == ".")
    return relativePath;
  if (relativePath == ".." || relativePath.startsWith("../") ||
      QFileInfo(relativePath).isAbsolute()) {
    return std::nullopt;
  }
  return relativePath;
}

std::optional<QString> moveStorageContents(
    const QString& sourcePath,
    const QString& destinationPath,
    QProgressDialog& progress
) {
  const QDir source(sourcePath);
  const QDir destination(destinationPath);
  if (!source.exists()) {
    return tr("The source directory does not exist: \"%1\".").arg(sourcePath);
  }
  if (!destination.exists()) {
    return tr("The destination directory does not exist: \"%1\".").arg(destinationPath);
  }

  const QString sourceCanonicalPath = QFileInfo(sourcePath).canonicalFilePath();
  const QString destinationCanonicalPath = QFileInfo(destinationPath).canonicalFilePath();
  if (sourceCanonicalPath.isEmpty()) {
    return tr("Could not resolve the source directory: \"%1\".").arg(sourcePath);
  }
  if (destinationCanonicalPath.isEmpty()) {
    return tr("Could not resolve the destination directory: \"%1\".").arg(destinationPath);
  }
  if (destinationCanonicalPath == sourceCanonicalPath) {
    return tr("The source and destination directories are the same.");
  }
  if (destinationCanonicalPath.startsWith(sourceCanonicalPath + QDir::separator())) {
    return tr("The destination directory is inside the source directory.");
  }
  if (sourceCanonicalPath.startsWith(destinationCanonicalPath + QDir::separator())) {
    return tr("The source directory is inside the destination directory.");
  }

  std::vector<std::pair<ModsIndex::Mod, QString>> modsToUpdate;
  for (const auto& mod : ModsIndex::get()->getMods()) {
    const QString modPath = QString::fromStdString(mod.modPath);
    auto relativePath = relativePathWithin(modPath, sourcePath);
    if (!relativePath) {
      const QString canonicalModPath = QFileInfo(modPath).canonicalFilePath();
      if (!canonicalModPath.isEmpty()) {
        relativePath = relativePathWithin(canonicalModPath, sourceCanonicalPath);
      }
    }
    if (relativePath) {
      modsToUpdate.emplace_back(mod, *relativePath);
    }
  }

  const auto entries = source.entryInfoList(
      QDir::AllEntries | QDir::NoDotAndDotDot,
      QDir::DirsFirst | QDir::Name
  );
  for (const QFileInfo& entry : entries) {
    const QString destinationEntry = destination.filePath(entry.fileName());
    if (QFileInfo::exists(destinationEntry)) {
      return tr("The destination already contains \"%1\".")
          .arg(destinationEntry);
    }
  }

  StorageWork work;
  for (const QFileInfo& entry : entries) {
    const StorageWork entryWork = measureStorageWork(entry.filePath());
    work.entries += entryWork.entries;
    work.bytes += entryWork.bytes;
  }
  const qint64 totalWork = work.bytes + work.entries * 2;
  progress.setRange(0, 1000);
  progress.setValue(0);
  qint64 completedWork = 0;
  const auto updateProgress = [&progress, totalWork, &completedWork](const QString& phase, qint64 amount) {
    completedWork += amount;
    const int value = totalWork > 0
        ? static_cast<int>(static_cast<long double>(completedWork) * 1000 / totalWork)
        : 1000;
    progress.setLabelText(phase);
    progress.setValue(qMin(value, 1000));
    QApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
  };

  QStringList copiedEntries;
  for (const QFileInfo& entry : entries) {
    const QString destinationEntry = destination.filePath(entry.fileName());
    copiedEntries.append(destinationEntry);
    if (const auto error = copyStorageEntry(
            entry.filePath(), destinationEntry,
            [&updateProgress](qint64 amount) {
              updateProgress(tr("Copying launcher data..."), amount);
            })) {
      QString cleanupError;
      for (auto it = copiedEntries.crbegin(); it != copiedEntries.crend(); ++it) {
        if (const auto cleanup = removeStorageEntry(*it)) {
          cleanupError = *cleanup;
          break;
        }
      }
      if (!cleanupError.isEmpty()) {
        return tr("%1 Also, %2").arg(*error, cleanupError);
      }
      return error;
    }
  }

  for (const QFileInfo& entry : entries) {
    if (const auto error = removeStorageEntry(
            entry.filePath(), [&updateProgress]() {
              updateProgress(tr("Removing old launcher data..."), 1);
            })) {
      return error;
    }
  }

  try {
    for (auto& [mod, relativePath] : modsToUpdate) {
      mod.modPath =
          QDir::cleanPath(QDir(destinationPath).filePath(relativePath))
              .toStdString();
      ModsIndex::get()->updateMod(mod);
    }
  } catch (const std::exception& error) {
    return tr("Launcher data was moved, but a registered mod path could not "
              "be updated: %1")
        .arg(QString::fromUtf8(error.what()));
  }

  progress.setValue(1000);
  return std::nullopt;
}
}

GlobalSettingsScreen::GlobalSettingsScreen(Router *router, QWidget *parent) : QWidget(parent) {
  setWindowTitle("Global settings");

  auto *layout = new QVBoxLayout(this);
  constexpr int margin = 24;
  layout->setContentsMargins(margin, margin, margin, margin);
  layout->setSpacing(0);

  auto *content = new QWidget(this);
  setupGradientWidget(content);
  layout->addWidget(content);

  auto *contentLayout = new QVBoxLayout(content);
  constexpr int contentMargin = 16;
  contentLayout->setContentsMargins(contentMargin, contentMargin, contentMargin, contentMargin);
  contentLayout->setSpacing(8);
  contentLayout->setAlignment(Qt::AlignTop);
  contentLayout->setHorizontalSizeConstraint(QLayout::SetMaximumSize);

  if (router) {
    auto *backButton = new IconButton(LucideIcons::arrow_left, content);
    contentLayout->addWidget(backButton, 0, Qt::AlignLeft);
    connect(backButton, &Button::clicked, this, [router]() {
      router->navigate("/settings");
    });
  }

  auto *notesLabel = new QLabel(tr("These settings apply to all profiles."), content);
  notesLabel->setStyleSheet("font-style: italic;");
  contentLayout->addWidget(notesLabel, 0, Qt::AlignLeft);

  auto* modIconPrompt = new Switch(content);
  modIconPrompt->setText(tr("Ask me to choose a mod icon during installation"));
  modIconPrompt->setChecked(
      !QSettings().value(GSTK_DISABLE_MOD_ICON_DIALOG, false).toBool());
  connect(modIconPrompt, &QCheckBox::toggled, this, [](bool enabled) {
    QSettings().setValue(GSTK_DISABLE_MOD_ICON_DIALOG, !enabled);
  });
  contentLayout->addWidget(modIconPrompt);

  auto *storageLabel = new QLabel(tr("Launcher storage path"), content);
  storageLabel->setFont(QFont("Quicksand", 12, QFont::Bold));
  contentLayout->addWidget(storageLabel);

  auto *storageDescription = new QLabel(
      tr("The directory used to store downloaded mods and launcher data."),
      content
  );
  storageDescription->setWordWrap(true);
  contentLayout->addWidget(storageDescription);

  auto *storageLayout = new QHBoxLayout();
  contentLayout->addLayout(storageLayout);

  auto *storagePath = new QLineEdit(content);
  storagePath->setText(QSettings().value(GSTK_STORAGE_PATH).toString());
  storagePath->setReadOnly(true);
  storageLayout->addWidget(storagePath);

  auto *browseButton = new Button(qApp->translate("Settings", "Change"), LucideIcons::folder_pen, content);
  storageLayout->addWidget(browseButton);

  connect(browseButton, &QPushButton::clicked, this, [this, storagePath]() {
    const QString currentPath = QSettings().value(GSTK_STORAGE_PATH).toString();
    const QString selectedPath = QFileDialog::getExistingDirectory(
        this,
        tr("Select launcher storage directory"),
        currentPath
    );

    if (selectedPath.isEmpty() || QDir::cleanPath(selectedPath) == QDir::cleanPath(currentPath)) {
      return;
    }

    const QString message = tr("Move all launcher data from \"%1\" to \"%2\"?")
                                .arg(currentPath, selectedPath);
    Dialog::showActionDialog(getMainWindow(), tr("Confirm storage path"),
                             message,
                             tr("The existing storage directory will be "
                                "emptied after its contents are moved."),
                             Dialog::DialogType::YesNo, true)
        .then(this, [this, currentPath, selectedPath,
                     storagePath](bool confirmed) {
          if (!confirmed)
            return;

          QProgressDialog progress(
              tr("Preparing to move launcher data..."), QString(), 0, 0, this);
          progress.setWindowTitle(tr("Moving launcher storage"));
          progress.setCancelButton(nullptr);
          progress.setWindowModality(Qt::ApplicationModal);
          progress.setMinimumDuration(0);
          progress.setAutoClose(false);
          progress.setAutoReset(false);
          progress.show();

          const auto error = LauncherStorageUtils::moveStorageContents(currentPath, selectedPath, progress);
          progress.close();
          if (error) {
            Dialog::showActionDialog(
                getMainWindow(), tr("Storage move incomplete"),
                tr("Could not complete the storage move and update every "
                   "registered mod path."),
                *error,
                Dialog::DialogType::Confirm, true);
            return;
          }

          QSettings settings;
          settings.setValue(GSTK_STORAGE_PATH, QDir::cleanPath(selectedPath));
          storagePath->setText(QDir::cleanPath(selectedPath));
        });
  });

  auto* updatesLabel = new QLabel(tr("Updates"), content);
  updatesLabel->setFont(QFont("Quicksand", 12, QFont::Bold));
  contentLayout->addWidget(updatesLabel);

  auto* updateLayout = new QHBoxLayout();
  contentLayout->addLayout(updateLayout);

  auto* channelLabel = new QLabel(tr("Channel"), content);
  updateLayout->addWidget(channelLabel);
  auto* channel = new QComboBox(content);
  channel->addItem("Stable", "stable");
  channel->addItem("Nightly", "nightly");
  channel->setPlaceholderText("Local");
  channel->setCurrentIndex(channel->findData(
      QSettings().value(GSTK_UPDATE_CHANNEL, QStringLiteral(MVC_CHANNEL)).toString()));
  updateLayout->addWidget(channel);

  auto* frequency = new QComboBox(content);
  frequency->addItem(tr("Every startup"), "startup");
  frequency->addItem(tr("Daily"), "daily");
  frequency->addItem(tr("Weekly"), "weekly");
  frequency->addItem(tr("Never"), "never");
  frequency->setCurrentIndex(frequency->findData(QSettings().value(GSTK_UPDATE_FREQUENCY, "daily").toString()));
  updateLayout->addWidget(frequency);


  auto* checkButton = new Button(tr("Check for updates"), LucideIcons::refresh_cw, content);
  contentLayout->addWidget(checkButton, 0, Qt::AlignLeft);

  
  if constexpr (std::string_view(MVC_CHANNEL) == "local") {
    channel->setEnabled(false);
    frequency->setEnabled(false);
    checkButton->setEnabled(false);
  } else {
    connect(channel, &QComboBox::currentIndexChanged, this, [channel](int index) {
      QSettings().setValue(GSTK_UPDATE_CHANNEL, channel->itemData(index).toString());
    });
    connect(frequency, &QComboBox::currentIndexChanged, this, [frequency](int index) {
      QSettings().setValue(GSTK_UPDATE_FREQUENCY, frequency->itemData(index).toString());
    });
    connect(checkButton, &QPushButton::clicked, this, [this]() {
      QSettings().setValue(GSTK_UPDATE_LAST_CHECK, QDateTime::currentDateTime());
      auto* updater = new AutoUpdater(this);
      connect(updater, &AutoUpdater::updateAvailable, this,
          [](const nlohmann::json& manifest) {
            if (auto* mainWindow = getMainWindow()) {
              mainWindow->showUpdateAvailable(manifest);
            }
          });
      connect(updater, &AutoUpdater::noUpdate, this, []() {
        Dialog::showActionDialog(getMainWindow(), tr("No updates"), tr("VirtualClub is up to date."), QString(), Dialog::Confirm, false);
      });
      connect(updater, &AutoUpdater::checkFailed, this, [](const QString& error) {
        Dialog::showActionDialog(getMainWindow(), tr("Update check failed"), error, QString(), Dialog::Confirm, false);
      });
      updater->checkForUpdate();
    });
  }
}

#include "GlobalSettings.moc"
