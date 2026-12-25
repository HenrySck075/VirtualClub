#include "ImageViewer.hpp"

#include "ImageLoadingWidget.hpp"

#include <QApplication>
#include <QCursor>
#include <QFont>
#include <QFrame>
#include <QGuiApplication>
#include <QLabel>
#include <QLinearGradient>
#include <QMouseEvent>
#include <QNetworkAccessManager>
#include <QPainter>
#include <QScrollArea>
#include <QScrollBar>
#include <QScreen>
#include <QStyle>
#include <QTimer>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <QWindow>

#include "../consts.hpp"
#include "../utils/LucideIcons.hpp"

class ImageViewerCanvas : public QScrollArea {
public:
  explicit ImageViewerCanvas(QWidget* parent = nullptr)
      : QScrollArea(parent), m_host(new QWidget) {
    setFrameShape(QFrame::NoFrame);
    setWidgetResizable(false);
    setAlignment(Qt::AlignCenter);
    setBackgroundRole(QPalette::NoRole);
    viewport()->setAutoFillBackground(false);
    viewport()->setStyleSheet("background: transparent;");
    m_host->setAttribute(Qt::WA_StyledBackground, true);
    m_host->setStyleSheet("background: transparent;");
    m_layout = new QVBoxLayout(m_host);
    m_layout->setContentsMargins(0, 0, 0, 0);
    m_layout->setSpacing(0);
    setWidget(m_host);
  }

  void setImage(QWidget* image, const QSize& imageSize = {}) {
    if (m_image == image) {
      return;
    }
    if (m_image) {
      m_layout->removeWidget(m_image);
      m_image->hide();
    }
    m_image = image;
    m_imageSize = imageSize;
    if (m_image) {
      m_image->setParent(m_host);
      m_image->setAttribute(Qt::WA_TransparentForMouseEvents);
      m_image->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
      m_layout->addWidget(m_image);
      m_image->show();
    }
    resizeHost();
  }

  void setImageSize(const QSize& imageSize) {
    m_imageSize = imageSize;
    resizeHost();
  }

  QWidget* takeImage(QWidget* parent) {
    if (!m_image) {
      return nullptr;
    }
    m_layout->removeWidget(m_image);
    m_image->hide();
    m_image->setParent(parent);
    QWidget* image = m_image;
    m_image = nullptr;
    return image;
  }

  void resetZoom() {
    m_zoom = 1.0;
    resizeHost();
    horizontalScrollBar()->setValue(0);
    verticalScrollBar()->setValue(0);
    viewport()->unsetCursor();
  }

protected:
  void resizeEvent(QResizeEvent* event) override {
    QScrollArea::resizeEvent(event);
    resizeHost();
  }

  bool viewportEvent(QEvent* event) override {
    if (event->type() == QEvent::Wheel) {
      auto* wheel = static_cast<QWheelEvent*>(event);
      if (wheel->angleDelta().y() != 0) {
        const qreal factor = wheel->angleDelta().y() > 0 ? 1.2 : 1.0 / 1.2;
        zoomAt(wheel->position().toPoint(), factor);
        wheel->accept();
        return true;
      }
    } else if (event->type() == QEvent::MouseButtonDblClick) {
      auto* mouse = static_cast<QMouseEvent*>(event);
      if (mouse->button() == Qt::LeftButton) {
        resetZoom();
        mouse->accept();
        return true;
      }
    } else if (event->type() == QEvent::MouseButtonPress) {
      auto* mouse = static_cast<QMouseEvent*>(event);
      if (mouse->button() == Qt::LeftButton && m_zoom > 1.0) {
        m_panning = true;
        m_lastPanPosition = mouse->position().toPoint();
        viewport()->setCursor(Qt::ClosedHandCursor);
        mouse->accept();
        return true;
      }
    } else if (event->type() == QEvent::MouseMove && m_panning) {
      auto* mouse = static_cast<QMouseEvent*>(event);
      const QPoint delta = mouse->position().toPoint() - m_lastPanPosition;
      m_lastPanPosition = mouse->position().toPoint();
      horizontalScrollBar()->setValue(horizontalScrollBar()->value() - delta.x());
      verticalScrollBar()->setValue(verticalScrollBar()->value() - delta.y());
      mouse->accept();
      return true;
    } else if (event->type() == QEvent::MouseButtonRelease && m_panning) {
      auto* mouse = static_cast<QMouseEvent*>(event);
      if (mouse->button() == Qt::LeftButton) {
        m_panning = false;
        viewport()->setCursor(m_zoom > 1.0 ? Qt::OpenHandCursor : Qt::ArrowCursor);
        mouse->accept();
        return true;
      }
    }
    return QScrollArea::viewportEvent(event);
  }

private:
  void resizeHost() {
    if (!m_host) {
      return;
    }
    QSize imageSize = viewport()->size();
    if (m_imageSize.isValid() && !m_imageSize.isEmpty()) {
      imageSize = m_imageSize.scaled(imageSize, Qt::KeepAspectRatio);
    }
    m_host->resize(qMax(1, qRound(imageSize.width() * m_zoom)),
                   qMax(1, qRound(imageSize.height() * m_zoom)));
    if (!m_panning) {
      viewport()->setCursor(m_zoom > 1.0 ? Qt::OpenHandCursor : Qt::ArrowCursor);
    }
  }

  void zoomAt(const QPoint& position, qreal factor) {
    const qreal newZoom = qBound<qreal>(1.0, m_zoom * factor, 8.0);
    if (qFuzzyCompare(newZoom, m_zoom)) {
      return;
    }

    const qreal imageX = (horizontalScrollBar()->value() + position.x()) / m_zoom;
    const qreal imageY = (verticalScrollBar()->value() + position.y()) / m_zoom;
    m_zoom = newZoom;
    resizeHost();
    horizontalScrollBar()->setValue(qRound(imageX * m_zoom - position.x()));
    verticalScrollBar()->setValue(qRound(imageY * m_zoom - position.y()));
  }

  QWidget* m_host = nullptr;
  QVBoxLayout* m_layout = nullptr;
  QWidget* m_image = nullptr;
  QSize m_imageSize;
  qreal m_zoom = 1.0;
  bool m_panning = false;
  QPoint m_lastPanPosition;
};

class ThumbnailTile : public QFrame {
public:
  explicit ThumbnailTile(std::function<void()> onClick, QWidget* parent = nullptr)
      : QFrame(parent), m_onClick(std::move(onClick)) {
    setFixedSize(72, 72);
    m_layout = new QVBoxLayout(this);
    m_layout->setContentsMargins(3, 3, 3, 3);
    m_layout->setSpacing(0);
  }

  void clearContents(QWidget* parkingArea) {
    while (QLayoutItem* item = m_layout->takeAt(0)) {
      if (QWidget* widget = item->widget()) {
        widget->hide();
        if (qobject_cast<ImageLoadingWidget*>(widget)) {
          widget->setParent(parkingArea);
        } else {
          delete widget;
        }
      }
      delete item;
    }
  }

  void showImageWidget(ImageLoadingWidget* image, QWidget* parkingArea) {
    clearContents(parkingArea);
    image->setParent(this);
    image->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_layout->addWidget(image);
    image->show();
  }

  void showPreview(const QPixmap& pixmap, QWidget* parkingArea) {
    clearContents(parkingArea);
    auto* preview = new QLabel(this);
    preview->setAlignment(Qt::AlignCenter);
    preview->setAttribute(Qt::WA_TransparentForMouseEvents);
    if (!pixmap.isNull()) {
      preview->setPixmap(pixmap.scaled(QSize(64, 64), Qt::KeepAspectRatio,
                                       Qt::SmoothTransformation));
    } else {
      preview->setText(QStringLiteral("..."));
      preview->setStyleSheet("color: white; background: transparent;");
    }
    m_layout->addWidget(preview);
  }

  void setSelected(bool selected) {
    setStyleSheet(selected
        ? "QFrame { background: rgba(255,255,255,35); border: 2px solid white; border-radius: 6px; }"
        : "QFrame { background: rgba(255,255,255,18); border: 2px solid transparent; border-radius: 6px; }"
          "QFrame:hover { background: rgba(255,255,255,35); border: 2px solid rgba(255,255,255,120); }");
  }

  void mouseReleaseEvent(QMouseEvent* event) override {
    if (event->button() == Qt::LeftButton && rect().contains(event->position().toPoint())) {
      m_onClick();
      event->accept();
      return;
    }
    QFrame::mouseReleaseEvent(event);
  }

private:
  QVBoxLayout* m_layout = nullptr;
  std::function<void()> m_onClick;
};

ImageViewer::ImageViewer(const QList<QUrl>& imageUrls, QWidget* parent)
#ifdef Q_OS_WIN
  : QDialog(parent, Qt::ExpandedClientAreaHint | Qt::NoTitleBarBackgroundHint)
#else
  : QDialog(parent, Qt::FramelessWindowHint)
#endif
    , m_networkManager(new QNetworkAccessManager(this)),
      m_imageUrls(imageUrls),
      m_parkingArea(new QWidget(this)) {
  setWindowTitle(tr("Image Viewer"));
  setMinimumSize(928, 620);
  qApp->installEventFilter(this);
  m_parkingArea->hide();

  auto* mainLayout = new QVBoxLayout(this);
  mainLayout->setContentsMargins(0, 0, 0, 0);
  mainLayout->setSpacing(0);

  auto* titleBar = new QWidget(this);
  titleBar->setProperty("imageViewerTitleBar", true);
  titleBar->installEventFilter(this);
  titleBar->setFixedHeight(TITLE_BAR_HEIGHT);
  titleBar->setStyleSheet("background: transparent;");
  m_titleLayout = new QHBoxLayout(titleBar);
  m_titleLayout->setContentsMargins(15, 0, 15, 0);

  auto* titleLabel = new QLabel(windowTitle(), titleBar);
  titleLabel->setFont(QFont("Quicksand", 11, QFont::ExtraBold));
  titleLabel->setStyleSheet("color: white; background: transparent;");
  titleLabel->setAttribute(Qt::WA_TransparentForMouseEvents);
  m_titleLayout->addWidget(titleLabel);
  connect(this, &QWidget::windowTitleChanged, titleLabel, &QLabel::setText);
  m_titleLayout->addStretch(1);

  m_maximizeButton = new QToolButton(titleBar);
  m_maximizeButton->setCursor(Qt::PointingHandCursor);
  m_maximizeButton->setFixedSize(28, 28);
  m_maximizeButton->setIconSize(QSize(16, 16));
  m_maximizeButton->setAutoRaise(true);
  m_maximizeButton->setStyleSheet(
      "QToolButton { background: transparent; border: none; }"
      "QToolButton:hover { background: rgba(255, 255, 255, 35); border-radius: 4px; }");
  connect(m_maximizeButton, &QToolButton::clicked, this, [this]() {
    if (isMaximized()) {
      showNormal();
    } else {
      showMaximized();
    }
  });
  m_titleLayout->addWidget(m_maximizeButton);
  updateMaximizeButtonIcon();

  auto* closeButton = new QToolButton(titleBar);
  closeButton->setIcon(LucideIcons::x.pixmap({16, 16}, Qt::white));
  closeButton->setIconSize(QSize(16, 16));
  closeButton->setFixedSize(28, 28);
  closeButton->setCursor(Qt::PointingHandCursor);
  closeButton->setAutoRaise(true);
  closeButton->setStyleSheet(m_maximizeButton->styleSheet());
  connect(closeButton, &QToolButton::clicked, this, &QWidget::close);
  m_titleLayout->addWidget(closeButton);
#ifdef Q_OS_WIN
  closeButton->hide();
#endif
  mainLayout->addWidget(titleBar);

  m_canvas = new ImageViewerCanvas(this);
  mainLayout->addWidget(m_canvas, 1);

  m_thumbnailContainer = new QWidget(this);
  m_thumbnailContainer->setStyleSheet("background: transparent;");
  m_thumbnailLayout = new QHBoxLayout(m_thumbnailContainer);
  m_thumbnailLayout->setContentsMargins(10, 0, 10, 12);
  m_thumbnailLayout->setSpacing(8);
  m_thumbnailLayout->setAlignment(Qt::AlignHCenter);
  mainLayout->addWidget(m_thumbnailContainer);

  for (int i = 0; i < MAX_VISIBLE_THUMBNAILS; ++i) {
    auto* tile = new ThumbnailTile([this, i]() {
      if (i < m_thumbnailTiles.size()) {
        auto* currentTile = m_thumbnailTiles[i];
        const int index = currentTile->property("imageIndex").toInt();
        QTimer::singleShot(0, this, [this, index]() { setCurrentIndex(index); });
      }
    }, m_thumbnailContainer);
    tile->hide();
    m_thumbnailTiles.append(tile);
    m_thumbnailLayout->addWidget(tile);
  }

  for (int i = 0; i < m_imageUrls.size(); ++i) {
    auto* image = new ImageLoadingWidget(m_imageUrls[i], m_networkManager, m_parkingArea);
    image->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_images.append(image);
    m_loadedPixmaps.append(QPixmap());
    connect(image, &ImageLoadingWidget::imageLoaded, this,
            [this, i](const QPixmap& pixmap) {
      m_loadedPixmaps[i] = pixmap;
      if (i == m_currentIndex) {
        m_canvas->setImageSize(pixmap.size());
        updateCurrentThumbnail(pixmap);
      }
    });
  }

  if (m_images.isEmpty()) {
    auto* emptyLabel = new QLabel(tr("No images to display"));
    emptyLabel->setAlignment(Qt::AlignCenter);
    emptyLabel->setStyleSheet("color: white; background: transparent;");
    m_canvas->setImage(emptyLabel);
    m_thumbnailContainer->hide();
  } else {
    setCurrentIndex(0);
  }
}

void ImageViewer::paintEvent(QPaintEvent* /*event*/) {
  QPainter painter(this);
  QLinearGradient gradient(0, 0, 0, height());
  gradient.setColorAt(0, c_secondaryDarkColor);
  gradient.setColorAt(1, c_primaryDarkColor);
  painter.fillRect(rect(), gradient);

  painter.setBrush(Qt::white);
  painter.setPen(Qt::NoPen);

  constexpr int dotSize = 7;
  const qreal fadeHeight = height() * 0.95;
  int line = 1;
  for (qreal y = 0; y < fadeHeight; y += dotSize * 2) {
    painter.setOpacity(0.2 * (1.0 - y / fadeHeight));
    for (qreal x = dotSize / 2.0 + ((line % 2 == 0) ? dotSize : 0);
         x < width(); x += dotSize * 2.5) {
      painter.drawEllipse(QPointF(x, y), dotSize / 2.0, dotSize / 2.0);
    }
    ++line;
  }
}

void ImageViewer::showEvent(QShowEvent* event) {
  QDialog::showEvent(event);
#ifdef Q_OS_WIN
  if (QWindow* handle = windowHandle()) {
    const auto updateTitleBarMargins = [this](const QMargins& safeAreaMargins) {
      m_titleLayout->setContentsMargins(15 + safeAreaMargins.left(), 0,
                                        15 + safeAreaMargins.right(), 0);
    };
    updateTitleBarMargins(handle->safeAreaMargins());
    if (!m_safeAreaMarginsConnected) {
      connect(handle, &QWindow::safeAreaMarginsChanged, this, updateTitleBarMargins);
      m_safeAreaMarginsConnected = true;
    }
  }
#endif
  if (!isMaximized()) {
    centerOnParentOrScreen();
  }
}

void ImageViewer::changeEvent(QEvent* event) {
  QDialog::changeEvent(event);
  if (event->type() == QEvent::WindowStateChange) {
    updateMaximizeButtonIcon();
  }
}

bool ImageViewer::eventFilter(QObject* watched, QEvent* event) {
  auto* widget = qobject_cast<QWidget*>(watched);
  if (!widget || (widget != this && !isAncestorOf(widget)) || !windowHandle()) {
    return QDialog::eventFilter(watched, event);
  }

  if (event->type() == QEvent::MouseButtonPress ||
      event->type() == QEvent::MouseMove) {
    auto* mouseEvent = static_cast<QMouseEvent*>(event);
    const QPoint position = mapFromGlobal(mouseEvent->globalPosition().toPoint());
    constexpr int resizeMargin = 8;

    if (event->type() == QEvent::MouseButtonPress) {
      if (mouseEvent->button() == Qt::LeftButton && !isMaximized()) {
        Qt::Edges edges;
        if (position.x() <= resizeMargin) edges |= Qt::LeftEdge;
        else if (position.x() >= width() - resizeMargin) edges |= Qt::RightEdge;
        if (position.y() <= resizeMargin) edges |= Qt::TopEdge;
        else if (position.y() >= height() - resizeMargin) edges |= Qt::BottomEdge;
        if (edges != Qt::Edges{}) {
          windowHandle()->startSystemResize(edges);
          return true;
        }
      }
      if (mouseEvent->button() == Qt::LeftButton &&
          watched->property("imageViewerTitleBar").toBool()) {
        windowHandle()->startSystemMove();
        return true;
      }
    } else if (!isMaximized()) {
      const bool left = position.x() <= resizeMargin;
      const bool right = !left && position.x() >= width() - resizeMargin;
      const bool top = position.y() <= resizeMargin;
      const bool bottom = !top && position.y() >= height() - resizeMargin;
      if (left || right || top || bottom) {
        QCursor cursor;
        if ((left && top) || (right && bottom)) cursor = Qt::SizeFDiagCursor;
        else if ((left && bottom) || (right && top)) cursor = Qt::SizeBDiagCursor;
        else if (left || right) cursor = Qt::SizeHorCursor;
        else cursor = Qt::SizeVerCursor;
        windowHandle()->setCursor(cursor);
        return true;
      }
    }
    windowHandle()->unsetCursor();
  }

  return QDialog::eventFilter(watched, event);
}

void ImageViewer::centerOnParentOrScreen() {
  QWidget* parent = parentWidget();
  if (parent && parent->isVisible() && !parent->isMinimized()) {
    const QRect parentRect(parent->mapToGlobal(QPoint(0, 0)), parent->size());
    move(QStyle::alignedRect(layoutDirection(), Qt::AlignCenter, size(),
                             parentRect).topLeft());
    return;
  }

  QScreen* screen = parent ? parent->screen() : nullptr;
  if (!screen) {
    screen = QGuiApplication::primaryScreen();
  }
  if (screen) {
    move(QStyle::alignedRect(layoutDirection(), Qt::AlignCenter, size(),
                             screen->availableGeometry()).topLeft());
  }
}

void ImageViewer::updateMaximizeButtonIcon() {
  const LucideIcon& icon = isMaximized() ? LucideIcons::minimize : LucideIcons::maximize;
  m_maximizeButton->setIcon(icon.pixmap({16, 16}, Qt::white));
  m_maximizeButton->setToolTip(isMaximized() ? tr("Restore") : tr("Maximize"));
}

void ImageViewer::setCurrentIndex(int index) {
  if (index < 0 || index >= m_images.size() || index == m_currentIndex) {
    return;
  }

  m_canvas->takeImage(m_parkingArea);
  for (auto* tile : m_thumbnailTiles) {
    tile->clearContents(m_parkingArea);
  }

  m_currentIndex = index;
  m_canvas->resetZoom();
  m_canvas->setImage(m_images[index], m_loadedPixmaps[index].size());
  rebuildNavigation();
}

void ImageViewer::rebuildNavigation() {
  const int count = m_images.size();
  const int visibleCount = qMin(MAX_VISIBLE_THUMBNAILS, count);
  const int start = qBound(0, m_currentIndex - MAX_VISIBLE_THUMBNAILS / 2,
                           qMax(0, count - MAX_VISIBLE_THUMBNAILS));

  for (int slot = 0; slot < MAX_VISIBLE_THUMBNAILS; ++slot) {
    auto* tile = m_thumbnailTiles[slot];
    if (slot >= visibleCount) {
      tile->clearContents(m_parkingArea);
      tile->hide();
      tile->setProperty("imageIndex", -1);
      continue;
    }

    const int index = start + slot;
    tile->setProperty("imageIndex", index);
    tile->setToolTip(m_imageUrls[index].fileName().isEmpty()
                         ? m_imageUrls[index].toString()
                         : m_imageUrls[index].fileName());
    tile->setSelected(index == m_currentIndex);
    if (index == m_currentIndex) {
      tile->showPreview(m_loadedPixmaps[index], m_parkingArea);
    } else {
      tile->showImageWidget(m_images[index], m_parkingArea);
    }
    tile->show();
  }
}

void ImageViewer::updateCurrentThumbnail(const QPixmap& pixmap) {
  const int count = m_images.size();
  const int start = qBound(0, m_currentIndex - MAX_VISIBLE_THUMBNAILS / 2,
                           qMax(0, count - MAX_VISIBLE_THUMBNAILS));
  const int slot = m_currentIndex - start;
  if (slot >= 0 && slot < m_thumbnailTiles.size()) {
    m_thumbnailTiles[slot]->showPreview(pixmap, m_parkingArea);
  }
}
