#include "ImageViewer.hpp"

#include <QApplication>
#include <QCursor>
#include <QFont>
#include <QGuiApplication>
#include <QLabel>
#include <QLinearGradient>
#include <QMouseEvent>
#include <QPainter>
#include <QScreen>
#include <QStyle>
#include <QVBoxLayout>
#include <QWindow>

#include "../consts.hpp"
#include "../utils/LucideIcons.hpp"

ImageViewer::ImageViewer(QWidget* content, QWidget* parent)
#ifdef Q_OS_WIN
  : QDialog(parent, Qt::ExpandedClientAreaHint | Qt::NoTitleBarBackgroundHint)
#else
  : QDialog(parent, Qt::FramelessWindowHint)
#endif
{
  setWindowTitle(content->windowTitle());
  setMinimumSize(450, 120);
  qApp->installEventFilter(this);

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
  content->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
  mainLayout->addWidget(content);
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
    painter.setOpacity(0.45 * (1.0 - y / fadeHeight));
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
