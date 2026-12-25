#include "OnlineModsIndex.hpp"
#include "MainWindow.hpp"
#include <QApplication>
#include <QClipboard>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QScrollArea>
#include <QScrollBar>
#include <QPainterPath>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QWidgetAction>
#include "ui/ElidedLabel.hpp"
#include "ui/GradientBackground.hpp"
#include "ui/IconButton.hpp"
#include "ui/ImageLoadingWidget.hpp"
#include "ui/MESWidgets.hpp"
#include "ui/PixmapWidget.hpp"
#include "utils/FlowLayout.hpp"
#include "utils/LucideIcons.hpp"
#include "ui/Router.hpp"
#include "ui/LoadingCircle.hpp"
#include "utils/ModIndex.hpp"
#include "utils/OnlineModsIndex.hpp"
#include "utils/ModArchiveInstaller.hpp"
#include "utils/utils.hpp"
#include <QComboBox>
#include <QMouseEvent>
#include <QPointer>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QProgressBar>
#include <QRegularExpression>
#include <QRandomGenerator>
#include <QSettings>
#include <QtConcurrent/QtConcurrent>
#include <QTimer>
#include <QUrlQuery>
#include <array>
#include <utility>
#include "utils/FileDownloader.hpp"
extern "C" {
#include <lexbor/html/parser.h>
#include <lexbor/dom/interfaces/element.h>
#include <lexbor/dom/collection.h>
}
#include "consts.hpp"
#include "utils/i18n.hpp"

// fuck you windows in particular
#undef min
#undef max

class OMIThumbnail : public QWidget {
  Q_OBJECT
private:
  bool m_hovered = false;

  QNetworkAccessManager* m_nm = nullptr;

  ImageLoadingWidget* m_child = nullptr;
  
  const int m_padding = 8;
  const int m_radius = 4;
public:
  void setHovered(bool hovered){
    m_hovered = hovered;
    update();
  }

  void resizeEvent(QResizeEvent* event) override {
    updateChildRender();
  }
  void paintEvent(QPaintEvent* event) override {
    // Draw a rounded rectangle at `this->rect()` with *only* a 4px outline, 
    // using gradient color of c_primaryLightColor at the top-left and c_secondaryLightColor at the bottom-right

    if (m_hovered) {
      QPainter painter(this);
      painter.setRenderHint(QPainter::Antialiasing, true);

      QLinearGradient gradient(rect().topLeft(), rect().bottomRight());
      gradient.setColorAt(0.0, c_primaryLightColor);
      gradient.setColorAt(1.0, c_secondaryLightColor);

      QPen pen(gradient, m_radius);
      painter.setPen(pen);
      painter.setBrush(Qt::NoBrush);

      // Inset by half the pen width (2px) so the 4px border stays inside the widget bounds
      painter.drawRoundedRect(rect().adjusted(2, 2, -2, -2), 4, 4);
    }
  }
  void updateChildRender() {
    // Ensure padding doesn't result in negative dimensions if the window gets too small
    int childX = m_padding;
    int childY = m_padding;
    int childWidth = qMax(0, width() - (2 * m_padding));
    int childHeight = qMax(0, height() - (2 * m_padding));

    // Apply the padded geometry to the child
    m_child->setGeometry(childX, childY, childWidth, childHeight);

    QPainterPath path;
    path.addRoundedRect(m_child->rect(), m_radius, m_radius);
    QRegion roundedRegion(path.toFillPolygon().toPolygon());

    m_child->setMask(roundedRegion);
  }

  /*
   * @params displaySize image display size (including padding for the hover border)
   */
  explicit OMIThumbnail(QUrl imageUrl, QSize displaySize, QNetworkAccessManager* networkManager, QWidget* parent = nullptr)
    : QWidget(parent), m_nm(networkManager) {
    setFixedSize(displaySize);
    m_child = new ImageLoadingWidget(imageUrl, m_nm, "", this);

    updateChildRender();
  }
};

class OnlineModItem : public QWidget {
  Q_OBJECT
private:
  OnlineMod m_mod;
  Router* m_router = nullptr;
  QNetworkAccessManager* m_nm; // "Owned" by OnlineModsIndexScreen
  OMIThumbnail* m_thumbnail = nullptr;
public:
  explicit OnlineModItem(Router* router, QNetworkAccessManager* networkManager,
                         OnlineMod mod, QWidget* parent = nullptr)
    : QWidget(parent), m_mod(std::move(mod)), m_router(router),
      m_nm(networkManager) {
    setFixedWidth(258);
    setCursor(Qt::PointingHandCursor);

    auto* layout = new QVBoxLayout(this);
    layout->setSpacing(4);
    layout->setAlignment(Qt::AlignTop);

    // OMIThumbnail (16:9 ratio), title and author
    m_thumbnail = new OMIThumbnail(QUrl::fromUserInput(QString::fromStdString(m_mod.imageUrl)), QSize(250, 140), m_nm, this);
    layout->addWidget(m_thumbnail);

    auto* titleLabel = new ElidedLabel(QString::fromStdString(m_mod.name), this);
    //titleLabel->setWordWrap(true);
    titleLabel->setFont(QFont("Quicksand", 12, QFont::Weight::DemiBold));
    titleLabel->setMaxLines(2);
    layout->addWidget(titleLabel);

    auto* authorLabel = new QLabel(QString::fromStdString(m_mod.author), this);
    authorLabel->setFont(QFont("Quicksand", 10));
    layout->addWidget(authorLabel);

    for (auto* child : findChildren<QWidget*>()) {
      child->setAttribute(Qt::WA_TransparentForMouseEvents);
    }
  }
  void enterEvent(QEnterEvent* event) override {
    m_thumbnail->setHovered(true);
    QWidget::enterEvent(event);
  }
  void leaveEvent(QEvent* event) override {
    m_thumbnail->setHovered(false);
    QWidget::leaveEvent(event);
  }
  void mouseReleaseEvent(QMouseEvent* event) override {
    if (event->button() == Qt::LeftButton) {
      m_router->navigate("/mods/online/info", m_mod);
      event->accept();
      return;
    }
    QWidget::mouseReleaseEvent(event);
  }
};

class IndexFilterWidget : public QWidget {
  Q_OBJECT
public:
  explicit IndexFilterWidget(QWidget* parent = nullptr) : QWidget(parent) {
    static const std::array<std::pair<ListSorting, const char*>, 5> sorts {{
      {ListSorting::Newest, QT_TR_NOOP("Newest")},
      {ListSorting::Oldest, QT_TR_NOOP("Oldest")},
      {ListSorting::TitleAZ, QT_TR_NOOP("Title A-Z")},
      {ListSorting::TitleZA, QT_TR_NOOP("Title Z-A")},
      {ListSorting::Author, QT_TR_NOOP("Author")},
    }};
    static const std::array<std::pair<ModStatus, const char*>, 6> statuses {{
      {ModStatus::Unspecified, QT_TR_NOOP("Unspecified")},
      {ModStatus::Full, QT_TR_NOOP("Full Release")},
      {ModStatus::Demo, QT_TR_NOOP("Demo Release")},
      {ModStatus::InDev, QT_TR_NOOP("In Development")},
      {ModStatus::Discontinued, QT_TR_NOOP("Discontinued")},
      {ModStatus::Active, QT_TR_NOOP("Active Development")},
    }};

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(12, 12, 12, 12);
    layout->setSpacing(2);
    setFixedWidth(280);
    setupGradientWidget(this);

    auto* sortingLayout = new QHBoxLayout();
    auto* sortByLabel = new QLabel(this);
    m_sortSelector = new QComboBox(this);
    for (const auto& [sorting, name] : sorts) {
      Q_UNUSED(sorting);
      m_sortSelector->addItem(tr(name));
    }
    sortingLayout->addWidget(sortByLabel);
    sortingLayout->addWidget(m_sortSelector, 1);
    layout->addLayout(sortingLayout);
    layout->addSpacing(6);

    auto* statusLabel = new QLabel(this);
    layout->addWidget(statusLabel);
    auto* statusesLayout = new FlowLayout();
    statusesLayout->setSpacing(6);
    for (const auto& [status, name] : statuses) {
      Q_UNUSED(status);
      auto* chip = new ChipButton(tr(name), this);
      statusesLayout->addWidget(chip);
      m_statusChips.emplace_back(status, chip);
      connect(chip, &QPushButton::toggled, this, [this] {
        updateFilterState(true);
      });
    }
    layout->addLayout(statusesLayout);

    addRetranslateCallback(this, [this, sortByLabel, statusLabel] {
      sortByLabel->setText(tr("Sort by"));
      for (size_t i = 0; i < sorts.size(); ++i) {
        m_sortSelector->setItemText(static_cast<int>(i), tr(sorts[i].second));
      }
      statusLabel->setText(tr("Status"));
      for (size_t i = 0; i < statuses.size(); ++i) {
        m_statusChips[i].second->setText(tr(statuses[i].second));
      }
    });

    connect(m_sortSelector, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int index) {
      if (index >= 0 && index < static_cast<int>(sorts.size())) {
        updateFilterState();
        emit sortingChanged(sorts[index].first);
      }
    });
  }

  QComboBox* sortSelector() const { return m_sortSelector; }

signals:
  void sortingChanged(ListSorting sorting);
  void filterStateChanged(bool active);
  void statusesChanged(ModStatus statuses);

private:
  void updateFilterState(bool statusesChanged = false) {
    bool active = m_sortSelector->currentIndex() != 0;
    ModStatus selectedStatuses = ModStatus::None;
    for (const auto& [status, chip] : m_statusChips) {
      if (!chip->isChecked()) continue;
      active = true;
      selectedStatuses |= status;
    }
    if (statusesChanged) emit this->statusesChanged(selectedStatuses);
    emit filterStateChanged(active);
  }

  QComboBox* m_sortSelector = nullptr;
  std::vector<std::pair<ModStatus, ChipButton*>> m_statusChips;
};



OnlineModsIndexScreen::OnlineModsIndexScreen(Router* router, QWidget* parent) : QWidget(parent) {
  m_router = router;
  m_nm = createNetworkAccessManager(this);

  setStyleSheet(
    QString("#header {background-color: %1;} #footer {background-color: %2;}")
    .arg(qColorToCSSrgb(c_bgGradientColorTop), qColorToCSSrgb(c_bgGradientColorBottom))
  );

  setWindowTitle("Browse Mods");
  auto* layout = new QVBoxLayout(this);
  static const int margin = 24;

  layout->setContentsMargins(margin, margin, margin, margin);
  layout->setSpacing(4);
  layout->setAlignment(Qt::AlignTop);

  auto* header = new QWidget(this);
  header->setObjectName("header");
  header->setFixedHeight(40);
  header->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
  layout->addWidget(header);

  auto* headerLayout = new QHBoxLayout(header);
  headerLayout->setContentsMargins(8, 0, 8, 0);
  headerLayout->setAlignment(Qt::AlignLeft);

  auto* backButton = new IconButton(LucideIcons::arrow_left);
  connect(backButton, &IconButton::clicked, [this](){
    m_router->navigate("/mods");
  });
  headerLayout->addWidget(backButton);

  auto* refreshButton = new IconButton(LucideIcons::refresh_cw);
  connect(refreshButton, &IconButton::clicked, [this](){
    this->m_currentIndex->refresh();
    queryIndex();
  });
  headerLayout->addWidget(refreshButton);

  auto* searchBar = new QLineEdit(header);
  addRetranslateCallback(this, [searchBar, this] { 
    searchBar->setPlaceholderText(tr("Search mods"));
  });
  searchBar->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
  connect(searchBar, &QLineEdit::editingFinished, this, [this, searchBar](){
    m_searchQuery = searchBar->text().toStdString();
    m_page = 0;
    queryIndex();
  });
  headerLayout->addWidget(searchBar, 1);

  auto* modsCountLabel = new QLabel();
  headerLayout->addWidget(modsCountLabel);
  auto updateModsCountLabel = [this, modsCountLabel](){
    modsCountLabel->setText(QString("Mods: %1").arg(m_totalItems));
  };
  updateModsCountLabel();

  auto* indexSelector = new QComboBox(header);
  QList<QPointer<OnlineIndex>> indexes {{
    QPointer<OnlineIndex>(new DDMCIndex(this)),
    QPointer<OnlineIndex>(new DokiModsDotMeIndex(this))
  }}; 

  for (auto& index : indexes) {
    indexSelector->addItem(index->displayName());
  }

  connect(indexSelector, QOverload<int>::of(&QComboBox::currentIndexChanged), [this, indexes](int idx){
    if (idx < 0 || idx >= indexes.size()) return;
    auto index = indexes[idx];
    if (!index) return;
    m_currentIndex = index;
    queryIndex();
  });
  m_currentIndex = indexes[0];

  headerLayout->addWidget(indexSelector);

  auto filterButton = new IconButton(LucideIcons::filter);
  auto filterMenu = new QMenu();

  {
    auto* filterWidget = new IndexFilterWidget();
    connect(filterWidget, &IndexFilterWidget::sortingChanged, this, [this](ListSorting sorting) {
      m_sort = sorting;
      m_page = 0;
      queryIndex();
    });
    connect(filterWidget, &IndexFilterWidget::statusesChanged, this, [this](ModStatus statuses) {
      m_statuses = statuses;
      m_page = 0;
      queryIndex();
    });
    connect(filterWidget, &IndexFilterWidget::filterStateChanged,
            filterButton, &IconButton::setSelected);
    connect(this, &OnlineModsIndexScreen::indexQuerying, filterWidget, [filterWidget](bool querying) {
      filterWidget->sortSelector()->setEnabled(!querying);
    });

    auto filterWidgetAction = new QWidgetAction(filterMenu);
    filterWidgetAction->setDefaultWidget(filterWidget);
    filterMenu->addAction(filterWidgetAction);
  }

  filterButton->setMenu(filterMenu);

  headerLayout->addWidget(filterButton);
  
  m_container = new QStackedWidget(this);
  setupGradientWidget(m_container);
  m_container->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
  layout->addWidget(m_container);

  m_scrollArea = new QScrollArea(m_container);
  m_content = new QWidget();
  m_content->setObjectName("content");
  m_scrollArea->setWidget(m_content);
  m_scrollArea->setStyleSheet("QScrollArea { background: transparent; }");
  m_content->setStyleSheet("#content { background: transparent; }");
  m_scrollArea->setFrameShape(QFrame::NoFrame);
  m_scrollArea->setWidgetResizable(true);
  m_scrollArea->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  m_contentLayout = new FlowLayout(m_content);
  m_contentLayout->setSpacing(8);
  m_contentLayout->setAlignment(Qt::AlignHCenter);
  m_container->addWidget(m_scrollArea);


  m_placeholderWidget = new QWidget();
  auto* loadingCircle = new LoadingCircle(m_placeholderWidget);
  loadingCircle->setScale(2);
  loadingCircle->setColor(QColorConstants::Black);
  auto* pContentLayout = new QVBoxLayout(m_placeholderWidget);
  pContentLayout->addWidget(loadingCircle, 0, Qt::AlignCenter);
  m_container->addWidget(m_placeholderWidget);

  m_exceptionWidget = new QWidget();
  auto* exceptionLayout = new QVBoxLayout(m_exceptionWidget);
  m_exceptionLabel = new QLabel();
  m_exceptionLabel->setWordWrap(true);
  m_exceptionLabel->setAlignment(Qt::AlignCenter);
  exceptionLayout->addWidget(m_exceptionLabel, 0, Qt::AlignCenter);
  m_container->addWidget(m_exceptionWidget);


  auto* footer = new QWidget(this);
  footer->setObjectName("footer");
  footer->setFixedHeight(40);
  footer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
  layout->addWidget(footer);
  m_footer = footer;

  auto* footerLayout = new QHBoxLayout(footer);
  footerLayout->setAlignment(Qt::AlignCenter);
  footerLayout->setContentsMargins(10, 0, 10, 0);
  footerLayout->setSpacing(8); 

  auto* firstPageBtn = new IconButton(LucideIcons::chevrons_left);
  connect(firstPageBtn, &IconButton::clicked, [this](){
      setPage(0);
  });
  footerLayout->addWidget(firstPageBtn);

  auto* prevPageBtn = new IconButton(LucideIcons::chevron_left);
  connect(prevPageBtn, &IconButton::clicked, [this](){
      if (m_page > 0) {
        setPage(m_page - 1);
      }
  });
  footerLayout->addWidget(prevPageBtn);

  footerLayout->addStretch(1);

  auto* pageInput = new QLineEdit(footer);
  pageInput->setFixedWidth(40);
  pageInput->setAlignment(Qt::AlignCenter);
  pageInput->setText(QString::number(m_page + 1));
  connect(pageInput, &QLineEdit::editingFinished, [this, pageInput](){
      bool ok;
      int newPage = pageInput->text().toInt(&ok);
      if (ok && newPage > 0 && newPage <= m_totalPages) {
        setPage(newPage - 1); // Convert to 0-based index
      } else {
        pageInput->setText(QString::number(m_page + 1)); // Reset to current page
      }
  });
  //footerLayout->addWidget(pageInput);

  auto* perPageInput = new QLineEdit(footer);
  perPageInput->setFixedWidth(40);
  perPageInput->setAlignment(Qt::AlignCenter);
  perPageInput->setText(QString::number(m_perPage));
  connect(perPageInput, &QLineEdit::editingFinished, [this, perPageInput](){
      bool ok;
      int newPerPage = perPageInput->text().toInt(&ok); 
      if (ok && newPerPage > 0 && newPerPage <= m_totalPages) {
        setPerPage(newPerPage);
      } else {
        perPageInput->setText(QString::number(m_perPage)); 
      }
  });
  //footerLayout->addWidget(perPageInput);


  struct PaginationComposeContext {
    std::vector<QWidget*> elements;
    bool firstCompose = true;
    size_t position = 0;
  };

  auto footerPaginationContext = std::make_shared<PaginationComposeContext>();
  footerPaginationContext->elements.reserve(5);
  auto pl1 = new QLabel();
  auto pl2 = new QLabel();
  auto pl3 = new QLabel();
  auto recomposePagination = [
    this,
    footerPaginationContext, footerLayout, 
    pageInput, perPageInput, 
    pl1, pl2, pl3
  ](){
    for (auto* elem : footerPaginationContext->elements) {
      footerLayout->removeWidget(elem);
    }
    footerPaginationContext->elements.clear();

    auto paginationLine = tr("Page {page} of %1, showing {perPage} mods per page").arg(m_totalPages);
    
    // assert that only one instance of each placeholder exists
    // yeah this throws, so pay attention to this
    assert(paginationLine.count("{page}") == 1);
    assert(paginationLine.count("{perPage}") == 1);

    auto split1 = paginationLine.split("{page}");

    footerPaginationContext->elements.push_back(pl1);
    pl1->setText(split1[0].trimmed());
    footerPaginationContext->elements.push_back(pageInput);
    footerPaginationContext->elements.push_back(pl2);
    pl2->setText(split1[1].trimmed());

    for (bool checkPrevious : {true, false}) {
      QString otherToken = split1[checkPrevious ? 0 : 1];
      if (!otherToken.contains("{perPage}")) continue;
      auto split2 = otherToken.split("{perPage}");
      if (checkPrevious) {
        qobject_cast<QLabel*>(footerPaginationContext->elements[0])
          ->setText(split2[1].trimmed());
        pl3->setText(split2[0].trimmed());
        footerPaginationContext->elements.insert(
          footerPaginationContext->elements.begin(), 
          pl3
        );
        footerPaginationContext->elements.insert(
          ++footerPaginationContext->elements.begin(), 
          perPageInput
        );
      } else {
        qobject_cast<QLabel*>(footerPaginationContext->elements.back())
          ->setText(split2[0].trimmed());
        footerPaginationContext->elements.push_back(perPageInput);
        pl3->setText(split2[1].trimmed());
        footerPaginationContext->elements.push_back(pl3);
      }
      break;
    }

    if (footerPaginationContext->firstCompose) {
      footerPaginationContext->firstCompose = false;
      footerPaginationContext->position = footerLayout->count();

      for (auto* elem : footerPaginationContext->elements) {
        footerLayout->addWidget(elem);
      }
    } else {
      for (size_t i = 0; i < footerPaginationContext->elements.size(); ++i) {
        footerLayout->insertWidget(
          footerPaginationContext->position + i, 
          footerPaginationContext->elements[i]
        );
      }
    }
  };

  recomposePagination();
  
  footerLayout->addStretch(1);
  auto* nextPageBtn = new IconButton(LucideIcons::chevron_right);
  connect(nextPageBtn, &IconButton::clicked, [this](){
      if (m_page + 1 < m_totalPages) {
        setPage(m_page + 1);
      }
  });
  footerLayout->addWidget(nextPageBtn);

  auto* lastPageBtn = new IconButton(LucideIcons::chevrons_right);
  connect(lastPageBtn, &IconButton::clicked, [this](){
      if (m_page + 1 < m_totalPages) {
        setPage(m_totalPages - 1);
      }
  });
  footerLayout->addWidget(lastPageBtn);

  addRetranslateCallback(this, [=]{
    backButton->setToolTip(tr("Back"));
    refreshButton->setToolTip(tr("Refresh"));
    firstPageBtn->setToolTip(tr("First page"));
    prevPageBtn->setToolTip(tr("Previous page"));
    nextPageBtn->setToolTip(tr("Next page"));
    lastPageBtn->setToolTip(tr("Last page"));

    recomposePagination();
  });


  connect(this, &OnlineModsIndexScreen::pageNumberUpdated, [=, this](){
    auto nv = m_page;
    pageInput->setText(QString::number(nv + 1));
    queryIndex();

    // disable navigation buttons based on the value
    firstPageBtn->setEnabled(nv > 0);
    prevPageBtn->setEnabled(nv > 0);
    nextPageBtn->setEnabled(nv + 1 < m_totalPages);
    lastPageBtn->setEnabled(nv + 1 < m_totalPages);
  });

  connect(this, &OnlineModsIndexScreen::perPageNumberUpdated, [this](){
    m_totalPages = std::max(1, (m_totalItems + m_perPage - 1) / m_perPage);
    setPage(m_page >= m_totalPages ? m_totalPages - 1 : m_page);
    queryIndex();
  });

  firstPageBtn->setEnabled(false);
  prevPageBtn->setEnabled(false);


  connect(this, &OnlineModsIndexScreen::totalItemsUpdated, [this, updateModsCountLabel, recomposePagination](){
    m_totalPages = std::max(1, (m_totalItems + m_perPage - 1) / m_perPage);
    recomposePagination();
    updateModsCountLabel();
  });

  connect(this, &OnlineModsIndexScreen::indexQuerying, [=](bool querying) {
    refreshButton->setEnabled(!querying);
    indexSelector->setEnabled(!querying);
    //sortSelector->setEnabled(!querying);

    firstPageBtn->setEnabled(!querying);
    prevPageBtn->setEnabled(!querying);
    nextPageBtn->setEnabled(!querying);
    lastPageBtn->setEnabled(!querying);

    pageInput->setEnabled(!querying);
    perPageInput->setEnabled(!querying);
  });
}

void OnlineModsIndexScreen::queryIndex() {
  if (m_currentIndex != nullptr) {
    if (m_container) m_container->setCurrentWidget(m_placeholderWidget);
    //if (m_footer) m_footer->hide();
    emit indexQuerying(true);
    m_currentIndex->getMods({
      .page = m_page, .perPage = m_perPage, .sorting = m_sort,
      .statuses = m_statuses,
      .searchQuery = m_searchQuery
    }).then(this, [this](std::vector<OnlineMod> list){
      for (auto* item : m_whar) {
        m_contentLayout->removeWidget(item);
        item->deleteLater();
      }
      m_whar.clear();

      for (const auto& mod : list) {
        auto* item = new OnlineModItem(m_router, m_nm, mod, m_content);
        m_contentLayout->addWidget(item);
        m_whar.push_back(item);
      }

      const auto total = m_currentIndex->getTotalMods({
        .sorting = m_sort,
        .statuses = m_statuses,
        .searchQuery = m_searchQuery
      });

      emit indexQuerying(false);

      setTotalItems(total);

      if (m_container) {
        m_scrollArea->verticalScrollBar()->setValue(0);
        m_container->setCurrentWidget(m_scrollArea);
      }
      //if (m_footer && m_totalItems > m_perPage) m_footer->show();
    }).onFailed(this, [this](const std::exception& e){
      m_exceptionLabel->setText(QString("Failed to fetch mods: %1").arg(e.what()));
      if (m_container) m_container->setCurrentWidget(m_exceptionWidget);
      emit indexQuerying(false);
    });
  }
}


void OnlineModsIndexScreen::showEvent(QShowEvent* event) {
  if (!m_firstShown) {
    queryIndex();
  }
  m_firstShown = true;
};

void OnlineModsIndexScreen::setTotalItems(int value) {
  if (value == m_totalItems) return;
  m_totalItems = value;
  emit totalItemsUpdated();
}
void OnlineModsIndexScreen::setPage(int page) {
  if (page == m_page) return;
  if (page >= 0 && page < m_totalPages) {
    m_page = page;
    emit pageNumberUpdated();
  }
}
void OnlineModsIndexScreen::setPerPage(int value) {
  if (value == m_perPage) return;
  // why 12?
  // why would you want anything smaller than this?
  if (value > 12 && value < m_totalItems) {
    m_perPage = value;
    emit perPageNumberUpdated();
  }
}

#include "OnlineModsIndex.moc"
