#ifndef IMAGEVIEWER_HPP
#define IMAGEVIEWER_HPP

#include <QDialog>
#include <QHBoxLayout>
#include <QToolButton>

class ImageViewer : public QDialog {
    Q_OBJECT
public:
    explicit ImageViewer(QWidget* content, QWidget* parent = nullptr);

protected:
    void paintEvent(QPaintEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void changeEvent(QEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void centerOnParentOrScreen();
    void updateMaximizeButtonIcon();

    static constexpr int TITLE_BAR_HEIGHT = 35;

    QHBoxLayout* m_titleLayout = nullptr;
    QToolButton* m_maximizeButton = nullptr;
#ifdef Q_OS_WIN
    bool m_safeAreaMarginsConnected = false;
#endif
};

#endif
