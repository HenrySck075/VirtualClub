#ifndef IMAGEVIEWER_HPP
#define IMAGEVIEWER_HPP

#include <QDialog>
#include <QHBoxLayout>
#include <QList>
#include <QPixmap>
#include <QToolButton>
#include <QUrl>

class ImageLoadingWidget;
class ImageViewerCanvas;
class QNetworkAccessManager;
class ThumbnailTile;
class QWidget;

class ImageViewer : public QDialog {
    Q_OBJECT
public:
    explicit ImageViewer(const QList<QUrl>& imageUrls, QWidget* parent = nullptr);

protected:
    void paintEvent(QPaintEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void changeEvent(QEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;
#ifdef Q_OS_WIN
    bool nativeEvent(const QByteArray& eventType, void* message, qintptr* result) override;
#endif

private:
    void centerOnParentOrScreen();
    void updateMaximizeButtonIcon();
    void setCurrentIndex(int index);
    void rebuildNavigation();
    void updateCurrentThumbnail(const QPixmap& pixmap);

    static constexpr int TITLE_BAR_HEIGHT = 35;
    static constexpr int MAX_VISIBLE_THUMBNAILS = 5;

    QHBoxLayout* m_titleLayout = nullptr;
    QToolButton* m_maximizeButton = nullptr;
    QNetworkAccessManager* m_networkManager = nullptr;
    ImageViewerCanvas* m_canvas = nullptr;
    QWidget* m_thumbnailContainer = nullptr;
    QHBoxLayout* m_thumbnailLayout = nullptr;
    QWidget* m_parkingArea = nullptr;
    QList<QUrl> m_imageUrls;
    QList<ImageLoadingWidget*> m_images;
    QList<QPixmap> m_loadedPixmaps;
    QList<ThumbnailTile*> m_thumbnailTiles;
    int m_currentIndex = -1;
};

#endif
