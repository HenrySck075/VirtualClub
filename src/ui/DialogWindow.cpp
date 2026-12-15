#include "DialogWindow.hpp"

#include <QEasingCurve>
#include <QPointer>

namespace {
bool hasNativeDialogWindowAnimation() {
  const QString currentDesktop = qEnvironmentVariable("XDG_CURRENT_DESKTOP");
  const bool isKde = currentDesktop.split(':').contains(
      QLatin1String("KDE"), Qt::CaseInsensitive);
  return isKde || qEnvironmentVariableIsSet("KDE_FULL_SESSION");
}

QRect scaledDialogGeometry(const QRect& geometry, qreal scale) {
  const QSize scaledSize(qRound(geometry.width() * scale),
                         qRound(geometry.height() * scale));
  return QRect(geometry.center() - QPoint(scaledSize.width() / 2,
                                           scaledSize.height() / 2),
               scaledSize);
}
}

DialogWindow::DialogWindow(QWidget* parent)
  : QDialog(parent, Qt::FramelessWindowHint | Qt::Widget),
    m_windowAnimation(this)
{
  m_windowAnimation.setEasingCurve(QEasingCurve::OutCubic);
  connect(&m_windowAnimation, &QVariantAnimation::valueChanged, this,
          [this](const QVariant& value) {
    setGeometry(value.toRect());
  });
  connect(&m_windowAnimation, &QVariantAnimation::finished, this, [this]() {
    auto completion = std::move(m_disappearanceCompletion);
    if (!completion) {
      restoreGeometryConstraints();
      return;
    }

    QPointer<DialogWindow> guardedThis(this);
    completion();
    if (guardedThis) guardedThis->restoreGeometryConstraints();
  });
}

void DialogWindow::prepareForGeometryAnimation() {
  if (m_geometryConstraintsSaved) {
    m_windowAnimation.stop();
    restoreGeometryConstraints();
  }
  m_originalMinimumSize = minimumSize();
  m_originalMaximumSize = maximumSize();
  m_geometryConstraintsSaved = true;
  setMaximumSize(QWIDGETSIZE_MAX, QWIDGETSIZE_MAX);
  setMinimumSize(0, 0);
}

void DialogWindow::restoreGeometryConstraints() {
  if (!m_geometryConstraintsSaved) return;
  setMaximumSize(QWIDGETSIZE_MAX, QWIDGETSIZE_MAX);
  setMinimumSize(m_originalMinimumSize);
  setMaximumSize(m_originalMaximumSize);
  m_geometryConstraintsSaved = false;
}

void DialogWindow::animateAppearance() {
  if (hasNativeDialogWindowAnimation()) return;

  m_disappearanceCompletion = {};
  prepareForGeometryAnimation();
  const QRect target = geometry();
  m_windowAnimation.setEasingCurve(QEasingCurve::OutCubic);
  m_windowAnimation.setDuration(180);
  m_windowAnimation.setStartValue(scaledDialogGeometry(target, 0.92));
  m_windowAnimation.setEndValue(target);
  setGeometry(m_windowAnimation.startValue().toRect());
  m_windowAnimation.start();
}

void DialogWindow::animateDisappearance(std::function<void()> completion) {
  if (hasNativeDialogWindowAnimation()) {
    completion();
    return;
  }

  const QRect start = geometry();
  prepareForGeometryAnimation();
  m_windowAnimation.setEasingCurve(QEasingCurve::InCubic);
  m_windowAnimation.setDuration(140);
  m_disappearanceCompletion = std::move(completion);
  m_windowAnimation.setStartValue(start);
  m_windowAnimation.setEndValue(scaledDialogGeometry(start, 0.92));
  m_windowAnimation.start();
}
