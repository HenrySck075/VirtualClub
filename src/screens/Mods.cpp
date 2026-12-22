#include "Mods.hpp"
#include <QLayout>
#include <QLabel>
#include "../ui/IconButton.hpp"
#include "../ui/MESWidgets.hpp"
#include "../utils/LucideIcons.hpp"
#include "../MainWindow.hpp"

#include "../utils/utils.hpp"
#include "../utils/macros.h"
#include "utils/EventFilters.hpp"
#include "utils/ModArchiveInstaller.hpp"
#include "utils/ModIndex.hpp"
#include "utils/ProfileSettings.hpp"
#include "../consts.hpp"

#include <QWidget>
#include <QApplication>
#include <QPixmap>
#include <QString>
#include <QMouseEvent>
#include <QDrag>
#include <QMimeData>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QPainter>
#include <QPainterPath>
#include <QFileDialog>
#include <QDir>
#include <QFileInfo>
#include <QSettings>
#include <QSharedPointer>
#include <QLineEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QVBoxLayout>
#include <stdexcept>
#include <qtextlayout.h>
#ifdef MVC_DEBUG
#include <cpptrace/from_current.hpp>
#include <cpptrace/from_current_macros.hpp>
#endif

class AddModSourceDialogContent : public DialogContent {
  Q_OBJECT
public:
  enum class Source {
    None,
    Folder,
    Archive
  };

  explicit AddModSourceDialogContent(QWidget* parent = nullptr)
      : DialogContent(parent) {
    setWindowTitle(tr("Add mod"));
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(25, 20, 25, 20);
    layout->setSpacing(10);

    auto* folderButton = new Button(tr("Install from an extracted folder"), this);
    auto* archiveButton = new Button(tr("Install from an archive file"), this);
    layout->addWidget(folderButton);
    layout->addWidget(archiveButton);

    connect(folderButton, &QPushButton::clicked, this,
            [this]() { emit sourceSelected(Source::Folder); });
    connect(archiveButton, &QPushButton::clicked, this,
            [this]() { emit sourceSelected(Source::Archive); });
  }

signals:
  void sourceSelected(Source source);
};

class DesktopIconWidget : public QWidget {
    Q_OBJECT

public:
  explicit DesktopIconWidget(const QPixmap &icon, const QString &label,
                             QWidget *parent = nullptr)
    : QWidget(parent), m_icon(icon), m_label(label) {
    // Enable mouse tracking so hover detection works properly
    setMouseTracking(true);

    // Windows icons are typically fixed in size inside a grid
    setFixedSize(80, 90);
    setAcceptDrops(true);

    setToolTip(label);
  }

  bool isSelected() const { return m_isSelected; }
  void setSelected(bool selected) {
    if (m_isSelected != selected) {
      m_isSelected = selected;
      update(); // Trigger repaint
      emit this->selected(m_isSelected);
    }
  }

  QString label() const { return m_label; }
  void updateModDisplay(const QPixmap& icon, const QString& label) {
    m_icon = icon;
    m_label = label;
    setToolTip(label);
    update();
  }
signals:
  void clicked();
  void doubleClicked();
  void deselectOtherIconsEvent(DesktopIconWidget* icon);
  void multiselectStart();
  void multiselectEnd();
  void selected(bool s);

protected:
  void paintEvent(QPaintEvent *event) override {
    Q_UNUSED(event);

    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::TextAntialiasing);

    // 1. Draw Hover / Selection Background Box (Windows 10/11 style)
    if (m_isSelected || m_isHovered) {
      QColor bgColor;
      QColor borderColor;

      if (m_isSelected) {
        // Semi-opaque blue selection background and border
        // bgColor = QColor(0, 120, 215, 60);
        // borderColor = QColor(0, 120, 215, 180);
        bgColor = QColor(255, 255, 255, 90);
        borderColor = QColor(255, 255, 255, 130);
      } else {
        // Lighter semi-opaque white/gray hover background
        bgColor = QColor(255, 255, 255, 40);
        borderColor = QColor(255, 255, 255, 80);
      }

      QPainterPath path;
      path.addRoundedRect(rect().adjusted(1, 1, -1, -1), 4, 4);

      painter.fillPath(path, bgColor);
      painter.setPen(QPen(borderColor, 1));
      painter.drawPath(path);
    }

    // 2. Draw Icon (Centered in top portion)
    const int iconSize = 48;
    int iconX = (width() - iconSize) / 2;
    int iconY = 6;

    QPixmap scaledIcon = m_icon.scaled(iconSize, iconSize, Qt::KeepAspectRatio,
                                       Qt::SmoothTransformation);
    painter.drawPixmap(iconX, iconY, scaledIcon);

    // 3. Draw Label (Centered below icon, multi-line wrapping)
    QRect labelRect(4, iconY + iconSize + 12, width() - 8,
                    height() - (iconY + iconSize + 6));
    QTextLayout textLayout(m_label, painter.font());
    QTextOption textOption;
    textOption.setAlignment(Qt::AlignHCenter | Qt::AlignTop);
    textOption.setWrapMode(QTextOption::WordWrap);
    textLayout.setTextOption(textOption);

    textLayout.beginLayout();
    qreal currentY = 0;

    struct LineData {
      QTextLine line;
      qreal yPos;
      qreal xPos;
    };
    QVector<LineData> visibleLines;

    while (true) {
      QTextLine line = textLayout.createLine();
      if (!line.isValid())
        break;

      line.setLineWidth(labelRect.width());

      // Check if this line fits within the allowed label height
      if (currentY + line.height() > labelRect.height() + 7) {
        break; 
      }

      qreal x = (labelRect.width() - line.naturalTextWidth()) / 2;

      visibleLines.append({line, currentY, x});
      currentY += line.height();
    }
    textLayout.endLayout();

    // Draw each visible line
    for (int i = 0; i < visibleLines.size(); ++i) {
      const auto &data = visibleLines[i];
      QTextLine line = data.line;
      QString lineText = m_label.mid(line.textStart(), line.textLength());
      qreal lineX = data.xPos;

      // If this is the last visible line and there is still text remaining, elide it
      if (i == visibleLines.size() - 1 && (line.textStart() + line.textLength() < m_label.length())) {
        QFontMetrics metrics(painter.font());
        lineText = metrics.elidedText(lineText, Qt::ElideRight, labelRect.width());
        if (!lineText.endsWith("...")) {
          lineText = lineText.trimmed() + "...";
        }
        lineX = (labelRect.width() - metrics.horizontalAdvance(lineText)) / 2.0; // Recalculate xPos for elided text
      }

      QPointF linePos(labelRect.left() + lineX, labelRect.top() + data.yPos);

      // Draw text shadow
      painter.setPen(QColor(0, 0, 0, 160));
      painter.drawText(linePos + QPointF(1, 1), lineText);

      // Draw main text
      painter.setPen(Qt::white);
      painter.drawText(linePos, lineText);
    }
  }
  void enterEvent(QEnterEvent *event) override {
    m_isHovered = true;
    update();
    QWidget::enterEvent(event);
  }
  void leaveEvent(QEvent *event) override {
    m_isHovered = false;
    update();
    QWidget::leaveEvent(event);
  }
  void mousePressEvent(QMouseEvent *event) override {
    if (event->button() == Qt::LeftButton) {
      m_dragStartPosition = event->position().toPoint();
      setSelected(true); // Toggle selection state for demonstration
      // TODO: by default, not using shift deselects other selected icons
      if (!event->modifiers().testFlag(Qt::ShiftModifier)) {
        emit multiselectEnd();
        emit deselectOtherIconsEvent(this);
      } else {
        emit multiselectStart();
      }
      emit clicked();

      event->accept();
      return;
    }
    QWidget::mousePressEvent(event);
  }
  void mouseMoveEvent(QMouseEvent *event) override {
    if (!(event->buttons() & Qt::LeftButton) ||
        (event->position().toPoint() - m_dragStartPosition).manhattanLength() <
            QApplication::startDragDistance()) {
      QWidget::mouseMoveEvent(event);
      return;
    }

    const QString modId = property("modId").toString();
    if (modId.isEmpty()) {
      QWidget::mouseMoveEvent(event);
      return;
    }

    auto *drag = new QDrag(this);
    auto *mimeData = new QMimeData();
    mimeData->setText(modId);
    drag->setMimeData(mimeData);
    drag->setPixmap(grab());
    drag->setHotSpot(event->position().toPoint());
    drag->exec(Qt::MoveAction);
    event->accept();
  }
  void dragEnterEvent(QDragEnterEvent *event) override {
    auto *sourceWidget = qobject_cast<QWidget *>(event->source());
    if (sourceWidget && sourceWidget != this &&
        sourceWidget->parentWidget() == parentWidget() &&
        event->mimeData()->hasText()) {
      event->acceptProposedAction();
      return;
    }
    event->ignore();
  }
  void dropEvent(QDropEvent *event) override {
    auto *flowLayout = parentWidget()
                           ? dynamic_cast<FlowLayout *>(parentWidget()->layout())
                           : nullptr;
    if (!flowLayout || !event->mimeData()->hasText()) {
      event->ignore();
      return;
    }

    int sourceIndex = -1;
    int targetIndex = -1;
    for (int i = 0; i < flowLayout->count(); ++i) {
      auto *item = flowLayout->itemAt(i);
      auto *widget = item ? item->widget() : nullptr;
      if (!widget)
        continue;
      const auto itemModId = widget->property("modId").toString();
      if (itemModId == event->mimeData()->text())
        sourceIndex = i;
      if (widget == this)
        targetIndex = i;
    }

    if (sourceIndex < 0 || targetIndex < 0 || sourceIndex == targetIndex) {
      event->ignore();
      return;
    }

    const bool insertAfter = event->position().x() >= width() / 2;
    int destinationIndex = targetIndex + (insertAfter ? 1 : 0);
    if (sourceIndex < destinationIndex)
      --destinationIndex;

    auto *sourceItem = flowLayout->takeAt(sourceIndex);
    auto *sourceWidget = sourceItem->widget();
    delete sourceItem;
    flowLayout->insertWidget(destinationIndex, sourceWidget);

    flowLayout->invalidate();
    parentWidget()->updateGeometry();
    event->setDropAction(Qt::MoveAction);
    event->accept();

    const auto modId = event->mimeData()->text().toStdString();
    if (!ModsIndex::get()->moveMod(
            modId, static_cast<std::size_t>(destinationIndex))) {
      Dialog::showActionDialog(
          getMainWindow(), tr("Could not save mod order"),
          tr("The mod order was changed for this session, but could not be "
             "saved."),
          "", Dialog::DialogType::Confirm);
    }
  }
  void mouseDoubleClickEvent(QMouseEvent *event) override {
    if (event->button() == Qt::LeftButton) {
      emit doubleClicked();
      return event->accept();
    }
    QWidget::mouseDoubleClickEvent(event);
  }
  QSize sizeHint() const override { return {80, 90}; }

private:
  QPixmap m_icon;
  QString m_label;
  bool m_isHovered = false;
  bool m_isSelected = false;
  QPoint m_dragStartPosition;

  // putting this here for now
  const bool m_doubleClickToOpen = true;
};


ModsScreen::ModsScreen(Router* router, QWidget *parent) 
  : QWidget(parent), m_router(router) {
  setWindowTitle("Mods");
  // Set up the layout for the Mods screen
  auto *layout = new QVBoxLayout(this);
  static const int margin = 24;

  layout->setContentsMargins(margin, margin, margin, margin);
  layout->setSpacing(4);
  layout->setAlignment(Qt::AlignTop);


  auto* hcs = new QStackedWidget(this);
  m_headerContentStack = hcs;
  m_headerContentStack->setObjectName("header");
  m_headerContentStack->setStyleSheet(
    "#header {background-color: white;}"
  );
  m_headerContentStack->setFixedHeight(40);
  m_headerContentStack->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
  layout->addWidget(m_headerContentStack);

  m_headerContent = new QWidget();
  m_headerContent->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
  hcs->addWidget(m_headerContent);

  auto* headerLayout = new QHBoxLayout(m_headerContent);
  headerLayout->setContentsMargins(8, 0, 8, 0);
  headerLayout->setAlignment(Qt::AlignLeft);

  auto* addModIcon = new IconButton(LucideIcons::plus);
  addModIcon->setToolTip(tr("Add a new mod"));
  connect(addModIcon, &IconButton::clicked, this, &ModsScreen::onAddModButtonClicked);
  headerLayout->addWidget(addModIcon);

  auto* browseIcon = new IconButton(LucideIcons::globe);
  browseIcon->setToolTip(tr("Browse mods"));
  connect(browseIcon, &IconButton::clicked, this, [this](){
    m_router->navigate("/mods/online");
  });
  headerLayout->addWidget(browseIcon);
  browseIcon->setVisible(
    ProfileSettings::get()->value(STK_BASEGAMEID).toString() == "DDLC"
  );

  // headerLayout->addStretch();
  auto* searchBar = new QLineEdit();
  addRetranslateCallback(this, [searchBar, this] {
    searchBar->setPlaceholderText(tr("Search mods"));
  });
  // on text edited (not submitted), filter mods grid by hidiing unmatched DesktopIconWidgets
  connect(searchBar, &QLineEdit::textEdited, this, [this](const QString& text){
    findChildWidgetBy(m_contentLayout, [this, text](QWidget* w){
      if (auto icon = qobject_cast<DesktopIconWidget*>(w)) {
        bool match = icon->label().contains(text, Qt::CaseInsensitive);
        icon->setVisible(match);
      }
      return false;
    });
  });
  headerLayout->addWidget(searchBar);

  m_modsCountLabel = new QLabel();
  m_modsCountLabel->setFont(QFont("Quicksand", 10));
  updateModsCountLabel();
  headerLayout->addWidget(m_modsCountLabel);

  m_headerContentMultiselect = new QWidget();
  m_headerContentMultiselect->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
  hcs->addWidget(m_headerContentMultiselect);

  auto* multiselectLayout = new QHBoxLayout(m_headerContentMultiselect);
  multiselectLayout->setContentsMargins(8, 0, 8, 0);
  multiselectLayout->setAlignment(Qt::AlignLeft);

  auto* deleteButton = new IconButton(LucideIcons::trash);
  connect(deleteButton, &IconButton::clicked, this, [this]() {
    Dialog::showActionDialog(getMainWindow(), tr("Delete selected mods?"),
                             tr("Are you sure you want to delete the selected "
                                "mods? This action cannot be undone."),
                             "", Dialog::YesNo, true)
        .then(this, [this](bool confirmed) {
          if (!confirmed)
            return;

          std::vector<std::string> selectedModIds;
          findChildWidgetBy(m_contentLayout, [&selectedModIds](QWidget *w) {
            if (auto icon = qobject_cast<DesktopIconWidget *>(w);
                icon && icon->isSelected()) {
              selectedModIds.push_back(
                  icon->property("modId").toString().toStdString());
            }
            return false;
          });

          for (const auto &modId : selectedModIds) {
            auto mod = ModsIndex::get()->getModByID(modId);
            ModsIndex::get()->removeMod(mod);
          }
          enableMultiselectToolbar(false);
        });
  });
  multiselectLayout->addWidget(deleteButton);


  m_listContentStack = new QStackedWidget();
  m_listContentStack->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
  layout->addWidget(m_listContentStack);


  QLabel* lcp = new QLabel(tr("Install new mods by pressing the + button"));
  lcp->setAlignment(Qt::AlignCenter);
  lcp->setStyleSheet("color: rgba(255,255,255,0.5); font-size: 14px; font-family: Quicksand; font-weight: bold;");
  lcp->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
  lcp->setWordWrap(true);
  m_listContentPlaceholder = lcp;
  m_listContentStack->addWidget(m_listContentPlaceholder);


  
  m_listContent = new QWidget();
  auto cef = new ClickEventFilter();
  connect(cef, &ClickEventFilter::clicked, this, [this](QWidget*){
    enableMultiselectToolbar(false);
    findChildWidgetBy(m_contentLayout, [this](QWidget* w){
      if (auto icon = qobject_cast<DesktopIconWidget*>(w)) {
        if (icon->isSelected()) {
          icon->setSelected(false);
        }
      }
      return false;
    });
  });
  m_listContent->installEventFilter(cef);
  m_listContentStack->addWidget(m_listContent);
  m_contentLayout = new FlowLayout(m_listContent);
  static const int contentMargin = 0;//8;
  m_contentLayout->setContentsMargins(contentMargin, contentMargin, contentMargin, contentMargin);
  m_contentLayout->setSpacing(4);
  m_contentLayout->setAlignment(Qt::AlignLeft);

  for (auto& mod : ModsIndex::get()->getMods()) {
    addModItem(mod);
  }

  connect(ModsIndex::get().get(), &ModsIndex::modInstalled,
          this, &ModsScreen::addModItem);
  connect(ModsIndex::get().get(), &ModsIndex::modRemoved,
          this, &ModsScreen::removeModItem);
  connect(ModsIndex::get().get(), &ModsIndex::modUpdated,
          this, [this](ModsIndex::Mod mod) {
    const auto modId = QString::fromStdString(mod.id);
    auto* widget = findChildWidgetBy(m_contentLayout, [&modId](QWidget* w) {
      return w->property("modId").toString() == modId;
    });
    if (auto* icon = qobject_cast<DesktopIconWidget*>(widget)) {
      icon->updateModDisplay(QPixmap(mod.getIconPath().c_str()),
                             QString::fromStdString(mod.name));
    } else {
      addModItem(mod);
    }
  });

  updateModsListDisplay();
}

void ModsScreen::enableMultiselectToolbar(bool enable) {
  if (enable) {
    m_headerContentStack->setCurrentWidget(m_headerContentMultiselect);
  } else {
    m_headerContentStack->setCurrentWidget(m_headerContent);
  }
}

void ModsScreen::onItemSelected(bool s) {
  if (!s) {
    // check if any other icons are still selected
    bool anySelected = false;
    findChildWidgetBy(m_contentLayout, [&anySelected](QWidget* w){
      if (auto icon = qobject_cast<DesktopIconWidget*>(w)) {
        if (icon->isSelected()) {
          anySelected = true;
          return true; // break the loop
        }
      }
      return false;
    });
    if (!anySelected) {
      enableMultiselectToolbar(false);
    }
  }

}

void ModsScreen::updateModsCountLabel() {
  m_modsCountLabel->setText(QString("Mods: %1").arg(ModsIndex::get()->getMods().size()));
};
void ModsScreen::updateModsListDisplay() {
  if (ModsIndex::get()->getMods().size() != 0) {
    m_listContentStack->setCurrentWidget(m_listContent);
  } else {
    m_listContentStack->setCurrentWidget(m_listContentPlaceholder);
  }
}

void ModsScreen::addModItem(ModsIndex::Mod mod) {
  auto iconPath = mod.getIconPath();
  QPixmap iconPixmap(iconPath.c_str());
  auto icon = new DesktopIconWidget(iconPixmap, QString::fromStdString(mod.name), m_listContent);
  icon->setProperty("modId", QString::fromStdString(mod.id));
  m_contentLayout->addWidget(icon);
  connect(icon, &DesktopIconWidget::deselectOtherIconsEvent, this, &ModsScreen::deselectOtherItems);
  connect(icon, &DesktopIconWidget::doubleClicked, this, [mod,this](){openModInfo(mod);});
  connect(icon, &DesktopIconWidget::multiselectStart, this, [this](){enableMultiselectToolbar(true);});
  connect(icon, &DesktopIconWidget::multiselectEnd, this, [this](){enableMultiselectToolbar(false);});
  connect(icon, &DesktopIconWidget::selected, this, &ModsScreen::onItemSelected);

  updateModsCountLabel();
  updateModsListDisplay();
}

void ModsScreen::removeModItem(QString modId) {
  auto icon = findChildWidgetBy(m_contentLayout, [&modId](QWidget* w){
    if (auto icon = qobject_cast<DesktopIconWidget*>(w)) {
      return icon->property("modId").toString() == modId;
    }
    return false;
  });

  if (!icon) return;
  icon->disconnect();
  m_contentLayout->removeWidget(icon);
  icon->deleteLater();

  updateModsCountLabel();
  updateModsListDisplay();
}

void ModsScreen::openModInfo(const ModsIndex::Mod& mod) {
  m_router->navigate(QString("/mods/%1").arg(QString::fromStdString(mod.id)));
}

void ModsScreen::deselectOtherItems(DesktopIconWidget* selectedItem) {
  // abusing the logic of this, sorry
  findChildWidgetBy(m_contentLayout, [selectedItem](QWidget* wid){
    auto icon = qobject_cast<DesktopIconWidget*>(wid);
    if (!icon) return false; // might be redundant
    if (icon != selectedItem && icon->isSelected()) {
      icon->setSelected(false);
    };
    return false;
  });
}

void ModsScreen::onAddModButtonClicked() {
  auto* content = new AddModSourceDialogContent();
  auto source = std::make_shared<AddModSourceDialogContent::Source>(
      AddModSourceDialogContent::Source::None);
  connect(content, &AddModSourceDialogContent::sourceSelected, this,
          [source, content](AddModSourceDialogContent::Source selected) {
            *source = selected;
            content->closeDialog();
          });
  Dialog::showContentDialog(getMainWindow(), content)
      .then(getMainWindow(), [source]() {
        if (*source == AddModSourceDialogContent::Source::None)
          return;

        QString modPath;
        if (*source == AddModSourceDialogContent::Source::Folder) {
          modPath = QFileDialog::getExistingDirectory(
              getMainWindow(), tr("Select a mod directory."));
        } else if (*source == AddModSourceDialogContent::Source::Archive) {
          modPath = QFileDialog::getOpenFileName(
              getMainWindow(), tr("Select a mod archive."), QString(),
              tr("Archive file")
              +
              // archive formats that LibArchive supports
              " (*.zip *.tar *.tar.gz *.tgz *.tar.bz2 *.tbz2 *.tar.xz *.txz *.7z *.rar)"
              );
        }
        if (modPath.isEmpty())
          return;

        CPPTRACE_TRY {
          if (*source == AddModSourceDialogContent::Source::Archive) {
            const QString storagePath =
                QSettings().value(GSTK_STORAGE_PATH).toString();
            QDir storageDir(storagePath);
            if (storagePath.isEmpty() || !storageDir.mkpath(".")) {
              throw std::runtime_error(
                  "Could not access the mod storage path.");
            }
            QString extractionName = QFileInfo(modPath).completeBaseName();
            extractionName.replace(QRegularExpression("[^A-Za-z0-9._-]+"), "_");
            if (extractionName.isEmpty()) {
              extractionName = "mod-archive";
            }
            const auto result = ModArchiveInstaller::installFromArchive(
                modPath, storageDir.filePath(extractionName));
            if (!result.installed) {
              Dialog::showActionDialog(
                  getMainWindow(), tr("Install Error"),
                  tr("The archive does not contain a recognizable Ren'Py game "
                     "structure."),
                  result.extractionDirectory, Dialog::DialogType::Confirm);
            }
          } else {
            ModsIndex::get()->installMod(modPath.toStdString());
          }
        }
        CPPTRACE_CATCH(std::exception & e) {
#ifdef MVC_DEBUG

          cpptrace::from_current_exception().print();
#endif
          Dialog::showActionDialog(
              getMainWindow(), tr("Install Error"),
              tr("An error was occured while installing the mod."), e.what(),
              Dialog::DialogType::Confirm);
        }
      });
}

#include "Mods.moc"
