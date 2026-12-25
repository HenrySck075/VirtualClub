#pragma once

#include <QPixmap>
#include <QUrl>
#include <QWidget>

class QNetworkAccessManager;
class QStackedWidget;
class LoadingCircle;

class ImageLoadingWidget : public QWidget {
  Q_OBJECT
public:
  explicit ImageLoadingWidget(const QUrl& imageUrl,
                              QNetworkAccessManager* networkManager,
                              QString placeholderBackgroundColor = "#dddddd",
                              QWidget* parent = nullptr);

signals:
  void imageLoaded(const QPixmap& pixmap);

private:
  QStackedWidget* m_container = nullptr;
  QNetworkAccessManager* m_nm = nullptr; 
  LoadingCircle* m_loadingCircle = nullptr;

  QUrl m_imageUrl;
  bool m_requestMade = false;
protected:
  void resizeEvent(QResizeEvent* event) override;
  void showEvent(QShowEvent* event) override;
};
