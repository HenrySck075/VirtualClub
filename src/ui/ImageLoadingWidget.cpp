#include "ImageLoadingWidget.hpp"

#include "LoadingCircle.hpp"
#include "PixmapWidget.hpp"
#include "utils/utils.hpp"

#include <QNetworkAccessManager>
#include <QPixmap>
#include <QStackedWidget>
#include <QVBoxLayout>

ImageLoadingWidget::ImageLoadingWidget(const QUrl& imageUrl,
                                       QNetworkAccessManager* networkManager,
                                       QString placeholderBackgroundColor,
                                       QWidget* parent)
    : QWidget(parent), m_nm(networkManager), m_imageUrl(imageUrl) {
  m_container = new QStackedWidget(this);
  m_container->setGeometry(rect());

  if (placeholderBackgroundColor.isEmpty()) {
    placeholderBackgroundColor = "#dddddd";
  }

  auto* placeholderWidget = new QWidget();
  placeholderWidget->setStyleSheet(QString("background-color: %1;").arg(placeholderBackgroundColor));
  m_container->addWidget(placeholderWidget);

  auto* placeholderLayout = new QVBoxLayout(placeholderWidget);
  placeholderLayout->setContentsMargins(0, 0, 0, 0);

  if (!imageUrl.isEmpty()) {
    m_loadingCircle = new LoadingCircle(placeholderWidget);
    m_loadingCircle->setColor(Qt::black);
    placeholderLayout->addWidget(m_loadingCircle, 0, Qt::AlignCenter);
  }
}

void ImageLoadingWidget::resizeEvent(QResizeEvent* event) {
  QWidget::resizeEvent(event);
  m_container->setGeometry(rect());
}


void ImageLoadingWidget::showEvent(QShowEvent* event) {
  QWidget::showEvent(event);
  if (!m_imageUrl.isEmpty() && !m_requestMade) {
    m_requestMade = true;
    auto showPixmap = [this](const QPixmap& pixmap) {
      auto* pixmapWidget = new PixmapWidget(this);
      pixmapWidget->setPixmap(pixmap);
      m_container->addWidget(pixmapWidget);
      m_container->setCurrentWidget(pixmapWidget);
      emit imageLoaded(pixmap);
    };
    auto hideLoadingCircle = [this] {
      if (m_loadingCircle) {
        m_loadingCircle->deleteLater();
        m_loadingCircle = nullptr;
      }
    };

    if (m_imageUrl.isLocalFile()) {
      QPixmap pixmap(m_imageUrl.toLocalFile());
      if (!pixmap.isNull()) {
        showPixmap(pixmap);
      } else {
        qWarning("Failed to load image from local file.");
        hideLoadingCircle();
      }
      return;
    }

    fetchUrlAsync(m_nm, m_imageUrl)
      .then(this, [this, showPixmap, hideLoadingCircle](QByteArray data) {
        QPixmap pixmap;
        if (pixmap.loadFromData(data)) {
          showPixmap(pixmap);
        } else {
          qWarning("Failed to load image from data.");
          hideLoadingCircle();
        }
      })
      .onFailed(this, [hideLoadingCircle](const std::exception& exception) {
        qWarning("Failed to fetch image: %s", exception.what());
        hideLoadingCircle();
      });
  }
}
