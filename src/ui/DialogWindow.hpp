#ifndef DIALOGWINDOW_H
#define DIALOGWINDOW_H

#include <QDialog>
#include <QVariantAnimation>
#include <functional>

class DialogWindow : public QDialog {
public:
    explicit DialogWindow(QWidget* parent = nullptr);

protected:
    void animateAppearance();
    void animateDisappearance(std::function<void()> completion);

private:
    void prepareForGeometryAnimation();
    void restoreGeometryConstraints();

    QVariantAnimation m_windowAnimation;
    std::function<void()> m_disappearanceCompletion;
    QSize m_originalMinimumSize;
    QSize m_originalMaximumSize;
    bool m_geometryConstraintsSaved = false;
};

#endif
