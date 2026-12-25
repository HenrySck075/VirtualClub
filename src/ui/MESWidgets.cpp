#include "MESWidgets.hpp"
#include <QFont>
#include <QFontMetrics>
#include <QApplication>
#include <QPainterPath>
#include <QCheckBox>
#include <QWidget>
#include <QStyleOptionButton>
#include <QGraphicsEffect>
#include <QGraphicsDropShadowEffect>
#include <QTimer>
#include <QWindow>
#include <QGuiApplication>
#include <QScreen>
#include <QStyle>
#ifdef Q_OS_WIN
#include "Win32WindowFrame.hpp"
#endif

#include "../utils/EventFilters.hpp"
#include "consts.hpp"
#include "utils/LucideIcons.hpp"
#include "utils/utils.hpp"

void setupDesignStylesheet() {
  qApp->setStyleSheet(QString(R"(
QLabel, ElidedLabel {
  font-family: Quicksand, Segoe UI;
  color: %1;
}

QLineEdit {
  border: 0px;
  border-bottom: 2px solid %2;
  font-family: Quicksand, Segoe UI;
  padding: 4px;
}
QLineEdit[readOnly="true"] {
  border-bottom-color: %5;
}
QLineEdit:disabled {
  border-bottom-color: %5;
  color: #999999;
}

QScrollBar {
  background-color: transparent;
}
QScrollBar:vertical {
  width: 14px;
  margin: 4px 7px 4px 0px;
}
QScrollBar:horizontal {
  height: 14px;
  margin: 0px 4px 7px 4px;
}
QScrollBar::handle {
  background-color: %1;
}
QScrollBar::add-line, QScrollBar::sub-line {
  width: 0px;
  height: 0px;
}

QComboBox {
  background-color: transparent;
  border: 2px solid %1;
  border-radius: 4px;
  color: %2;
  padding: 4px 8px;
}
QComboBox:disabled {
  border-color: %5;
  color: %5;
}

QComboBox QAbstractItemView {
  border: 2px solid %1;
  border-radius: 4px;
  selection-background-color: %2;
  selection-color: %5;
}

QProgressBar {
  border: 2px solid %1;
  border-radius: 14px;
  text-align: center;
  height: 24px;
  color: transparent;
  background-color: transparent;
}
QProgressBar::chunk {
  background-color: %2;
  border-radius: 8px;
  margin: 4px;
}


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


QCheckBox {
  font-family: Quicksand, Segoe UI;
  color: %1;
}

)").arg(
  c_primaryColor.name(), c_secondaryColor.name(), 
  c_primaryLightColor.name(), c_secondaryLightColor.name(),
  c_disabledColor.name()
));
}

// ==========================================
// Button Implementation
// ==========================================
Button::Button(const QString& text, QWidget* parent)
  : QPushButton(text, parent),
    m_primaryColor(c_primaryColor),
    m_secondaryColor(c_secondaryColor), // Adjust target hover color here
    m_currentColor(m_primaryColor)
{
  QFont font("Quicksand", 11, QFont::Bold);
  setFont(font);
  setCursor(Qt::PointingHandCursor);

  // Setup hover animation
  m_colorAnimation.setDuration(250); // 0.25s duration
  connect(&m_colorAnimation, &QVariantAnimation::valueChanged, this, [this](const QVariant& value) {
    setTextColor(value.value<QColor>());
  });

  setSizePolicy(QSizePolicy::Minimum, QSizePolicy::Fixed);
  setFixedHeight(32);
}

Button::Button(const QIcon& icon, QWidget* parent) : Button("", parent) {
  setIcon(icon);
}

Button::Button(const LucideIcon& icon, QWidget* parent) : Button("", parent) {
  m_lucideIcon = icon;
  setIcon(icon.icon());
}

Button::Button(const QString& text, const QIcon& icon, QWidget* parent) : Button(text, parent) {
  setIcon(icon);
}

Button::Button(const QString& text, const LucideIcon& icon, QWidget* parent) : Button(text, parent) {
  m_lucideIcon = icon;
  setIcon(icon.icon());
}

void Button::setTextColor(const QColor& color) {
  if (m_currentColor != color) {
    m_currentColor = color;
    update(); // Trigger re-paint with updated color
  }
}

void Button::startColorTransition(const QColor& start, const QColor& end) {
  m_colorAnimation.stop();
  m_colorAnimation.setStartValue(start);
  m_colorAnimation.setEndValue(end);
  m_colorAnimation.start();
}

void Button::enterEvent(QEnterEvent* event) {
  QPushButton::enterEvent(event);
  if (!isEnabled()) return;
  startColorTransition(m_currentColor, m_secondaryColor);
}

void Button::leaveEvent(QEvent* event) {
  QPushButton::leaveEvent(event);
  if (!isEnabled()) return;
  startColorTransition(m_currentColor, m_primaryColor);
}

void Button::paintEvent(QPaintEvent* event) {
    Q_UNUSED(event);
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);

    QStyleOptionButton opt;
    opt.initFrom(this);

    // 1. Draw Background
    QColor bgColor = QColorConstants::Transparent;
    if (isEnabled()) {
        if (isDown()) {
            bgColor = QColor("#ffe0f0");
        } else if (false && underMouse()) {
            bgColor = QColor("#fff2f8");
        }
    }

    QRectF rectBounds = rect().adjusted(1, 1, -1, -1);
    QPainterPath path;
    path.addRoundedRect(rectBounds, 4, 4);

    painter.fillPath(path, bgColor);

    // 2. Draw Border
    QPen borderPen(isEnabled() ? m_primaryColor : c_disabledColor, 1.5);
    painter.setPen(borderPen);
    painter.drawPath(path);

    // 3. Define Internal Padding Margins
    int paddingX = 16;
    int paddingY = 4;
    QRect paddedRect = rect().adjusted(paddingX, paddingY, -paddingX, -paddingY);

    // 4. Measure Dimensions
    painter.setFont(font());
    QColor contentColor = isEnabled() ? m_currentColor : c_disabledColor;
    painter.setPen(contentColor);

    QIcon btnIcon = icon();
    QSize icSize = iconSize();
    int spacing = (btnIcon.isNull() || text().isEmpty()) ? 0 : 6;

    QFontMetrics fm(font());
    int textWidth = text().isEmpty() ? 0 : fm.horizontalAdvance(text());
    int actualIconWidth = btnIcon.isNull() ? 0 : icSize.width();

    int totalContentWidth = actualIconWidth + spacing + textWidth;

    // Calculate centering starting point inside padded area
    int startX = paddedRect.center().x() - (totalContentWidth / 2);

    // 5. Draw Icon (if present)
    if (!btnIcon.isNull()) {
        int iconY = paddedRect.center().y() - (icSize.height() / 2);
        QRect iconRect(startX, iconY, icSize.width(), icSize.height());

        QIcon::Mode iconMode = isEnabled() ? (isDown() ? QIcon::Active : QIcon::Normal) 
                                           : QIcon::Disabled;
        QIcon::State iconState = isChecked() ? QIcon::On : QIcon::Off;

        QColor targetIconColor = isEnabled() ? c_secondaryColor : c_disabledColor;
        QPixmap px = m_lucideIcon
            ? m_lucideIcon->pixmap(icSize, targetIconColor)
            : btnIcon.pixmap(icSize, painter.device()->devicePixelRatio(), iconMode, iconState);
        if (!m_lucideIcon) {
            QPainter pxPainter(&px);
            pxPainter.setCompositionMode(QPainter::CompositionMode_SourceIn);
            pxPainter.fillRect(px.rect(), targetIconColor);
        }

        painter.drawPixmap(iconRect, px);
        startX += icSize.width() + spacing;
    }

    // 6. Draw Text
    if (!text().isEmpty()) {
        int textY = paddedRect.center().y() - (fm.height() / 2);
        QRect textRect(startX, textY, textWidth, fm.height());
        
        painter.drawText(textRect, Qt::AlignVCenter | Qt::AlignLeft, text());
    }
}

QSize Button::sizeHint() const {
    QFontMetrics fm(font());
    int textWidth = text().isEmpty() ? 0 : fm.horizontalAdvance(text());
    
    // Measure Icon + Spacing
    int iconWidth = 0;
    if (!icon().isNull()) {
        iconWidth = iconSize().width() + (text().isEmpty() ? 0 : 6); // 6px spacing
    }

    int paddingX = 16; // Left and Right padding (16px * 2 = 32px total)
    int paddingY = 8;  // Top and Bottom padding

    int contentWidth = iconWidth + textWidth;
    int calculatedWidth = contentWidth + (paddingX * 2);
    int calculatedHeight = qMax(iconSize().height(), fm.height()) + (paddingY * 2);

    int finalWidth = qMax(calculatedWidth, 120);
    int finalHeight = qMax(calculatedHeight, 32);

    return QSize(finalWidth, finalHeight);
}

ChipButton::ChipButton(const QString& text, QWidget* parent)
  : QPushButton(text, parent) {
  setCheckable(true);
  setFont(QFont("Quicksand", 11, QFont::Bold));
  setCursor(Qt::PointingHandCursor);
  setAttribute(Qt::WA_Hover, true);
  setIconSize(QSize(16, 16));
  setSizePolicy(QSizePolicy::Minimum, QSizePolicy::Fixed);
  setFixedHeight(32);
  connect(this, &QPushButton::toggled, this, [this] {
    updateGeometry();
    update();
  });
}

ChipButton::ChipButton(const QString& text, const LucideIcon& offIcon, const LucideIcon& onIcon,
                       QWidget* parent)
  : ChipButton(text, parent) {
  setOffIcon(offIcon);
  setOnIcon(onIcon);

  QFont f = font();
  f.setPointSize(12);
  setFont(f);
}

void ChipButton::setOffIcon(std::optional<LucideIcon> icon) {
  m_offLucideIcon = std::move(icon);
  updateGeometry();
  update();
}

void ChipButton::setOnIcon(std::optional<LucideIcon> icon) {
  m_onLucideIcon = std::move(icon);
  updateGeometry();
  update();
}

void ChipButton::enterEvent(QEnterEvent* event) {
  QPushButton::enterEvent(event);
  update();
}

void ChipButton::leaveEvent(QEvent* event) {
  QPushButton::leaveEvent(event);
  update();
}

void ChipButton::paintEvent(QPaintEvent* event) {
  Q_UNUSED(event);
  QPainter painter(this);
  painter.setRenderHint(QPainter::Antialiasing);

  const bool hovered = isEnabled() && underMouse();
  const bool checked = isChecked();
  const QRectF bounds = rect().adjusted(1, 1, -1, -1);
  QPainterPath path;
  path.addRoundedRect(bounds, bounds.height() / 2, bounds.height() / 2);

  if (isEnabled() && (checked || hovered)) {
    QLinearGradient gradient(bounds.topLeft(), bounds.topRight());
    if (checked) {
      gradient.setColorAt(0, c_secondaryColor);
      gradient.setColorAt(1, c_primaryColor);
    } else if (hovered) {
      gradient.setColorAt(0, c_secondaryLightColor);
      gradient.setColorAt(1, c_primaryLightColor);
    }
    painter.fillPath(path, gradient);
  } else if (!isEnabled() && checked) {
    painter.fillPath(path, c_disabledColor.lighter(175));
  }

  if (!checked) {
    painter.setPen(QPen(isEnabled() ? c_primaryColor : c_disabledColor, 1.5));
    painter.setBrush(Qt::NoBrush);
    painter.drawPath(path);
  }

  const QColor contentColor = !isEnabled()
      ? c_disabledColor
      : (checked ? Qt::white : c_primaryColor);
  painter.setPen(contentColor);
  painter.setFont(font());

  const auto& currentLucideIcon = checked ? m_onLucideIcon : m_offLucideIcon;
  const int iconWidth = currentLucideIcon ? iconSize().width() : 0;
  const int spacing = iconWidth > 0 && !text().isEmpty() ? 6 : 0;
  const QFontMetrics metrics(font());
  const int textWidth = text().isEmpty() ? 0 : metrics.horizontalAdvance(text());
  const int contentWidth = iconWidth + spacing + textWidth;
  const int startX = (width() - contentWidth) / 2;
  const int centerY = height() / 2;

  if (iconWidth > 0) {
    const QRect iconRect(startX, centerY - iconSize().height() / 2,
                         iconSize().width(), iconSize().height());
    const QPixmap pixmap = currentLucideIcon->pixmap(iconSize(), contentColor);
    painter.drawPixmap(iconRect, pixmap);
  }

  if (!text().isEmpty()) {
    const QRect textRect(startX + iconWidth + spacing,
                         centerY - metrics.height() / 2,
                         textWidth, metrics.height());
    painter.drawText(textRect, Qt::AlignVCenter | Qt::AlignLeft, text());
  }
}

QSize ChipButton::sizeHint() const {
  const QFontMetrics metrics(font());
  const int iconWidth = (isChecked() ? m_onLucideIcon : m_offLucideIcon)
      ? iconSize().width()
      : 0;
  const int spacing = iconWidth > 0 && !text().isEmpty() ? 6 : 0;
  const int contentWidth = iconWidth + spacing + metrics.horizontalAdvance(text());
  const int contentHeight = qMax(iconSize().height(), metrics.height());
  return QSize(qMax(contentWidth + 24, 32), qMax(contentHeight + 12, 32));
}

// ==========================================
// OverlayWidget Implementation (Backdrop Tint)
// ==========================================
OverlayWidget::OverlayWidget(QWidget* parent) : QWidget(parent) {
  if (parent) {
    setGeometry(parent->rect());

    ChildResizerFilter* filter = new ChildResizerFilter(this, parent);
    parent->installEventFilter(filter);
  }
}

void OverlayWidget::paintEvent(QPaintEvent*) {
  QPainter painter(this);
  // Dark semi-transparent overlay to tint background
  painter.fillRect(rect(), QColor(0, 0, 0, 110)); 
}

void OverlayWidget::mousePressEvent(QMouseEvent* event) {
  event->accept();
}

void OverlayWidget::mouseReleaseEvent(QMouseEvent* event) {
  if (event->button() == Qt::LeftButton) {
    emit clicked();
  }
  event->accept();
}

// ==========================================
// Dialog Implementation
// ==========================================
Dialog::Dialog(QWidget* content,
              QWidget* parent,
              Options options)
#ifdef Q_OS_WIN
  : QDialog(parent, Qt::Dialog | Qt::CustomizeWindowHint | Qt::WindowTitleHint),
#else
  : QDialog(parent, Qt::FramelessWindowHint),
#endif
    m_noBlock(options.noBlock),
    m_openSfx(this)
{
  const QString title = options.title.value_or(content->windowTitle());
  if (parent && !m_noBlock) {
    m_overlay = new OverlayWidget(parent);
    m_overlay->show();
    connect(m_overlay, &OverlayWidget::clicked, this, &Dialog::close);
  }

  setWindowTitle(title);

  setAttribute(Qt::WA_TranslucentBackground, m_noBlock);
  if (m_noBlock) {
    auto* shadow = new QGraphicsDropShadowEffect(this);
    shadow->setBlurRadius(24);
    shadow->setOffset(0, 4);
    shadow->setColor(QColor(0, 0, 0, 90));
    setGraphicsEffect(shadow);
  }
  setMinimumSize(450, 120);
  qApp->installEventFilter(this);

  if (auto dlgContent = qobject_cast<DialogContent*>(content)) {
    m_content = dlgContent;
    m_allowClosing = dlgContent->m_allowClosing;
    connect(dlgContent, &QWidget::windowTitleChanged,
            this, &QWidget::setWindowTitle);
  }

  // Root layout
  QVBoxLayout* mainLayout = new QVBoxLayout(this);
  mainLayout->setContentsMargins(0, 0, 0, BOTTOM_BAR_HEIGHT);
  mainLayout->setSpacing(0);
  mainLayout->setAlignment(Qt::AlignTop);

  // 1. Title Bar
  QWidget* titleBar = new QWidget(this);
  titleBar->setProperty("dialogTitleBar", true);
  titleBar->installEventFilter(this);
  titleBar->setFixedHeight(TITLE_BAR_HEIGHT);
  titleBar->setStyleSheet("background: white;");
  m_titleLayout = new QHBoxLayout(titleBar);
  m_titleLayout->setContentsMargins(15, 0, 15, 0);

  QLabel* titleLabel = new QLabel(title, titleBar);
  titleLabel->setFont(QFont("Quicksand", 11, QFont::ExtraBold));
  titleLabel->setStyleSheet("color: rgb(137, 35, 137); background: transparent;");
  m_titleLayout->addWidget(titleLabel);
  connect(this, &QWidget::windowTitleChanged, titleLabel, &QLabel::setText);

  m_titleLayout->addStretch(1);

  m_closeButton = new QLabel(titleBar);
  m_closeButton->setPixmap(LucideIcons::x.pixmap({16, 16}, c_primaryColor));
  m_closeButton->setCursor(Qt::PointingHandCursor);
  auto* eventFilter = new ClickEventFilter(m_closeButton);
  connect(eventFilter, &ClickEventFilter::clicked, this, [this](QWidget*) {
      this->close();
  });
  m_closeButton->installEventFilter(eventFilter);
  m_titleLayout->addWidget(m_closeButton);
  m_closeButton->setVisible(m_allowClosing);

  mainLayout->addWidget(titleBar);

  content->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
  mainLayout->addWidget(content);

  m_openSfx.setSource(QUrl(options.openSfx));

  if (options.enterEffect) {
    m_enterEffectProgress = 0.0;
    auto *effect = new QGraphicsOpacityEffect(content);
    content->setGraphicsEffect(effect);
    effect->setOpacity(0);

    auto *anim = new QVariantAnimation(this);
    anim->setDuration(400);
    anim->setKeyValueAt(0, 0.0);
    anim->setKeyValueAt(0.6, 0.0);
    anim->setKeyValueAt(1.0, 1.0);
    //anim->setEasingCurve(QEasingCurve::OutCubic);

    // Receive calculated values directly in a C++ lambda
    connect(anim, &QVariantAnimation::valueChanged, this, [this, effect](const QVariant &value) {
      m_enterEffectProgress = value.toFloat();
      effect->setOpacity(m_enterEffectProgress);
      
      update(); 
    });

    m_closeAnimation = new QVariantAnimation(this);
    m_closeAnimation->setDuration(150);
    m_closeAnimation->setKeyValueAt(0, 1.0);
    m_closeAnimation->setKeyValueAt(1.0, 0.0);

    
    connect(m_closeAnimation, &QVariantAnimation::valueChanged, this, [anim](const QVariant &value) {
      emit anim->valueChanged(value);
    });
    connect(m_closeAnimation, &QVariantAnimation::finished, this, [this]() {
      m_readyToClose = true;
      this->close();
    });

    // Auto-delete when finished
    //connect(anim, &QVariantAnimation::finished, anim, &QObject::deleteLater);

    anim->start();
  }
}

bool Dialog::eventFilter(QObject* watched, QEvent* event) {
  if (!m_noBlock && watched == parentWidget() &&
      (event->type() == QEvent::Move || event->type() == QEvent::Resize)) {
    centerOnParentOrScreen();
  }

  if (event->type() == QEvent::MouseButtonPress) {
    auto* mouseEvent = static_cast<QMouseEvent*>(event);
    if (mouseEvent->button() == Qt::LeftButton) {
      auto* widget = qobject_cast<QWidget*>(watched);
      bool canResize = m_noBlock;
#ifdef Q_OS_WIN
      canResize = canResize || minimumSize() != maximumSize();
#endif
      if (canResize && widget && (widget == this || isAncestorOf(widget)) &&
          windowHandle()) {
        constexpr int resizeMargin = 8;
        const QPoint position = mapFromGlobal(mouseEvent->globalPosition().toPoint());
        Qt::Edges edges;

        if (position.x() <= resizeMargin) {
          edges |= Qt::LeftEdge;
        } else if (position.x() >= width() - resizeMargin) {
          edges |= Qt::RightEdge;
        }
        if (position.y() <= resizeMargin) {
          edges |= Qt::TopEdge;
        } else if (position.y() >= height() - resizeMargin) {
          edges |= Qt::BottomEdge;
        }

        if (edges != Qt::Edges{}) {
          windowHandle()->startSystemResize(edges);
          return true;
        }
      }

      if (!watched->property("dialogTitleBar").toBool()) {
        return false;
      }

      bool canMove = m_noBlock;
#ifdef Q_OS_WIN
      canMove = true;
#endif
      if (canMove && windowHandle()) {
        windowHandle()->startSystemMove();
        return true;
      }
    }
  } else if (event->type() == QEvent::MouseMove) {
    auto* mouseEvent = static_cast<QMouseEvent*>(event);
    auto* widget = qobject_cast<QWidget*>(watched);
    if (widget && (widget == this || isAncestorOf(widget)) && windowHandle()) {
      bool canResize = m_noBlock;
#ifdef Q_OS_WIN
      canResize = canResize || minimumSize() != maximumSize();
#endif
      if (!canResize || isMaximized()) {
        windowHandle()->unsetCursor();
        return false;
      }

      constexpr int resizeMargin = 8;
      const QPoint position = mapFromGlobal(mouseEvent->globalPosition().toPoint());

      bool left = position.x() <= resizeMargin;
      bool right = !left && position.x() >= width() - resizeMargin;
      bool top = position.y() <= resizeMargin;
      bool bottom = !top && position.y() >= height() - resizeMargin;

      if (left || right || top || bottom) {
        QCursor cur;
        if ((left && top) || (right && bottom)) cur = Qt::SizeFDiagCursor;
        else if ((left && bottom) || (right && top)) cur = Qt::SizeBDiagCursor;
        else if (left || right) cur = Qt::SizeHorCursor;
        else if (top || bottom) cur = Qt::SizeVerCursor;
        windowHandle()->setCursor(cur);
        return true;
      } else {
        windowHandle()->unsetCursor();
        return false;
      }
    }
  }
  return QDialog::eventFilter(watched, event);
}

#ifdef Q_OS_WIN
bool Dialog::nativeEvent(const QByteArray& eventType, void* message, qintptr* result) {
  if (Win32WindowFrame::handleNativeEvent(message, result)) {
    return true;
  }
  return QDialog::nativeEvent(eventType, message, result);
}
#endif

inline QColor editColor(QColor base, float a) {
  base.setAlphaF(a);

  return base;
}

void Dialog::closeEvent(QCloseEvent* event) {
  if (!allowClosing()) {
    event->ignore();
    return;
  }
  if (!m_readyToClose) {
    if (m_closeAnimation != nullptr && m_closeAnimation->currentValue()!=1.0) return;
    //close();
    emit closed();
    if (m_closeAnimation != nullptr) {
      event->ignore();
      m_closeAnimation->start();
    } else {
      m_readyToClose = true;
    }
    if (m_overlay) {
      m_overlay->deleteLater();
      m_overlay = nullptr;
    }
  } else {}
}
void Dialog::hideEvent(QHideEvent* event) {
  if (!allowClosing()) {
    event->ignore();
    return;
  }
  if (!m_readyToClose) {
    if (m_closeAnimation != nullptr && m_closeAnimation->currentValue()!=1.0) return;
    //close();
    emit closed();
    if (m_closeAnimation != nullptr) {
      event->ignore();
      m_closeAnimation->start();
    } else {
      m_readyToClose = true;
    }
    if (m_overlay) {
      m_overlay->deleteLater();
      m_overlay = nullptr;
    }
  } else {}
}
void Dialog::paintEvent(QPaintEvent* /*event*/) {
  static const int titleBarHeight = TITLE_BAR_HEIGHT;
  QPainter painter(this);
  painter.setRenderHint(QPainter::Antialiasing);

  // initial fill with white
  if (m_enterEffectProgress < 1.0) {
    painter.fillRect(rect(), QColor("#ffffff"));
  }

  float alpha = m_enterEffectProgress;

  // Main background vertical gradient
  QLinearGradient bgGradient(0, titleBarHeight, 0, height()-titleBarHeight-BOTTOM_BAR_HEIGHT);
  bgGradient.setColorAt(0, editColor(c_bgGradientColorTop,alpha));
  bgGradient.setColorAt(1, editColor(c_bgGradientColorBottom,alpha));
  painter.fillRect(QRect{0,titleBarHeight,width(),height()-BOTTOM_BAR_HEIGHT-titleBarHeight}, bgGradient);

  // Pink bottom bar horizontal gradient
  QLinearGradient bottomGradient(0, 0, width(), 0);
  bottomGradient.setColorAt(0, editColor({"#f28bc1"},alpha));
  bottomGradient.setColorAt(1, editColor({"#f38ac3"},alpha));

  painter.setBrush(bottomGradient);
  painter.setPen(Qt::NoPen);

  int rectHeight = BOTTOM_BAR_HEIGHT;
  int rectY = height() - rectHeight;
  painter.drawRect(0, rectY, width(), rectHeight);
}

void Dialog::showEvent(QShowEvent* event) {
  QDialog::showEvent(event);
  if (!m_noBlock) centerOnParentOrScreen();
  m_openSfx.play();
}

void Dialog::centerOnParentOrScreen() {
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

void Dialog::close() {
  
  QDialog::close();
}

void Dialog::accept() {
  if (allowClosing()) {
    QDialog::accept();
    emit closed();
  }
}

void Dialog::reject() {
  if (allowClosing()) {
    QDialog::reject();
    emit closed();
  }
}

bool Dialog::allowClosing() const {
  return m_allowClosing;
}

void Dialog::setAllowClosing(bool allowClosing) {
  m_allowClosing = allowClosing;
#ifndef Q_OS_WIN
  if (m_closeButton) {
    m_closeButton->setVisible(allowClosing);
  }
#endif
}

void Dialog::setCloseButtonVisible(bool visible) {
  if (m_closeButton) {
    m_closeButton->setVisible(visible);
  }
}

QFuture<bool> Dialog::showActionDialog(QWidget* parent,
                              const QString& title, 
                              const QString& message, 
                              const QString& detailText, 
                              DialogType type,
                              bool danger) 
{
    auto* content = new QWidget();

    // 2. Central Content Area
    QVBoxLayout* contentLayout = new QVBoxLayout(content);
    contentLayout->setContentsMargins(25, 20, 25, 15);
    contentLayout->setAlignment(Qt::AlignCenter);

    QLabel* msgLabel = new QLabel(message);
    msgLabel->setFont(QFont("Quicksand", 12, QFont::Bold));
    msgLabel->setAlignment(Qt::AlignCenter);
    msgLabel->setWordWrap(true);
    contentLayout->addWidget(msgLabel);

    if (!detailText.isEmpty()) {
        contentLayout->addSpacing(8);
        QLabel* detailLabel = new QLabel(detailText);
        detailLabel->setFont(QFont("Quicksand", 11, QFont::Normal));
        detailLabel->setAlignment(Qt::AlignCenter);
        detailLabel->setWordWrap(true);
        contentLayout->addWidget(detailLabel);
    }

    contentLayout->addStretch();

    // 3. Action Buttons
    QHBoxLayout* buttonLayout = new QHBoxLayout();
    buttonLayout->setSpacing(25);
    buttonLayout->setAlignment(Qt::AlignCenter);


    contentLayout->addLayout(buttonLayout);

    Options options;
    options.title = title;
    options.openSfx = danger ? "qrc:/audio/dialog_danger_open.wav"
                             : "qrc:/audio/dialog_open.wav";
    options.enterEffect = false;
    auto* dlg = new Dialog(content, parent, options);
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    auto promise = std::make_shared<QPromise<bool>>();
    promise->start();
    const auto future = promise->future();
    auto completed = std::make_shared<bool>(false);
    auto complete = [promise, completed](bool accepted) {
        if (*completed) return;
        *completed = true;
        promise->addResult(accepted);
        promise->finish();
    };
    connect(dlg, &QDialog::finished, dlg, [complete](int result) {
        complete(result == QDialog::Accepted);
    });
    connect(dlg, &Dialog::closed, dlg, [complete]() {
        complete(false);
    });
    connect(dlg, &QObject::destroyed, [complete]() {
        complete(false);
    });

    if (type == YesNo) {
        Button* btnYes = new Button("Yes", dlg);
        Button* btnNo  = new Button("No", dlg);

        connect(btnYes, &QPushButton::clicked, dlg, [dlg, complete]() {
            complete(true);
            dlg->accept();
        });
        connect(btnNo, &QPushButton::clicked, dlg, [dlg, complete]() {
            complete(false);
            dlg->reject();
        });

        buttonLayout->addWidget(btnYes);
        buttonLayout->addWidget(btnNo);
    } else { // Confirm (1 button)
        Button* btnOk = new Button("OK", dlg);
        connect(btnOk, &QPushButton::clicked, dlg, [dlg, complete]() {
            complete(true);
            dlg->accept();
        });
        buttonLayout->addWidget(btnOk);
    }
    if (parent) {
        // Center dialog over parent window
        dlg->move(parent->rect().center() - dlg->rect().center());
    }

    dlg->show();
    return future;
}

QFuture<void> Dialog::showContentDialog(QWidget* parent,
                       DialogContent* content,
                       Options options) {
  auto* dlg = new Dialog(content, parent, options);
  dlg->setAttribute(Qt::WA_DeleteOnClose);
  auto promise = std::make_shared<QPromise<void>>();
  promise->start();
  const auto future = promise->future();
  QPointer<DialogContent> guardedContent(content);
  auto completed = std::make_shared<bool>(false);
  auto complete = [promise, completed, guardedContent]() {
    if (guardedContent) guardedContent->m_dialog = nullptr;
    if (*completed) return;
    *completed = true;
    promise->finish();
  };
  connect(dlg, &Dialog::closed, dlg, [guardedContent]() {
    if (guardedContent) guardedContent->m_dialog = nullptr;
  });
  connect(dlg, &QObject::destroyed, qApp, [complete]() {
    QTimer::singleShot(0, qApp, complete);
  });
  if (!options.size.isEmpty()) {
    dlg->setFixedSize(options.size);
  } else {
    // copy size constraints from content
    QSize extraSize{0, BOTTOM_BAR_HEIGHT+TITLE_BAR_HEIGHT};
    dlg->setMinimumSize(content->minimumSize()+extraSize);
    dlg->setMaximumSize(content->maximumSize()+extraSize);
  }

  content->m_dialog = dlg;
  dlg->setAllowClosing(content->m_allowClosing);

  if (parent) {
      // Center dialog over parent window
      dlg->move(parent->rect().center() - dlg->rect().center());
  }

  dlg->show();
  return future;
}

QString Dialog::inputText(QWidget *parent, const QString &title, const QString &labelText,
                           QLineEdit::EchoMode echo,
                           const QString &text, bool *ok,
                           Qt::InputMethodHints inputMethodHints) {
  if (ok) {
    *ok = false;
  }

  auto *content = new QWidget();

  auto *layout = new QVBoxLayout(content);
  layout->setContentsMargins(16, 20, 25, 15);

  auto *label = new QLabel(labelText, content);
  label->setFont(QFont("Quicksand", 12, QFont::Normal));
  label->setAlignment(Qt::AlignLeft);
  layout->addWidget(label);

  auto *lineEdit = new QLineEdit(text, content);
  lineEdit->setInputMethodHints(inputMethodHints);
  lineEdit->setEchoMode(echo);
  lineEdit->setFont(QFont("Quicksand", 12, QFont::Normal));
  layout->addWidget(lineEdit);

  auto *buttonLayout = new QHBoxLayout();
  buttonLayout->setSpacing(8);
  buttonLayout->setAlignment(Qt::AlignRight);
  layout->addLayout(buttonLayout);

  auto *btnOk = new Button("OK", content);
  auto *btnCancel = new Button("Cancel", content);
  buttonLayout->addWidget(btnCancel);
  buttonLayout->addWidget(btnOk);

  Dialog dlg(content, parent, {.title = title, .enterEffect = false});

  bool accepted = false;
  QString result = text;

  QObject::connect(btnOk, &QPushButton::clicked, &dlg, [&]() {
    accepted = true;
    result = lineEdit->text();
    dlg.accept();
  });

  QObject::connect(btnCancel, &QPushButton::clicked, &dlg, [&]() {
    dlg.reject();
  });

  if (dlg.exec() == QDialog::Accepted) {
    accepted = true;
  } else {
    accepted = false;
    result = text;
  }

  if (ok) {
    *ok = accepted;
  }

  return accepted ? result : text;
}

void DialogContent::closeDialog() {
  if (m_dialog) {
    m_dialog->close();
  }
}

void DialogContent::setAllowClosing(bool allowClosing) {
  m_allowClosing = allowClosing;
  if (m_dialog) {
    m_dialog->setAllowClosing(allowClosing);
  }
}

// ==========================================
// Switch Implementation
// ==========================================
Switch::Switch(QWidget *parent)
    : QCheckBox(parent)
{
    setCursor(Qt::PointingHandCursor);
}

void Switch::setText(const QString &text)
{
    QCheckBox::setText(text);
    updateGeometry();
    update();
}

QSize Switch::sizeHint() const
{
    const int labelWidth = text().isEmpty() ? 0 : 8 + fontMetrics().horizontalAdvance(text());
    return QSize(60 + labelWidth, qMax(32, fontMetrics().height()));
}

QSize Switch::minimumSizeHint() const
{
    return sizeHint();
}

void Switch::paintEvent(QPaintEvent* /*event*/)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);

    QStyleOptionButton option;
    initStyleOption(&option);

    constexpr qreal switchWidth = 60.0;
    constexpr qreal switchHeight = 32.0;
    constexpr qreal labelSpacing = 8.0;
    const qreal height = switchHeight;
    const bool isRightToLeft = layoutDirection() == Qt::RightToLeft;
    const qreal switchLeft = isRightToLeft ? rect().width() - switchWidth : 0.0;
    const qreal switchTop = (rect().height() - switchHeight) / 2.0;

    // 1. Draw track outline
    const qreal borderWidth = 2.0;
    const qreal trackMargin = borderWidth / 2.0;
    QRectF trackRect(switchLeft + trackMargin, switchTop + trackMargin,
                     switchWidth - borderWidth, height - borderWidth);
    const qreal cornerRadius = trackRect.height() / 2.0;

    QPen trackPen(isEnabled() ? c_primaryColor : c_disabledColor, borderWidth);
    painter.setPen(trackPen);
    painter.setBrush(Qt::NoBrush);
    painter.drawRoundedRect(trackRect, cornerRadius, cornerRadius);

    // 2. Draw interior donut button
    const qreal outerDiameter = height - (borderWidth * 2.0) - 4.0; // Margin from border
    const qreal innerDiameter = outerDiameter * 0.45;               // Center hole size

    // X position based on check state
    const qreal leftPos = trackRect.left() + 2.0;
    const qreal rightPos = trackRect.right() - outerDiameter - 2.0;
    const qreal xPos = isChecked() ? rightPos : leftPos;
    const qreal yPos = switchTop + (height - outerDiameter) / 2.0;

    QRectF outerCircleRect(xPos, yPos, outerDiameter, outerDiameter);
    QRectF innerCircleRect(
        xPos + (outerDiameter - innerDiameter) / 2.0,
        yPos + (outerDiameter - innerDiameter) / 2.0,
        innerDiameter,
        innerDiameter
    );

    // Construct donut path using EvenOddFill rule
    QPainterPath donutPath;
    donutPath.setFillRule(Qt::OddEvenFill);
    donutPath.addEllipse(outerCircleRect);
    donutPath.addEllipse(innerCircleRect);

    painter.setPen(Qt::NoPen);
    painter.setBrush(isEnabled() ? (isChecked() ? c_secondaryColor : c_primaryColor) : c_disabledColor);
    painter.drawPath(donutPath);

    if (!text().isEmpty()) {
        const qreal labelLeft = isRightToLeft ? 0.0 : switchWidth + labelSpacing;
        const qreal labelWidth = rect().width() - switchWidth - labelSpacing;
        const QRect labelRect(qRound(labelLeft), 0, qMax(0, qRound(labelWidth)), rect().height());
        const int alignment = QStyle::visualAlignment(option.direction,
                                                       Qt::AlignLeft | Qt::AlignVCenter);
        style()->drawItemText(&painter, labelRect, alignment, option.palette, isEnabled(),
                              text(), QPalette::ButtonText);
    }
}
