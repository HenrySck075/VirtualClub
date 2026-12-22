#include "ModInfo.hpp"
#include <QLayout>
#include <QLabel>
#include "../ui/GradientBackground.hpp"
#include "../ui/IconButton.hpp"
#include "../utils/macros.h"
#include "../utils/LucideIcons.hpp"
#include "MainWindow.hpp"
#include "ui/PixmapWidget.hpp"
#include "ui/MESWidgets.hpp"
#include "utils/FlowLayout.hpp"
#include "utils/ModIndex.hpp"
#include "utils/SessionManager.hpp"
#include "utils/utils.hpp"
#include "vfs/vfs_core.hpp"
#include "consts.hpp"
#include <QDesktopServices>
#include <QPointer>
#include <QFileInfo>
#include <QListWidget>
#include <QSettings>
#include <vector>
#include <archive.h>
#include <archive_entry.h>
#include <nlohmann/json.hpp>
#include <initializer_list>
#include <string_view>
#include <unordered_map>
#include <QVariantAnimation>
#include <QApplication>
#include <QClipboard>
#include <QFileDialog>
#include <QLineEdit>
#include <QKeyEvent>
#include "../utils/EventFilters.hpp"

namespace {
std::unordered_map<std::string, std::vector<unsigned char>> readArchiveEntry(
    const std::string& archiveName,
    std::initializer_list<std::string_view> entryNames) {
  std::unordered_map<std::string, std::vector<unsigned char>> entries;
  auto* archive = archive_read_new();
  archive_read_support_filter_all(archive);
  archive_read_support_format_all(archive);
  if (archive_read_open_filename(archive, archiveName.c_str(), 10240) !=
      ARCHIVE_OK) {
    archive_read_free(archive);
    return entries;
  }

  size_t entriesRead = 0;
  archive_entry* entry = nullptr;
  while (archive_read_next_header(archive, &entry) == ARCHIVE_OK) {
    const char* name = archive_entry_pathname(entry);
    const auto matchingEntry =
        name == nullptr
            ? entryNames.end()
            : std::find(entryNames.begin(), entryNames.end(), name);
    if (matchingEntry != entryNames.end()) {
      auto [it, inserted] = entries.try_emplace(std::string(*matchingEntry));
      if (!inserted) {
        archive_read_data_skip(archive);
        continue;
      }

      const void* block = nullptr;
      size_t blockSize = 0;
      la_int64_t offset = 0;
      while (archive_read_data_block(archive, &block, &blockSize, &offset) ==
             ARCHIVE_OK) {
        const auto* bytes = static_cast<const unsigned char*>(block);
        it->second.insert(it->second.end(), bytes, bytes + blockSize);
      }
      ++entriesRead;
      if (entriesRead == entryNames.size())
        break;
    } else {
      archive_read_data_skip(archive);
    }
  }
  archive_read_free(archive);
  return entries;
}
}

class SSDCItem : public QWidget {
  Q_OBJECT
signals:
  void clicked(Qt::KeyboardModifiers modifiers);
private:
  QPointer<PixmapWidget> m_thumbnail;
  QString m_name;
  QString m_dateTimeStr;

  float m_hoverAnimationTimer = 0.0;
  QVariantAnimation* m_hoverAnimation;
public:
  explicit SSDCItem(PixmapWidget *thumbnail, const QString &name,
                    const QString &dateTimeStr, QWidget *parent = nullptr)
    : QWidget(parent), m_thumbnail(thumbnail), m_name(name),
      m_dateTimeStr(dateTimeStr) {
    m_hoverAnimation = new QVariantAnimation(this);
    m_hoverAnimation->setStartValue(0.0);
    m_hoverAnimation->setEndValue(1.0);
    m_hoverAnimation->setDuration(100);

    connect(m_hoverAnimation, &QVariantAnimation::valueChanged, this,
            [this](const QVariant &value) {
              m_hoverAnimationTimer = value.toFloat();
              update();
            });

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(8, 8, 8, 8);
    layout->setSpacing(2);
    layout->setAlignment(Qt::AlignTop);
    m_thumbnail->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    layout->addWidget(m_thumbnail);
    auto *nameLabel = new QLabel(name);
    nameLabel->setFont(QFont("Quicksand", 10, QFont::DemiBold));
    nameLabel->setAlignment(Qt::AlignCenter);
    layout->addWidget(nameLabel);
    auto *dateTimeLabel = new QLabel(dateTimeStr);
    dateTimeLabel->setFont(QFont("Quicksand", 9));
    dateTimeLabel->setAlignment(Qt::AlignCenter);
    layout->addWidget(dateTimeLabel);

    // lazy bum
    for (QWidget *child : findChildren<QWidget *>()) {
      child->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    }
  }

protected:
  void mouseReleaseEvent(QMouseEvent *event) override {
    if (event->button() == Qt::LeftButton) {
      emit clicked(event->modifiers());
    }

    QWidget::mouseReleaseEvent(event);
  }
  void enterEvent(QEnterEvent *event) override {
    m_hoverAnimation->setDirection(QAbstractAnimation::Forward);
    m_hoverAnimation->start();
    QWidget::enterEvent(event);
  }
  void leaveEvent(QEvent *event) override {
    m_hoverAnimation->setDirection(QAbstractAnimation::Backward);
    m_hoverAnimation->start();
    QWidget::leaveEvent(event);
  }

  // only need to paint a pink background.
  // except this rectangle is 8px bigger than the widget
  void paintEvent(QPaintEvent *event) override {
    Q_UNUSED(event);
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);

    if (m_hoverAnimationTimer > 0.0) {
      QColor hoverColor =
          QColor(241, 126, 187, static_cast<int>(m_hoverAnimationTimer * 100));
      painter.fillRect(rect(), hoverColor);
    }
  }
};

class SaveSelectDialogContent : public DialogContent {
  Q_OBJECT
  ModsIndex::Mod m_mod;

  QPointer<::ModInfoScreen> m_modInfoScreen;
protected:
  bool eventFilter(QObject *watched, QEvent *event) override {
    if (event->type() == QEvent::KeyPress ||
        event->type() == QEvent::KeyRelease) {
      auto *keyEvent = static_cast<QKeyEvent *>(event);
      const bool shiftHeld =
          event->type() == QEvent::KeyPress
              ? keyEvent->key() == Qt::Key_Shift ||
                    keyEvent->modifiers().testFlag(Qt::ShiftModifier)
              : keyEvent->key() != Qt::Key_Shift &&
                    keyEvent->modifiers().testFlag(Qt::ShiftModifier);
      setWindowTitle(shiftHeld ? tr("Delete save") : tr("Select save"));
    }
    return DialogContent::eventFilter(watched, event);
  }

  void resizeEvent(QResizeEvent *event) override {
    emit resized();
  }
signals:
  void resized();
public:
  // Get the folder where Ren'Py store every game's save data.
  static std::filesystem::path getRenpySaveDirectory() {
#if 0
#ifdef Q_OS_WIN
      return std::filesystem::path(std::getenv("APPDATA")) / "RenPy";
#elif defined(Q_OS_MACOS)
      return std::filesystem::path(std::getenv("HOME")) / "Library" / "Application Support" / "RenPy";
#else
      return std::filesystem::path(std::getenv("HOME")) / ".renpy";
#endif
#endif
    return std::filesystem::path(
               QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)
                   .toStdString()) /
           "saves";
  }

  explicit SaveSelectDialogContent(const ModsIndex::Mod &mod,
                                   ModInfoScreen *mic)
    : m_mod(mod), m_modInfoScreen(mic) {
    setWindowTitle(qApp->translate("SaveSelectDialogContent", "Select save"));
    qApp->installEventFilter(this);
    auto saveDir = getRenpySaveDirectory() / mod.id;
    auto fallbackSaveDir = std::filesystem::path(mod.modPath) / "game" / "saves";

    // collect every "\d-\d-LT1.save" files in both folders (sorted)
    std::vector<std::filesystem::path> saveFiles;
    if (std::filesystem::exists(saveDir)) {
      for (const auto &entry : std::filesystem::directory_iterator(saveDir)) {
        if (entry.is_regular_file() && entry.path().extension() == ".save") {
          saveFiles.push_back(entry.path());
        }
      }
    }
    if (std::filesystem::exists(fallbackSaveDir)) {
      for (const auto &entry :
           std::filesystem::directory_iterator(fallbackSaveDir)) {
        // same check, plus if the exact same filename is already in saveFiles
        // (remember, entry.path() returns a whole path)
        if (entry.is_regular_file() && entry.path().extension() == ".save" &&
            std::find_if(saveFiles.begin(), saveFiles.end(),
                         [&](const std::filesystem::path &p) {
                           return p.filename() == entry.path().filename();
                         }) == saveFiles.end()) {
          saveFiles.push_back(entry.path());
        }
      }
    }

    std::sort(saveFiles.begin(), saveFiles.end(),
              [](const std::filesystem::path &a, const std::filesystem::path &b) {
                return a.filename() < b.filename();
              });

    if (saveFiles.empty()) {
      auto* label = new QLabel(tr("No saves found. Remember to create some on your playthroughs, it will be helpful :)"));
      label->setAlignment(Qt::AlignCenter);
      label->setWordWrap(true);
      auto* layout = new QVBoxLayout(this);
      layout->addWidget(label);
    } else {
      auto* scrollArea = new QScrollArea(this);
      scrollArea->setFrameShape(QFrame::NoFrame);
      scrollArea->setWidgetResizable(true);

      auto* savesList = new QWidget();
      scrollArea->setWidget(savesList);
      connect(this, &SaveSelectDialogContent::resized, this, [this, savesList, scrollArea]() {
        
        scrollArea->setFixedSize(size());
      });

      auto* layout = new FlowLayout(savesList, 4);

      for (const auto &savePath : saveFiles) {
        auto zip_filename = savePath.string();

        auto* thumbnailWidget = new PixmapWidget();
        thumbnailWidget->setFixedSize({256, 144});

        std::string saveName = savePath.filename().string();
        const auto entries =
            readArchiveEntry(zip_filename, {"screenshot.png", "json"});
        if (const auto screenshot = entries.find("screenshot.png");
            screenshot != entries.end()) {
          QPixmap pixmap;
          if (pixmap.loadFromData(screenshot->second.data(),
                                  static_cast<int>(screenshot->second.size()))) {
            thumbnailWidget->setPixmap(pixmap);
          }
        }

        if (const auto metadata = entries.find("json");
            metadata != entries.end() && !metadata->second.empty()) {
          try {
            auto jsonData = nlohmann::json::parse(metadata->second);
            if (jsonData.contains("_save_name") &&
                jsonData["_save_name"].is_string()) {
              auto maybeSaveName = jsonData["_save_name"].get<std::string>();
              if (!maybeSaveName.empty())
                saveName = maybeSaveName;
            }
          } catch (const std::exception &e) {
            qDebug() << "Failed to parse JSON metadata in save file"
                     << QString::fromStdString(zip_filename)
                     << "because:" << e.what();
          }
        }

        QFileInfo fileInfo(QString::fromStdString(savePath.string()));
        QString dateTimeStr =
            fileInfo.lastModified().toString("yyyy-MM-dd HH:mm:ss");

        // saveId is the (numerical) part around the first dash of the save
        // filename
        const std::string suffix = "-LT1.save"; // presumably unchanged
        auto saveFilename = savePath.filename().string();
        auto saveId =
            saveFilename.substr(0, saveFilename.size() - suffix.length());

        auto *item = new SSDCItem(thumbnailWidget,
                                  QString::fromStdString(saveName), dateTimeStr);
        connect(item, &SSDCItem::clicked, this,
                [this, saveId, savePath, item,
                 layout](Qt::KeyboardModifiers modifiers) {
                  if (modifiers.testFlag(Qt::ShiftModifier)) {
                    auto deleteSave = [this, savePath, item, layout]() {
                      std::error_code error;
                      if (!std::filesystem::remove(savePath, error)) {
                        const QString reason =
                            error ? QString::fromStdString(error.message())
                                  : tr("The save file no longer exists.");
                        Dialog::showActionDialog(
                            dialog(), tr("Error"),
                            tr("Failed to delete the save: %1").arg(reason),
                            QString(), Dialog::Confirm, true);
                        return;
                      }
                      layout->removeWidget(item);
                      item->deleteLater();
                    };
                    if (modifiers.testFlag(Qt::AltModifier)) {
                      deleteSave();
                    } else {
                      Dialog::showActionDialog(
                          dialog(), tr("Delete save?"),
                          tr("Are you sure you want to delete this save?"),
                          QString::fromStdString(savePath.filename().string()),
                          Dialog::YesNo, true)
                          .then(this, [deleteSave](bool confirmed) {
                            if (confirmed)
                              deleteSave();
                          });
                    }
                  } else if (m_modInfoScreen) {
                    m_modInfoScreen->play(QString::fromStdString(saveId));
                    closeDialog();
                  }
                });
        layout->addWidget(item);
      }
    }
  }
};

class EditModDialogContent : public DialogContent {
  Q_OBJECT
  ModsIndex::Mod m_mod;
  QPointer<ModInfoScreen> m_modInfoScreen;
  PixmapWidget* m_logoPreview = nullptr;
  QLineEdit* m_nameEdit = nullptr;
  QLineEdit* m_versionEdit = nullptr;
  QString m_selectedIconPath;

public:
  explicit EditModDialogContent(const ModsIndex::Mod& mod,
                                ModInfoScreen* modInfoScreen)
    : m_mod(mod), m_modInfoScreen(modInfoScreen) {
    setWindowTitle(tr("Edit mod metadata"));
    auto* layout = new QVBoxLayout(this);
    layout->setSpacing(8);
    layout->setAlignment(Qt::AlignTop);

    auto* logoRow = new QHBoxLayout();
    m_logoPreview = new PixmapWidget();
    m_logoPreview->setFixedSize(160, 160);
    m_logoPreview->setPixmap(QPixmap(QString::fromStdString(mod.getIconPath())));
    logoRow->addWidget(m_logoPreview);

    auto* logoSide = new QVBoxLayout();
    logoSide->setAlignment(Qt::AlignTop);
    auto* logoLabel = new QLabel(tr("Logo"));
    logoSide->addWidget(logoLabel);
    auto* chooseLogoButton =
        new Button(tr("Choose image"), LucideIcons::image_up, this);
    logoSide->addWidget(chooseLogoButton, 0, Qt::AlignLeft);
    auto* logoHint = new QLabel(
        tr("The image will be center-cropped to a square."));
    logoHint->setWordWrap(true);
    logoSide->addWidget(logoHint);
    logoRow->addLayout(logoSide);
    layout->addLayout(logoRow);

    connect(chooseLogoButton, &Button::clicked, this, [this]() {
      const QString path = QFileDialog::getOpenFileName(
          this, tr("Choose mod logo"), QString(),
          tr("Images") + " (*.png *.jpg *.jpeg *.webp *.bmp)");
      if (path.isEmpty()) return;
      QPixmap image(path);
      if (image.isNull()) {
        Dialog::showActionDialog(getMainWindow(), tr("Error"),
                                 tr("Could not load the selected image."),
                                 "", Dialog::Confirm);
        return;
      }
      m_selectedIconPath = path;
      m_logoPreview->setPixmap(image);
    });

    auto addField = [layout](const QString& labelText, QLineEdit* edit) {
      auto* fieldLayout = new QVBoxLayout();
      fieldLayout->setSpacing(2);
      fieldLayout->addWidget(new QLabel(labelText));
      fieldLayout->addWidget(edit);
      layout->addLayout(fieldLayout);
    };

    m_nameEdit = new QLineEdit(QString::fromStdString(mod.name), this);
    addField(tr("Name"), m_nameEdit);
    m_versionEdit = new QLineEdit(QString::fromStdString(mod.version), this);
    addField(tr("Version"), m_versionEdit);

    layout->addStretch(1);

    auto* buttons = new QHBoxLayout();
    buttons->addStretch();
    auto* cancelButton = new Button(tr("Cancel"), this);
    auto* saveButton = new Button(tr("Save"), this);
    buttons->addWidget(cancelButton);
    buttons->addWidget(saveButton);
    layout->addLayout(buttons);

    connect(cancelButton, &Button::clicked, this, &EditModDialogContent::closeDialog);
    connect(saveButton, &Button::clicked, this, [this]() {
      if (m_nameEdit->text().trimmed().isEmpty()) {
        m_nameEdit->setFocus();
        return;
      }

      ModsIndex::Mod updated = m_mod;
      updated.name = m_nameEdit->text().trimmed().toStdString();
      updated.version = m_versionEdit->text().trimmed().toStdString();
      try {
        ModsIndex::get()->updateMod(
            updated, m_selectedIconPath.isEmpty() ? QString() : m_selectedIconPath);
      } catch (const std::exception& error) {
        Dialog::showActionDialog(getMainWindow(), tr("Error"),
                                 tr("Failed to update the mod: %1")
                                     .arg(error.what()),
                                 "", Dialog::Confirm);
        return;
      }
      if (m_modInfoScreen) m_modInfoScreen->setDisplayingMod(updated);
      closeDialog();
    });
  }
};

class WhiteoutRestoreDialogContent : public DialogContent {
  Q_OBJECT
  std::shared_ptr<vfs::WhiteoutStore> m_whiteouts;
  QListWidget* m_entries = nullptr;
  QLabel* m_emptyLabel = nullptr;
  Button* m_restoreSelectedButton = nullptr;
  Button* m_restoreAllButton = nullptr;

  QString errorMessage(vfs::Status status) const {
    switch (status) {
    case vfs::Status::PermissionDenied:
      return tr("Permission was denied while saving the whiteouts file.");
    case vfs::Status::NoSpace:
      return tr("There is not enough storage space to save the whiteouts file.");
    case vfs::Status::ReadOnly:
      return tr("The storage location is read-only.");
    default:
      return tr("Could not save the whiteouts file (VFS status %1).")
          .arg(static_cast<int>(status));
    }
  }

  void refreshEntries() {
    m_entries->clear();
    for (const auto& path : m_whiteouts->entries()) {
      m_entries->addItem(QString::fromStdString(path));
    }
    const bool hasEntries = m_entries->count() > 0;
    m_emptyLabel->setVisible(!hasEntries);
    m_restoreAllButton->setEnabled(hasEntries);
    m_restoreSelectedButton->setEnabled(!m_entries->selectedItems().isEmpty());
  }

  void reportFailure(const QString& path, vfs::Status status) {
    Dialog::showActionDialog(
        dialog(), tr("Restore failed"),
        tr("Could not restore %1. %2").arg(path, errorMessage(status)),
        QString(), Dialog::Confirm, true);
  }

public:
  explicit WhiteoutRestoreDialogContent(const std::string& modId)
      : m_whiteouts(vfs::WhiteoutStore::sharedForPath(
            vfs::WhiteoutStore::filePathForStorage(
                QSettings().value(GSTK_STORAGE_PATH).toString().toStdString(),
                modId))) {
    setWindowTitle(tr("Restore hidden files"));
    m_whiteouts->load();

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(24, 20, 24, 20);
    layout->setSpacing(12);

    m_entries = new QListWidget(this);
    m_entries->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_entries->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_entries->setFrameShape(QFrame::NoFrame);
    m_entries->setSpacing(4);
    m_entries->setStyleSheet(
        QString(R"(
QListWidget {
  background-color: rgba(255, 255, 255, 180);
  border: 1px solid %1;
  border-radius: 8px;
  padding: 8px;
  outline: none;
}
QListWidget::item {
  color: %1;
  font-family: Quicksand, Segoe UI;
  padding: 8px 10px;
  border-radius: 4px;
}
QListWidget::item:hover:!selected {
  background: qlineargradient(x1: 0, y1: 0, x2: 1, y2: 0,
                              stop: 0 %3, stop: 1 %4);
}
QListWidget::item:selected {
  background: qlineargradient(x1: 0, y1: 0, x2: 1, y2: 0,
                              stop: 0 %1, stop: 1 %2);
  color: white;
}
QListWidget::item:selected:!active {
  background: qlineargradient(x1: 0, y1: 0, x2: 1, y2: 0,
                              stop: 0 %1, stop: 1 %2);
  color: white;
}
)").arg(c_primaryColor.name(), c_secondaryColor.name(),
        c_primaryLightColor.name(), c_secondaryLightColor.name()));
    layout->addWidget(m_entries, 1);
    connect(m_entries, &QListWidget::itemSelectionChanged, this, [this]() {
      m_restoreSelectedButton->setEnabled(!m_entries->selectedItems().isEmpty());
    });

    m_emptyLabel = new QLabel(tr("No hidden paths to restore."), this);
    m_emptyLabel->setAlignment(Qt::AlignCenter);
    m_emptyLabel->setContentsMargins(8, 8, 8, 8);
    layout->addWidget(m_emptyLabel);

    auto* buttons = new QHBoxLayout();
    buttons->setSpacing(8);
    buttons->addStretch();
    m_restoreSelectedButton =
        new Button(tr("Restore selected"), LucideIcons::reverse, this);
    m_restoreAllButton =
        new Button(tr("Restore all"), LucideIcons::reverse, this);
    auto* closeButton = new Button(tr("Close"), this);
    buttons->addWidget(m_restoreSelectedButton);
    buttons->addWidget(m_restoreAllButton);
    buttons->addWidget(closeButton);
    layout->addLayout(buttons);

    connect(m_restoreSelectedButton, &Button::clicked, this, [this]() {
      const auto selectedItems = m_entries->selectedItems();
      for (const auto* item : selectedItems) {
        const QString path = item->text();
        const vfs::Status status = m_whiteouts->remove(path.toStdString());
        if (status != vfs::Status::Ok) {
          refreshEntries();
          reportFailure(path, status);
          return;
        }
      }
      refreshEntries();
    });
    connect(m_restoreAllButton, &Button::clicked, this, [this]() {
      Dialog::showActionDialog(
          dialog(), tr("Restore all hidden paths?"),
          tr("Restore all hidden paths?"),
          QString(), Dialog::YesNo, true)
          .then(this, [this](bool confirmed) {
            if (!confirmed) return;
            for (const auto& path : m_whiteouts->entries()) {
              const vfs::Status status = m_whiteouts->remove(path);
              if (status != vfs::Status::Ok) {
                refreshEntries();
                reportFailure(QString::fromStdString(path), status);
                return;
              }
            }
            refreshEntries();
          });
    });
    connect(closeButton, &Button::clicked, this, &DialogContent::closeDialog);

    refreshEntries();
  }
};


ModInfoScreen::ModInfoScreen(Router* router, QWidget* parent) : QWidget(parent), m_router(router) {
  // Set up the layout for the ModInfo screen
  auto* layout = new QVBoxLayout(this);
  static const int margin = 24;
  layout->setContentsMargins(margin, margin, margin, margin);
  layout->setSpacing(4);
  layout->setAlignment(Qt::AlignTop);

  auto* navigation = new IconButton(LucideIcons::arrow_left);
  navigation->setToolTip("Back");
  connect(navigation, &IconButton::clicked, this, [this](){
    m_router->navigate("/mods");
  });
  layout->addWidget(navigation);
  auto* header = new QWidget(this);
  setupGradientWidget(header);
  layout->addWidget(header);
  static const int contentMargin = 16;

  auto* headerLayout = new QVBoxLayout(header);

  auto* headerLayout1 = new QHBoxLayout();
  headerLayout1->setSpacing(8);
  headerLayout->addLayout(headerLayout1);

  m_modIconLabel = new PixmapWidget();
  //m_modIconLabel->setPixmap(modIcon);
  headerLayout1->addWidget(m_modIconLabel);
  headerLayout1->setAlignment(Qt::AlignLeft);
  m_modIconLabel->setFixedSize({120,120});

  auto* headerLayout2 = new QVBoxLayout();
  headerLayout2->setSpacing(4);
  headerLayout2->setAlignment(Qt::AlignTop);
  headerLayout1->addLayout(headerLayout2);
  
  m_modNameLabel = new QLabel();
  m_modNameLabel->setFont(QFont("Quicksand", 20, QFont::Weight::Bold));
  headerLayout2->addWidget(m_modNameLabel);

  m_modVersionLabel = new QLabel();
  m_modVersionLabel->setFont(QFont("Quicksand", 16));
  headerLayout2->addWidget(m_modVersionLabel);

  m_modIdLabel = new QLabel();
  m_modIdLabel->setFont(QFont("Quicksand", 9));
  m_modIdLabel->setStyleSheet("color: #777777;");
  m_modIdLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
  m_modIdLabel->setCursor(Qt::PointingHandCursor);
  m_modIdLabel->setToolTip(tr("Click to copy mod ID"));
  auto* idClickFilter = new ClickEventFilter(m_modIdLabel);
  m_modIdLabel->installEventFilter(idClickFilter);
  connect(idClickFilter, &ClickEventFilter::clicked, this, [this]() {
    if (!m_mod) return;
    QApplication::clipboard()->setText(
        QString::fromStdString(m_mod->id));
  });
  headerLayout2->addWidget(m_modIdLabel);

  auto* openModDirButton = new Button(LucideIcons::folder);
  openModDirButton->setText(tr("Open mod folder"));
  connect(openModDirButton, &Button::clicked, this, &ModInfoScreen::onOpenModDirClicked);
  headerLayout2->addWidget(openModDirButton, 0, Qt::AlignLeft);

  // you cant play on such platforms anyway
#ifdef MVC_VFS_AVAILABLE
  m_playtimeLabel = new QLabel(); 
  m_playtimeLabel->setStyleSheet("color: #000000;");

  // TODO:
  headerLayout->addWidget(m_playtimeLabel);

  updatePlaytimeLabel();
#endif

  auto* content = new QWidget(this);
  content->setStyleSheet("background: white");
  content->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Preferred);
  layout->addWidget(content);
  auto* contentLayout = new FlowLayout(content);
  contentLayout->setSpacing(8);
  contentLayout->setAlignment(Qt::AlignLeft);

  m_playButton = new Button(LucideIcons::play); 
  m_playButton->setText(tr("Play"));
  connect(m_playButton, &Button::clicked, this, &ModInfoScreen::onPlayButtonClicked);
  contentLayout->addWidget(m_playButton); 

  m_playFromSaveButton = new Button(tr("...from save"), LucideIcons::backup);
  connect(m_playFromSaveButton, &Button::clicked, [this](){
    Dialog::showContentDialog(
        getMainWindow(), new SaveSelectDialogContent(m_mod.value(), this),
        Dialog::Options{.size = {860, 600}});
  });
  m_playFromSaveButton->setToolTip(tr("Start the mod from save file"));
  contentLayout->addWidget(m_playFromSaveButton);

  auto copyButton = new Button(tr("Create copy"), LucideIcons::copy);
  connect(copyButton, &Button::clicked, this, [this](){
    if (m_mod.has_value()) {
      auto mod = m_mod.value();
      auto newMod = ModsIndex::get()->installMod(mod);
      m_router->navigate(QString("/mods/%1").arg(QString::fromStdString(newMod.id)));
    }
  });
  contentLayout->addWidget(copyButton);

  m_deleteButton = new Button(tr("Uninstall"), LucideIcons::trash);
  connect(m_deleteButton, &Button::clicked, this, &ModInfoScreen::onDeleteButtonClicked);
  contentLayout->addWidget(m_deleteButton);

  m_editButton = new Button(tr("Edit metadata"), LucideIcons::pen);
  connect(m_editButton, &Button::clicked, this,
          &ModInfoScreen::onEditButtonClicked);
  contentLayout->addWidget(m_editButton);

  auto createShortcutButton = new Button(tr("Create shortcut"), LucideIcons::file_symlink);
  connect(createShortcutButton, &Button::clicked, this, [this](){
    if (m_mod.has_value()) {
      auto mod = m_mod.value();
      auto launchArgument = QString("--mod %1").arg(QString::fromStdString(mod.id));
      auto iconPath = QString::fromStdString(mod.getIconPath());
      if (createDesktopShortcut(QString::fromStdString(mod.name), launchArgument, iconPath)) {
        Dialog::showActionDialog(getMainWindow(), tr("Shortcut created"), tr("A desktop shortcut for this mod has been created."), "", Dialog::Confirm);
      } else {
        Dialog::showActionDialog(getMainWindow(), tr("Error"), tr("Failed to create a desktop shortcut for this mod. Please check your permissions and try again."), "", Dialog::Confirm);
      }
    }
  });
  contentLayout->addWidget(createShortcutButton);

#ifdef MVC_VFS_AVAILABLE
  auto* vfsActions = new QWidget(this);
  vfsActions->setStyleSheet("background: white");
  layout->addWidget(vfsActions);
  auto* vfsActionsLayout = new QHBoxLayout(vfsActions);
  vfsActionsLayout->setContentsMargins(4, 4, 4, 4);
  vfsActionsLayout->setAlignment(Qt::AlignLeft);

  auto openMountDirButton = new Button(tr("Open virtual folder"),LucideIcons::folder_open_dot);
  connect(openMountDirButton, &Button::clicked, this, [this](){
    if (m_mod.has_value()) {
      SessionManager::mount(m_mod.value());
      m_unmountButton->setEnabled(true);
      auto path = SessionManager::mountPathOf(m_mod->id);
      // open the directory
      QDesktopServices::openUrl(QUrl::fromLocalFile(path));
    }
  });
  openMountDirButton->setToolTip("Open the mod's mount directory (where the mod is mounted to be used by Ren'Py)");
  vfsActionsLayout->addWidget(openMountDirButton);

  m_restoreWhiteoutsButton =
      new Button(tr("Restore hidden files"), LucideIcons::restore, vfsActions);
  connect(m_restoreWhiteoutsButton, &Button::clicked, this,
          &ModInfoScreen::onRestoreWhiteoutsClicked);
  vfsActionsLayout->addWidget(m_restoreWhiteoutsButton);

  m_unmountButton = new Button(tr("Remove folder"), LucideIcons::eject, vfsActions);
  connect(m_unmountButton, &Button::clicked, this, [this]() {
    if (m_mod.has_value() && SessionManager::isMounted(m_mod->id)) {
      Dialog::showActionDialog(
          getMainWindow(), tr("Remove virtual folder?"),
          tr("Are you sure you want to remove the virtual folder for this mod?"),
          tr("Save all the changes in any programs accessing files in this folder before proceeding."),
          Dialog::YesNo, true)
          .then(this, [this](bool confirmed) {
            if (!confirmed)
              return;
            SessionManager::unmount(m_mod.value());
            m_unmountButton->setEnabled(false);
          });
    }
  });
#endif

#ifndef MVC_VFS_AVAILABLE
  {
    auto tooltipText = tr("Playing is currently unsupported on this platform.");
    m_playButton->setEnabled(false);
    m_playButton->setToolTip(tooltipText);
    m_playFromSaveButton->setEnabled(false);
    m_playFromSaveButton->setToolTip(tooltipText);
  }
#endif

  auto* content2 = new QWidget(this);
  content2->setStyleSheet("background: white");
  content2->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Preferred);
  layout->addWidget(content2);
  auto* contentLayout2 = new QVBoxLayout(content2);
  contentLayout2->setSpacing(8);
  contentLayout2->setAlignment(Qt::AlignTop);

  auto addThing = [this, contentLayout2](const QString& name, QWidget* actionWidget) {
    auto* tl = new QHBoxLayout();
    tl->setAlignment(Qt::AlignLeft);
    contentLayout2->addLayout(tl);

    tl->addWidget(actionWidget);

    auto* label = new QLabel(name.toStdString().c_str());
    tl->addWidget(label);
  };

  m_developerModeSwitch = new Switch();
  addThing(tr("Developer Mode"), m_developerModeSwitch);

  m_forceRecompileSwitch = new Switch();
  addThing(tr("Force Recompile .rpyc"), m_forceRecompileSwitch);
}

void ModInfoScreen::updatePlaytimeLabel() {
  if (m_mod.has_value() && m_playtimeLabel) {
    auto playtime = m_mod->getPlaytime();
    if (playtime.has_value()) {
      auto [playtimeRaw, playtimeActive] = playtime.value();
      // use the active time for display
      m_playtimeLabel->setText(
        tr("Playtime: %1 (Process runtime: %2)").arg(
          QString::fromStdString(format_duration(playtimeActive)),
          QString::fromStdString(format_duration(playtimeRaw))
        )
      );
    } else {
      m_playtimeLabel->setText(tr("Not played yet!"));
    }
  }
}

void ModInfoScreen::onOpenModDirClicked() {
  if (m_mod.has_value()) {
    QDesktopServices::openUrl(QUrl::fromLocalFile(QString::fromStdString(m_mod->modPath)));
  }
}

void ModInfoScreen::onPlayButtonClicked() {
  play();
}
void ModInfoScreen::play(const QString& saveId) {
#ifdef MVC_VFS_AVAILABLE
  if (m_mod.has_value()) {
    ModsIndex::Mod currentMod = m_mod.value();
    QPointer<ModInfoScreen> screen(this);
    try {
      SessionManager::launch(m_mod.value(), [screen, currentMod](){
      m_unmountButton->setEnabled(true);
      if (!screen || !screen->m_mod.has_value() ||
          currentMod != screen->m_mod.value()) return;
        screen->setMutationWidgetsEnabled(false);
        screen->setWindowTitle(QString::fromStdString(currentMod.name)+" "+tr("[Playing]"));
      }, [screen,currentMod](){
        if (!screen || !screen->m_mod.has_value() ||
            currentMod != screen->m_mod.value()) return;
        screen->setMutationWidgetsEnabled(true);
        screen->setWindowTitle(QString::fromStdString(currentMod.name));
        screen->updatePlaytimeLabel();
      }, saveId);
    } catch (std::exception& e) {
      Dialog::showActionDialog(getMainWindow(), tr("Error"), tr("Failed to launch the mod: %1").arg(e.what()), "", Dialog::Confirm);
    }
  }
#endif
}

void ModInfoScreen::onDeleteButtonClicked() {
  Dialog::showActionDialog(
      getMainWindow(), tr("Uninstall mod?"),
      tr("Are you sure want to uninstall the mod?"),
      tr("This won't delete the mod's files, however it's save states and "
         "launcher configs will be removed."),
      Dialog::YesNo, true)
      .then(this, [this](bool confirmed) {
        if (!confirmed)
          return;
        ModsIndex::get()->removeMod(m_mod.value());
        emit modUninstalled(m_mod->id);
        m_router->navigate("/mods");
      });
}

void ModInfoScreen::onEditButtonClicked() {
  if (!m_mod) return;
  Dialog::showContentDialog(
      getMainWindow(), new EditModDialogContent(m_mod.value(), this),
      Dialog::Options{.size = {520, 520}});
}

void ModInfoScreen::onRestoreWhiteoutsClicked() {
  if (!m_mod) return;
  try {
    Dialog::showContentDialog(
        getMainWindow(), new WhiteoutRestoreDialogContent(m_mod->id),
        Dialog::Options{.size = {720, 520}});
  } catch (const std::exception& error) {
    Dialog::showActionDialog(
        getMainWindow(), tr("Error"),
        tr("Failed to load hidden files: %1").arg(error.what()),
        QString(), Dialog::Confirm, true);
  }
}

void ModInfoScreen::setMutationWidgetsEnabled(bool enabled) {
  m_playButton->setEnabled(enabled);
  m_playFromSaveButton->setEnabled(enabled);
  m_developerModeSwitch->setEnabled(enabled);
  m_forceRecompileSwitch->setEnabled(enabled);
  m_deleteButton->setEnabled(enabled);
  m_editButton->setEnabled(enabled);
}

void ModInfoScreen::setDisplayingMod(const ModsIndex::Mod& mod) {
  // legacy feature recycled for the ui part of mod updating
  // so obviously we have to disallow setting it to a different mod
  if (m_mod.has_value() && mod.id != m_mod->id) return;

  bool isPlaying = SessionManager::isPlaying(mod.id);
  setWindowTitle(QString::fromStdString(mod.name) + (isPlaying ? " [Playing]" : ""));
  m_mod = mod;
  QPixmap pixmap(QString::fromStdString(mod.getIconPath()));
  m_modIconLabel->setPixmap(pixmap);

  m_modNameLabel->setText(mod.name.c_str());
  m_modVersionLabel->setText(tr("Version: %1").arg(QString::fromStdString(mod.version)));
  m_modIdLabel->setText(tr("ID: %1").arg(QString::fromStdString(mod.id)));

  m_developerModeSwitch->setChecked(m_mod->enableDeveloper);
  m_forceRecompileSwitch->setChecked(m_mod->forceRecompile);

#ifdef MVC_VFS_AVAILABLE 
  setMutationWidgetsEnabled(!isPlaying);

  updatePlaytimeLabel();
#endif
}

#include "ModInfo.moc"
