#include "Mods.hpp"
#include <QLayout>
#include <QLabel>
#include "../ui/IconButton.hpp"
#include "../ui/MESWidgets.hpp"
#include "../utils/LucideIcons.hpp"
#include "../MainWindow.hpp"

#include "../utils/utils.hpp"
#include "../utils/macros.h"
#include "ui/GradientBackground.hpp"
#include "ui/ModIconPicker.hpp"
#include "utils/EventFilters.hpp"
#include "../utils/FlowLayout.hpp"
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
#include <QDragLeaveEvent>
#include <QDragMoveEvent>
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
#include <QInputDialog>
#include <QMenu>
#include <QWidgetAction>
#include <QRegularExpression>
#include <QVBoxLayout>
#include <QScrollArea>
#include <QTimer>
#include <QCoreApplication>
#include <QMetaObject>
#include <QThreadPool>
#include <algorithm>
#include <qstyleoption.h>
#include <stdexcept>
#include <qtextlayout.h>
#ifdef MVC_DEBUG
#include <cpptrace/from_current.hpp>
#include <cpptrace/from_current_macros.hpp>
#endif

class AddModSourceMenuContent : public QWidget {
  Q_OBJECT
public:
  enum class Source {
    None,
    Folder,
    Archive
  };

  explicit AddModSourceMenuContent(QWidget* parent = nullptr)
      : QWidget(parent) {
    setObjectName("popupContainer");
    setupGradientWidget(this); 
    setFixedWidth(280);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(8, 8, 8, 8);
    layout->setSpacing(8);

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

class ClickableLabel : public QLabel {
  Q_OBJECT

public:
  using QLabel::QLabel;

signals:
  void clicked();

protected:
  void mousePressEvent(QMouseEvent* event) override {
    if (event->button() == Qt::LeftButton) {
      emit clicked();
      event->accept();
      return;
    }
    QLabel::mousePressEvent(event);
  }
};

static QString folderModIdFromDrag(QObject* source, const QMimeData* mimeData) {
  auto* sourceWidget = qobject_cast<QWidget*>(source);
  if (!sourceWidget || sourceWidget->property("folderId").toString().isEmpty() ||
      !mimeData->hasFormat("application/x-virtualclub-layout-item")) {
    return {};
  }

  const auto item = ModsIndex::LayoutItem::fromStorageString(
      QString::fromUtf8(
          mimeData->data("application/x-virtualclub-layout-item"))
          .toStdString());
  if (!item || item->type != ModsIndex::LayoutItem::Type::Mod)
    return {};
  return QString::fromStdString(item->id);
}

// The compact icon and label intentionally retain the desktop-icon appearance.
class ModIconWidget : public QWidget {
    Q_OBJECT

public:
  explicit ModIconWidget(const QPixmap &icon, const QString &label,
                         QWidget *parent = nullptr, bool folder = false,
                         bool singleSelect = false)
    : QWidget(parent),
      m_icon(icon),
      m_label(label),
      m_isFolder(folder),
      m_singleSelect(singleSelect) {
    // Enable mouse tracking so hover detection works properly
    setMouseTracking(true);

    // Windows icons are typically fixed in size inside a grid
    setFixedSize(80, 90);
    setAcceptDrops(!singleSelect);

    setToolTip(label);
  }

  void setFolderIcons(const QVector<QPixmap>& icons) {
    m_folderIcons = icons;
    update();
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
  void folderClicked();
  void moveRequested(QString modId, QString targetModId, bool insertAfter);
  void modDroppedOutOfFolder(QString modId, QWidget* sourceWidget);
  void deselectOtherIconsEvent(ModIconWidget* icon);
  void multiselectStart();
  void multiselectEnd();
  void selected(bool s);

protected:
  void paintEvent(QPaintEvent *event) override {
    Q_UNUSED(event);

    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::TextAntialiasing);

    QStyleOptionButton btnop;
    btnop.initFrom(this);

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

    if (m_isFolder) {
      constexpr int tileSize = 21;
      constexpr int tileGap = 3;
      const int gridWidth = tileSize * 2 + tileGap;
      const int gridX = (width() - gridWidth) / 2;
      const int gridY = iconY + 1;
      const QPoint positions[] = {
          {gridX, gridY},
          {gridX + tileSize + tileGap, gridY},
          {gridX, gridY + tileSize + tileGap}};
      for (qsizetype i = 0; i < qMin(qsizetype(3), m_folderIcons.size()); ++i) {
        QPainterPath tilePath;
        tilePath.addRoundedRect(QRect(positions[i], QSize(tileSize, tileSize)),
                                4, 4);
        painter.fillPath(tilePath, QColor(255, 255, 255, 210));
        painter.save();
        painter.setClipPath(tilePath);
        const auto scaledIcon =
            m_folderIcons[i].scaled(tileSize - 2, tileSize - 2,
                                    Qt::KeepAspectRatio, Qt::SmoothTransformation);
        painter.drawPixmap(positions[i] + QPoint(1, 1), scaledIcon);
        painter.restore();
      }
    } else {
      QPixmap scaledIcon = m_icon.scaled(iconSize, iconSize, Qt::KeepAspectRatio,
                                         Qt::SmoothTransformation);
      painter.drawPixmap(iconX, iconY, scaledIcon);
    }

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

    if (m_dropIndicator == DropIndicator::Into) {
      painter.setBrush(Qt::NoBrush);
      painter.setPen(QPen(QColor(235, 45, 55), 3));
      painter.drawRoundedRect(rect().adjusted(2, 2, -2, -2), 5, 5);
    } else if (m_dropIndicator != DropIndicator::None) {
      const int x = m_dropIndicator == DropIndicator::Before ? 1 : width() - 4;
      painter.fillRect(QRect(x, 2, 3, height() - 4), QColor(235, 45, 55));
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
      m_dragStarted = false;
      if (m_isFolder) {
        event->accept();
        return;
      }
      const bool shiftSelect =
          !m_singleSelect && event->modifiers().testFlag(Qt::ShiftModifier);
      if (shiftSelect) {
        setSelected(!m_isSelected);
        emit multiselectStart();
      } else {
        emit deselectOtherIconsEvent(this);
        setSelected(m_singleSelect ? !m_isSelected : true);
        if (!m_singleSelect)
          emit multiselectEnd();
      }
      emit clicked();

      event->accept();
      return;
    }
    QWidget::mousePressEvent(event);
  }
  void mouseReleaseEvent(QMouseEvent *event) override {
    if (m_isFolder && event->button() == Qt::LeftButton &&
        !m_dragStarted && rect().contains(event->position().toPoint())) {
      emit folderClicked();
      event->accept();
      return;
    }
    m_dragStarted = false;
    QWidget::mouseReleaseEvent(event);
  }
  void mouseMoveEvent(QMouseEvent *event) override {
    if (!(event->buttons() & Qt::LeftButton) ||
        (event->position().toPoint() - m_dragStartPosition).manhattanLength() <
            QApplication::startDragDistance()) {
      QWidget::mouseMoveEvent(event);
      return;
    }

    const QString layoutRef = property("layoutRef").toString();
    if (layoutRef.isEmpty()) {
      QWidget::mouseMoveEvent(event);
      return;
    }

    m_dragStarted = true;
    auto *drag = new QDrag(this);
    auto *mimeData = new QMimeData();
    mimeData->setData("application/x-virtualclub-layout-item",
                      layoutRef.toUtf8());
    drag->setMimeData(mimeData);
    drag->setPixmap(grab());
    drag->setHotSpot(event->position().toPoint());
    drag->exec(Qt::MoveAction);
    event->accept();
  }
  void dragEnterEvent(QDragEnterEvent *event) override {
    if (acceptsDrag(event->source(), event->mimeData())) {
      event->acceptProposedAction();
      updateDropIndicator(event->position().toPoint(),
                          !folderModIdFromDrag(event->source(),
                                               event->mimeData())
                               .isEmpty());
      return;
    }
    event->ignore();
  }
  void dragMoveEvent(QDragMoveEvent *event) override {
    if (acceptsDrag(event->source(), event->mimeData())) {
      updateDropIndicator(event->position().toPoint(),
                          !folderModIdFromDrag(event->source(),
                                               event->mimeData())
                               .isEmpty());
      event->acceptProposedAction();
      return;
    }
    clearDropIndicator();
    event->ignore();
  }
  void dragLeaveEvent(QDragLeaveEvent *event) override {
    clearDropIndicator();
    QWidget::dragLeaveEvent(event);
  }
  void dropEvent(QDropEvent *event) override {
    const auto targetRef = property("layoutRef").toString();
    const auto sourceRef = QString::fromUtf8(
        event->mimeData()->data("application/x-virtualclub-layout-item"));
    auto* sourceWidget = qobject_cast<QWidget*>(event->source());
    const bool insertAfter = event->position().x() >= width() / 2;
    clearDropIndicator();
    if (targetRef.isEmpty() || sourceRef.isEmpty() ||
        sourceRef == targetRef) {
      event->ignore();
      return;
    }

    if (!m_isFolder && sourceWidget &&
        !sourceWidget->property("folderId").toString().isEmpty()) {
      const auto sourceItem =
          ModsIndex::LayoutItem::fromStorageString(sourceRef.toStdString());
      const auto targetItem =
          ModsIndex::LayoutItem::fromStorageString(targetRef.toStdString());
      if (sourceItem && targetItem &&
          sourceItem->type == ModsIndex::LayoutItem::Type::Mod &&
          targetItem->type == ModsIndex::LayoutItem::Type::Mod) {
        event->setDropAction(Qt::MoveAction);
        event->accept();
        emit modDroppedOutOfFolder(QString::fromStdString(sourceItem->id),
                                   sourceWidget);
        return;
      }
    }

    event->setDropAction(Qt::MoveAction);
    event->accept();
    emit moveRequested(sourceRef, targetRef, insertAfter);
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
  enum class DropIndicator { None, Before, After, Into };

  bool acceptsDrag(QObject* source, const QMimeData* mimeData) const {
    auto* sourceWidget = qobject_cast<QWidget*>(source);
    if (!sourceWidget || sourceWidget == this ||
        !mimeData->hasFormat("application/x-virtualclub-layout-item")) {
      return false;
    }
    return sourceWidget->parentWidget() == parentWidget() ||
           (!m_isFolder &&
            !sourceWidget->property("folderId").toString().isEmpty());
  }

  void updateDropIndicator(const QPoint& position, bool fromFolder) {
    const auto indicator =
        m_isFolder || fromFolder
            ? DropIndicator::Into
            : (position.x() >= width() / 2 ? DropIndicator::After
                                           : DropIndicator::Before);
    if (m_dropIndicator != indicator) {
      m_dropIndicator = indicator;
      update();
    }
  }
  void clearDropIndicator() {
    if (m_dropIndicator != DropIndicator::None) {
      m_dropIndicator = DropIndicator::None;
      update();
    }
  }

  QPixmap m_icon;
  QVector<QPixmap> m_folderIcons;
  QString m_label;
  bool m_isHovered = false;
  bool m_isSelected = false;
  bool m_isFolder = false;
  bool m_singleSelect = false;
  bool m_dragStarted = false;
  DropIndicator m_dropIndicator = DropIndicator::None;
  QPoint m_dragStartPosition;

  // putting this here for now
  const bool m_doubleClickToOpen = true;
};

class ModIconGridContentWidget : public QWidget {
  Q_OBJECT

public:
  explicit ModIconGridContentWidget(QWidget* parent = nullptr)
      : QWidget(parent) {
    setAcceptDrops(true);
  }

signals:
  void modDroppedOutOfFolder(QString modId, QWidget* sourceWidget);

protected:
  void dragEnterEvent(QDragEnterEvent* event) override {
    if (folderModIdFromDrag(event->source(), event->mimeData()).isEmpty()) {
      event->ignore();
      return;
    }
    event->acceptProposedAction();
  }
  void dragMoveEvent(QDragMoveEvent* event) override {
    if (folderModIdFromDrag(event->source(), event->mimeData()).isEmpty()) {
      event->ignore();
      return;
    }
    event->acceptProposedAction();
  }
  void dropEvent(QDropEvent* event) override {
    const auto modId = folderModIdFromDrag(event->source(), event->mimeData());
    auto* sourceWidget = qobject_cast<QWidget*>(event->source());
    if (modId.isEmpty() || !sourceWidget) {
      event->ignore();
      return;
    }
    event->setDropAction(Qt::MoveAction);
    event->accept();
    emit modDroppedOutOfFolder(modId, sourceWidget);
  }
};

class ModIconGridWidget : public QScrollArea {
public:
  explicit ModIconGridWidget(QWidget* parent = nullptr)
      : QScrollArea(parent),
        m_contentWidget(new ModIconGridContentWidget(this)),
        m_flowLayout(new FlowLayout(m_contentWidget)) {
    setFrameShape(QFrame::NoFrame);
    setWidgetResizable(true);
    setAutoFillBackground(true);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setStyleSheet("QScrollArea {border: none; background-color: transparent;}");
    setAttribute(Qt::WA_StyledBackground);
    setWidget(m_contentWidget);

    m_flowLayout->setContentsMargins(0, 0, 0, 0);
    m_flowLayout->setSpacing(4);
    m_flowLayout->setAlignment(Qt::AlignLeft);
    m_contentWidget->setObjectName("modsListContent");
    m_contentWidget->setStyleSheet("#modsListContent {background-color: transparent;}");
  }

  ModIconGridContentWidget* contentWidget() const { return m_contentWidget; }
  FlowLayout* flowLayout() const { return m_flowLayout; }

private:
  ModIconGridContentWidget* m_contentWidget;
  FlowLayout* m_flowLayout;
};

static void deselectOtherIcons(QLayout* layout, ModIconWidget* selectedItem) {
  findChildWidgetBy(layout, [selectedItem](QWidget* widget) {
    auto* icon = qobject_cast<ModIconWidget*>(widget);
    if (icon && icon != selectedItem && icon->isSelected())
      icon->setSelected(false);
    return false;
  });
}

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

  if (ProfileSettings::get()->value(STK_BASEGAMEID).toString() == "DDLC") {
    auto* browseIcon = new IconButton(LucideIcons::globe);
    browseIcon->setToolTip(tr("Browse mods"));
    connect(browseIcon, &IconButton::clicked, this, [this](){
      m_router->navigate("/mods/online");
    });
    headerLayout->addWidget(browseIcon);
  }

  // headerLayout->addStretch();
  auto* searchBar = new QLineEdit();
  addRetranslateCallback(this, [searchBar, this] {
    searchBar->setPlaceholderText(tr("Search mods"));
  });
  // Filter the mods grid as the search text changes.
  connect(searchBar, &QLineEdit::textEdited, this, [this](const QString& text){
    findChildWidgetBy(m_modIconGrid->flowLayout(), [this, text](QWidget* w){
      if (auto icon = qobject_cast<ModIconWidget*>(w)) {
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

  auto* createFolderButton = new IconButton(LucideIcons::folder_plus);
  createFolderButton->setToolTip(tr("Create folder from selected mods"));
  createFolderButton->setEnabled(false);
  m_createFolderButton = createFolderButton;
  connect(createFolderButton, &IconButton::clicked, this,
          &ModsScreen::createFolderFromSelection);
  multiselectLayout->addWidget(createFolderButton);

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
          findChildWidgetBy(m_modIconGrid->flowLayout(), [&selectedModIds](QWidget *w) {
            if (auto icon = qobject_cast<ModIconWidget *>(w);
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


  
  m_modIconGrid = new ModIconGridWidget();
  connect(m_modIconGrid->contentWidget(),
          &ModIconGridContentWidget::modDroppedOutOfFolder, this,
          &ModsScreen::handleModDropOutOfFolder);
  auto cef = new ClickEventFilter();
  connect(cef, &ClickEventFilter::clicked, this, [this](QWidget*){
    enableMultiselectToolbar(false);
    findChildWidgetBy(m_modIconGrid->flowLayout(), [this](QWidget* w){
      if (auto icon = qobject_cast<ModIconWidget*>(w)) {
        if (icon->isSelected()) {
          icon->setSelected(false);
        }
      }
      return false;
    });
  });
  m_modIconGrid->contentWidget()->installEventFilter(cef);
  m_listContentStack->addWidget(m_modIconGrid);

  rebuildModItems();

  connect(ModsIndex::get().get(), &ModsIndex::modInstalled,
          this, &ModsScreen::addModItem);
  connect(ModsIndex::get().get(), &ModsIndex::modRemoved,
          this, &ModsScreen::removeModItem);
  connect(ModsIndex::get().get(), &ModsIndex::modUpdated,
          this, [this](ModsIndex::Mod) { rebuildModItems(); });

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
  Q_UNUSED(s);
  int selectedCount = 0;
  findChildWidgetBy(m_modIconGrid->flowLayout(), [&selectedCount](QWidget* w) {
    if (auto icon = qobject_cast<ModIconWidget*>(w);
        icon && !icon->property("modId").toString().isEmpty() &&
        icon->isSelected()) {
      ++selectedCount;
    }
    return false;
  });
  m_createFolderButton->setEnabled(selectedCount >= 2);
  if (selectedCount == 0) {
    enableMultiselectToolbar(false);
  }
}

void ModsScreen::updateModsCountLabel() {
  m_modsCountLabel->setText(QString("Mods: %1").arg(ModsIndex::get()->getMods().size()));
};
void ModsScreen::updateModsListDisplay() {
  if (ModsIndex::get()->getMods().size() != 0) {
    m_listContentStack->setCurrentWidget(m_modIconGrid);
  } else {
    m_listContentStack->setCurrentWidget(m_listContentPlaceholder);
  }
}

void ModsScreen::addModItem(ModsIndex::Mod mod) {
  Q_UNUSED(mod);
  rebuildModItems();
}

void ModsScreen::removeModItem(QString modId) {
  Q_UNUSED(modId);
  rebuildModItems();
}

void ModsScreen::rebuildModItems() {
  m_createFolderButton->setEnabled(false);
  enableMultiselectToolbar(false);
  while (auto* item = m_modIconGrid->flowLayout()->takeAt(0)) {
    delete item->widget();
    delete item;
  }

  const auto& mods = ModsIndex::get()->getMods();
  const auto& folders = ModsIndex::get()->getModFolders();
  for (const auto& item : ModsIndex::get()->getLayoutOrder()) {
    if (item.type == ModsIndex::LayoutItem::Type::Mod) {
      const auto modIt = std::find_if(
          mods.begin(), mods.end(),
          [&item](const ModsIndex::Mod& mod) { return mod.id == item.id; });
      if (modIt != mods.end())
        m_modIconGrid->flowLayout()->addWidget(
            createModIcon(*modIt, m_modIconGrid->contentWidget()));
      continue;
    }

    const auto folderIt = std::find_if(
        folders.begin(), folders.end(),
        [&item](const ModsIndex::ModFolder& folder) {
          return folder.id == item.id;
        });
    if (folderIt == folders.end())
      continue;

    QVector<QPixmap> folderIcons;
    for (const auto& folderModId : folderIt->modIds) {
      const auto folderModIt =
          std::find_if(mods.begin(), mods.end(), [&folderModId](const auto& mod) {
            return mod.id == folderModId;
          });
      if (folderModIt != mods.end() && folderIcons.size() < 3)
        folderIcons.append(QPixmap(folderModIt->getIconPath().c_str()));
    }

    auto* icon = new ModIconWidget(
        {}, QString::fromStdString(folderIt->name),
        m_modIconGrid->contentWidget(), true);
    icon->setProperty(
        "layoutRef",
        QString::fromStdString(item.toStorageString()));
    icon->setFolderIcons(folderIcons);
    connect(icon, &ModIconWidget::folderClicked, this,
            [this, folder = *folderIt, icon]() {
              showFolderPopup(folder, icon);
            });
    connect(icon, &ModIconWidget::moveRequested, this,
            &ModsScreen::handleModMoveRequest);
    m_modIconGrid->flowLayout()->addWidget(icon);
  }

  updateModsCountLabel();
  updateModsListDisplay();
}

ModIconWidget* ModsScreen::createModIcon(const ModsIndex::Mod& mod,
                                         QWidget* parent,
                                         QWidget* folderPopup) {
  auto* icon = new ModIconWidget(QPixmap(mod.getIconPath().c_str()),
                                 QString::fromStdString(mod.name), parent,
                                 false, folderPopup != nullptr);
  icon->setProperty("modId", QString::fromStdString(mod.id));
  icon->setProperty(
      "layoutRef",
      QString::fromStdString(
          ModsIndex::LayoutItem{ModsIndex::LayoutItem::Type::Mod, mod.id}
              .toStorageString()));
  connect(icon, &ModIconWidget::deselectOtherIconsEvent, this,
          [parent](ModIconWidget* selectedItem) {
            deselectOtherIcons(parent->layout(), selectedItem);
          });

  if (folderPopup) {
    connect(icon, &ModIconWidget::doubleClicked, folderPopup,
            [this, folderPopup, mod]() {
              folderPopup->close();
              openModInfo(mod);
            });
  } else {
    connect(icon, &ModIconWidget::doubleClicked, this,
            [this, mod]() { openModInfo(mod); });
    connect(icon, &ModIconWidget::multiselectStart, this,
            [this]() { enableMultiselectToolbar(true); });
    connect(icon, &ModIconWidget::multiselectEnd, this,
            [this]() { enableMultiselectToolbar(false); });
    connect(icon, &ModIconWidget::selected, this, &ModsScreen::onItemSelected);
    connect(icon, &ModIconWidget::moveRequested, this,
            &ModsScreen::handleModMoveRequest);
    connect(icon, &ModIconWidget::modDroppedOutOfFolder, this,
            &ModsScreen::handleModDropOutOfFolder);
  }
  return icon;
}

void ModsScreen::createFolderFromSelection() {
  std::vector<std::string> selectedModIds;
  findChildWidgetBy(m_modIconGrid->flowLayout(), [&selectedModIds](QWidget* widget) {
    if (auto* icon = qobject_cast<ModIconWidget*>(widget);
        icon && !icon->property("modId").toString().isEmpty() &&
        icon->isSelected()) {
      selectedModIds.push_back(icon->property("modId").toString().toStdString());
    }
    return false;
  });
  if (selectedModIds.size() < 2)
    return;

  bool accepted = false;
  const QString name =
      QInputDialog::getText(getMainWindow(), tr("Create mod folder"),
                            tr("Folder name:"), QLineEdit::Normal, QString(),
                            &accepted)
          .trimmed();
  if (!accepted || name.isEmpty())
    return;

  if (!ModsIndex::get()->createModFolder(name.toStdString(), selectedModIds)) {
    Dialog::showActionDialog(
        getMainWindow(), tr("Could not create folder"),
        tr("The folder could not be saved. Check that the selected mods are "
           "still available and try again."),
        QString(), Dialog::Confirm);
    return;
  }

  enableMultiselectToolbar(false);
  rebuildModItems();
}

void ModsScreen::showFolderPopup(const ModsIndex::ModFolder& folder,
                                 ModIconWidget* folderIcon) {
  findChildWidgetBy(m_modIconGrid->flowLayout(), [](QWidget* widget) {
    if (auto* icon = qobject_cast<ModIconWidget*>(widget);
        icon && icon->isSelected()) {
      icon->setSelected(false);
    }
    return false;
  });
  enableMultiselectToolbar(false);

  auto* menu = new QWidget(folderIcon, Qt::Popup | Qt::FramelessWindowHint);
  menu->setAttribute(Qt::WA_DeleteOnClose);
  menu->setStyleSheet("background-color: transparent;");

  auto* popupLayout = new QVBoxLayout(menu);
  popupLayout->setContentsMargins(0, 0, 0, 0);

  auto* content = new QWidget(menu);
  popupLayout->addWidget(content);
  content->setObjectName("popupContainer");
  content->setStyleSheet(R"(
  #popupContainer {
    background-color: qlineargradient(
      x1:0, y1:0, x2:0, y2: 1, 
      stop: 0.7 rgba(0,0,0, 0.6), stop: 0.87 rgba(0,0,0, 0.9)
    ); 
    border-radius: 8px;
  }
)");
  content->setFixedWidth(3 * 82 + 2 * 4 + 16);
  auto* layout = new QVBoxLayout(content);
  layout->setContentsMargins(8, 8, 8, 8);
  layout->setSpacing(8);
  layout->setAlignment(Qt::AlignTop);

  auto* iconsWidget = new QWidget(content);
  auto* iconsLayout = new FlowLayout(iconsWidget);
  iconsLayout->setContentsMargins(0, 0, 0, 0);
  iconsLayout->setSpacing(4);
  iconsLayout->setAlignment(Qt::AlignLeft);
  layout->addWidget(iconsWidget,1);

  const auto& mods = ModsIndex::get()->getMods();
  for (const auto& modId : folder.modIds) {
    const auto modIt = std::find_if(
        mods.begin(), mods.end(),
        [&modId](const ModsIndex::Mod& mod) { return mod.id == modId; });
    if (modIt == mods.end())
      continue;

    const auto mod = *modIt;
    auto* icon = createModIcon(mod, iconsWidget, menu);
    icon->setProperty("folderId", QString::fromStdString(folder.id));
    iconsLayout->addWidget(icon);
  }

  auto* title = new ClickableLabel(QString::fromStdString(folder.name));
  title->setAlignment(Qt::AlignLeft);
  title->setCursor(Qt::PointingHandCursor);
  title->setToolTip(tr("Click to rename"));
  title->setStyleSheet(
      "QLabel { color: white; font-size: 12px; font-weight: 600; }");
  layout->addWidget(title);

  auto* titleButLineEdit = new QLineEdit(QString::fromStdString(folder.name));
  titleButLineEdit->setAlignment(Qt::AlignLeft);
  titleButLineEdit->setStyleSheet(
      "QLineEdit { color: white; font-size: 12px; font-weight: 600; background-color: transparent; border: none; padding: 0; }");

  connect(titleButLineEdit, &QLineEdit::editingFinished, this, 
    [this, folder, menu, layout, title, titleButLineEdit]{
      auto name = titleButLineEdit->text().trimmed();
      if (name.isEmpty() ||
          name == QString::fromStdString(folder.name)) {
        goto hideLineEdit;
      }

      if (!ModsIndex::get()->renameModFolder(folder.id,
                                             name.toStdString())) {
        Dialog::showActionDialog(
            getMainWindow(), tr("Could not rename folder"),
            tr("The folder name could not be saved."), QString(),
            Dialog::Confirm);
        goto hideLineEdit;
      }

      menu->close(); // uhm
      rebuildModItems();
      hideLineEdit:
      layout->replaceWidget(titleButLineEdit, title);
      titleButLineEdit->setParent(nullptr);
      return;
    }
  );

  connect(title, &ClickableLabel::clicked, this,
    [layout, title, titleButLineEdit]() {
      layout->replaceWidget(title, titleButLineEdit);
      title->setParent(nullptr);
      titleButLineEdit->setFocus();
      titleButLineEdit->selectAll();  
    }
  );

  menu->adjustSize();
  menu->move(folderIcon->mapToGlobal(QPoint(0, folderIcon->height())));
  menu->show();
}

void ModsScreen::handleModMoveRequest(const QString& itemRef,
                                      const QString& targetRef,
                                      bool insertAfter) {
  const auto item =
      ModsIndex::LayoutItem::fromStorageString(itemRef.toStdString());
  const auto target =
      ModsIndex::LayoutItem::fromStorageString(targetRef.toStdString());
  if (!item || !target)
    return;

  const bool moved =
      item->type == ModsIndex::LayoutItem::Type::Mod &&
              target->type == ModsIndex::LayoutItem::Type::Folder
          ? ModsIndex::get()->addModToFolder(item->id, target->id)
          : ModsIndex::get()->moveLayoutItem(*item, *target, insertAfter);
  if (!moved) {
    Dialog::showActionDialog(
        getMainWindow(), tr("Could not move item"),
        tr("The item could not be moved or saved."), QString(),
        Dialog::DialogType::Confirm);
  }
  rebuildModItems();
}

void ModsScreen::handleModDropOutOfFolder(const QString& modId,
                                          QWidget* sourceWidget) {
  if (!ModsIndex::get()->removeModFromFolder(modId.toStdString())) {
    Dialog::showActionDialog(
        getMainWindow(), tr("Could not move mod out of folder"),
        tr("The mod could not be removed from its folder."), QString(),
        Dialog::DialogType::Confirm);
    return;
  }

  if (sourceWidget) {
    auto* popup = sourceWidget->window();
    QTimer::singleShot(0, popup, &QWidget::close);
  }
  QTimer::singleShot(0, this, [this]() { rebuildModItems(); });
}

void ModsScreen::openModInfo(const ModsIndex::Mod& mod) {
  m_router->navigate(QString("/mods/%1").arg(QString::fromStdString(mod.id)));
}

void ModsScreen::onAddModButtonClicked() {
  auto *anchor = qobject_cast<QWidget *>(sender());
  if (!anchor)
    anchor = this;

  auto *menu = new QMenu(anchor);
  menu->setAttribute(Qt::WA_DeleteOnClose);
  menu->setStyleSheet("QMenu{background-color: transparent;}");

  auto *content = new AddModSourceMenuContent();
  auto *action = new QWidgetAction(menu);
  action->setDefaultWidget(content);
  menu->addAction(action);

  connect(
      content, &AddModSourceMenuContent::sourceSelected, this,
      [this, menu](AddModSourceMenuContent::Source selected) {
        menu->close();
        QTimer::singleShot(0, this, [this, selected]() {
          if (selected == AddModSourceMenuContent::Source::None)
            return;

          const auto iconResolver =
              QSettings().value(GSTK_DISABLE_MOD_ICON_DIALOG, false).toBool()
                  ? ModsIndex::IconResolver{}
                  : ModIconPicker::makeResolver();
          const auto reportWorkerError =
              [](const QString& message, const QString& details) {
                QMetaObject::invokeMethod(
                    qApp,
                    [message, details]() {
                      auto* dialogParent = getMainWindow();
                      if (!dialogParent)
                        return;
                      Dialog::showActionDialog(
                          dialogParent,
                          QCoreApplication::translate("ModsScreen", "Install Error"),
                          message, details, Dialog::DialogType::Confirm);
                    },
                    Qt::QueuedConnection);
              };

          QString modPath;
          if (selected == AddModSourceMenuContent::Source::Folder) {
            modPath = QFileDialog::getExistingDirectory(
                getMainWindow(), tr("Select a mod directory."));
          } else if (selected == AddModSourceMenuContent::Source::Archive) {
            modPath = QFileDialog::getOpenFileName(
                getMainWindow(), tr("Select a mod archive."), QString(),
                tr("Archive file") +
                    // archive formats that LibArchive supports
                    " (*.zip *.tar *.tar.gz *.tgz *.tar.bz2 *.tbz2 *.tar.xz "
                    "*.txz *.7z *.rar)");
          }
          if (modPath.isEmpty())
            return;

          CPPTRACE_TRY {
            if (selected == AddModSourceMenuContent::Source::Archive) {
              const QString storagePath =
                  QSettings().value(GSTK_STORAGE_PATH).toString();
              QDir storageDir(storagePath);
              if (storagePath.isEmpty() || !storageDir.mkpath(".")) {
                throw std::runtime_error(
                    "Could not access the mod storage path.");
              }
              QString extractionName = QFileInfo(modPath).completeBaseName();
              extractionName.replace(QRegularExpression("[^A-Za-z0-9._-]+"),
                                     "_");
              if (extractionName.isEmpty()) {
                extractionName = "mod-archive";
              }
              const QString extractionPath = storageDir.filePath(extractionName);
              if (iconResolver) {
                QThreadPool::globalInstance()->start(
                    [modPath, extractionPath, iconResolver,
                     reportWorkerError]() mutable {
                      try {
                        const auto result =
                            ModArchiveInstaller::installFromArchive(
                                modPath, extractionPath, {}, {},
                                std::move(iconResolver));
                        if (!result.installed) {
                          reportWorkerError(
                              QCoreApplication::translate(
                                  "ModsScreen",
                                  "The archive does not contain a recognizable Ren'Py game structure."),
                              result.extractionDirectory);
                        }
                      } catch (const std::exception& error) {
                        reportWorkerError(
                            QCoreApplication::translate(
                                "ModsScreen",
                                "An error was occured while installing the mod."),
                            QString::fromUtf8(error.what()));
                      }
                    });
                return;
              }
              const auto result = ModArchiveInstaller::installFromArchive(
                  modPath, extractionPath);
              if (!result.installed) {
                Dialog::showActionDialog(getMainWindow(), tr("Install Error"),
                                         tr("The archive does not contain a "
                                            "recognizable Ren'Py game "
                                            "structure."),
                                         result.extractionDirectory,
                                         Dialog::DialogType::Confirm);
              }
            } else {
              if (iconResolver) {
                QThreadPool::globalInstance()->start(
                    [modPath, iconResolver, reportWorkerError]() mutable {
                      try {
                        ModsIndex::get()->installMod(
                            modPath.toStdString(), {}, std::move(iconResolver));
                      } catch (const std::exception& error) {
                        reportWorkerError(
                            QCoreApplication::translate(
                                "ModsScreen",
                                "An error was occured while installing the mod."),
                            QString::fromUtf8(error.what()));
                      }
                    });
              } else {
                ModsIndex::get()->installMod(modPath.toStdString());
              }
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
      });

  menu->popup(anchor->mapToGlobal(QPoint(0, anchor->height())));
}

#include "Mods.moc"
