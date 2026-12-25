#include "OnlineModInfo.hpp"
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
#include <QFrame>
#include <QImage>
#include "ui/ElidedLabel.hpp"
#include "ui/GradientBackground.hpp"
#include "ui/IconButton.hpp"
#include "ui/ImageLoadingWidget.hpp"
#include "ui/ImageViewer.hpp"
#include "ui/MESWidgets.hpp"
#include "ui/ModIconPicker.hpp"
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
#include <QPushButton>
#include <QRegularExpression>
#include <QRandomGenerator>
#include <QSettings>
#include <QtConcurrent/QtConcurrent>
#include <QTimer>
#include <QUrlQuery>
#include <array>
#include <functional>
#include <utility>
#include <algorithm>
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

namespace {

bool isOnlineModDownloaded(const std::string& onlineId) {
  if (onlineId.empty()) return false;
  const auto& installedMods = ModsIndex::get()->getMods();
  return std::any_of(installedMods.begin(), installedMods.end(),
                     [&onlineId](const ModsIndex::Mod& mod) {
                       return mod.onlineId == onlineId;
                     });
}

void setOnlineDownloadButtonState(Button* button, bool downloaded,
                                  const QString& downloadText,
                                  const QString& downloadedText) {
  button->setText(downloaded ? downloadedText : downloadText);
  button->setLucideIcon(downloaded ? LucideIcons::check : LucideIcons::download);
  button->setEnabled(!downloaded);
}

QColor imageAccentColor(const QPixmap& pixmap) {
  if (pixmap.isNull()) {
    return c_secondaryColor;
  }

  const QImage sampled = pixmap.toImage().scaled(
      QSize(48, 48), Qt::KeepAspectRatio, Qt::FastTransformation);
  struct ColorBucket {
    int red = 0;
    int green = 0;
    int blue = 0;
    int count = 0;
  };
  std::array<ColorBucket, 24> hues{};
  qint64 totalRed = 0;
  qint64 totalGreen = 0;
  qint64 totalBlue = 0;
  int totalCount = 0;

  for (int y = 0; y < sampled.height(); ++y) {
    for (int x = 0; x < sampled.width(); ++x) {
      const QColor color = sampled.pixelColor(x, y);
      if (color.alpha() < 128) {
        continue;
      }

      totalRed += color.red();
      totalGreen += color.green();
      totalBlue += color.blue();
      ++totalCount;

      int hue = 0;
      int saturation = 0;
      int value = 0;
      color.getHsv(&hue, &saturation, &value);
      if (hue < 0 || saturation < 60 || value < 40) {
        continue;
      }
      auto& bucket = hues[static_cast<size_t>(hue * hues.size() / 360)];
      bucket.red += color.red();
      bucket.green += color.green();
      bucket.blue += color.blue();
      ++bucket.count;
    }
  }

  const auto dominantHue = std::max_element(
      hues.begin(), hues.end(),
      [](const ColorBucket& left, const ColorBucket& right) {
        return left.count < right.count;
      });
  if (dominantHue != hues.end() && dominantHue->count > 0) {
    return QColor(dominantHue->red / dominantHue->count,
                  dominantHue->green / dominantHue->count,
                  dominantHue->blue / dominantHue->count);
  }
  if (totalCount > 0) {
    return QColor(totalRed / totalCount, totalGreen / totalCount,
                  totalBlue / totalCount);
  }
  return c_secondaryColor;
}

}

class OnlineModDownloader : public QObject {
  Q_OBJECT
public:
  explicit OnlineModDownloader(QObject* parent = nullptr)
    : QObject(parent), m_downloader(new FileDownloader(this)) {
    connect(m_downloader, &FileDownloader::progress, this, &OnlineModDownloader::progress);
    connect(m_downloader, &FileDownloader::failed, this, &OnlineModDownloader::failed);
    connect(m_downloader, &FileDownloader::storageFull, this, &OnlineModDownloader::storageFull);
    connect(m_downloader, &FileDownloader::cancelled, this, &OnlineModDownloader::cancelled);
    connect(m_downloader, &FileDownloader::finished, this, &OnlineModDownloader::finished);
  }

  void download(const QString& sharingUrl, const QString& destinationFilePath) {
    m_cancelled = false;
    m_originalUrl = sharingUrl;
    m_destinationPath = destinationFilePath;

    if (m_currentReply) {
      m_currentReply->abort();
      m_currentReply->deleteLater();
      m_currentReply = nullptr;
    }

    if (sharingUrl.contains("drive.google.com")) {
      QRegularExpression rx("(?:/d/|[?&]id=)([a-zA-Z0-9_-]{25,})");
      const auto match = rx.match(sharingUrl);
      if (!match.hasMatch()) {
        emit failed("Invalid Google Drive URL. Could not find a valid File ID.");
        return;
      }
      const QString fileId = match.captured(1);
      const QUrl initialUrl(QString("https://drive.google.com/uc?export=download&id=%1").arg(fileId));
      requestInitialPage(initialUrl);
    } else if (sharingUrl.contains("mediafire.com")) {
      requestInitialPage(QUrl(sharingUrl));
    } else {
      checkDirectUrl(QUrl(sharingUrl));
    }
  }

  void cancel() {
    m_cancelled = true;
    if (m_currentReply) {
      auto* reply = m_currentReply;
      m_currentReply = nullptr;
      reply->abort();
      reply->deleteLater();
    }
    m_downloader->cancel();
  }

signals:
  void progress(qint64 bytesReceived, qint64 bytesTotal);
  void finished(const QString& filePath);
  void failed(const QString& errorString);
  void storageFull();
  void cancelled();

private slots:
  void onInitialPageFinished() {
    if (!m_currentReply) return;
    QByteArray data = m_currentReply->readAll();
    const int statusCode = m_currentReply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QString contentType = m_currentReply->header(QNetworkRequest::ContentTypeHeader).toString().toLower();
    const QUrl finalUrl = m_currentReply->url();
    if (m_currentReply->error() != QNetworkReply::NoError || (statusCode >= 400 && statusCode < 600)) {
      const QString error = m_currentReply->errorString();
      m_currentReply->deleteLater();
      m_currentReply = nullptr;
      emit failed(QString("Failed to contact server landing page: %1").arg(error));
      return;
    }
    m_currentReply->deleteLater();
    m_currentReply = nullptr;

    if (m_originalUrl.contains("drive.google.com") && !contentType.contains("text/html")) {
      m_downloader->download(finalUrl, m_destinationPath);
    } else if (m_originalUrl.contains("mediafire.com")) {
      parseMediaFirePage(QString::fromUtf8(data));
    } else if (m_originalUrl.contains("drive.google.com")) {
      parseGoogleDrivePage(QString::fromUtf8(data));
    }
  }

  void onHeadFinished() {
    if (!m_currentReply) return;
    const int statusCode = m_currentReply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QUrl finalUrl = m_currentReply->url();
    if (m_currentReply->error() != QNetworkReply::NoError || (statusCode >= 400 && statusCode < 600)) {
      const QString error = m_currentReply->errorString();
      m_currentReply->deleteLater();
      m_currentReply = nullptr;
      emit failed(QString("Direct URL validation failed: %1").arg(error));
      return;
    }
    const bool valid = isArchiveFile(finalUrl, m_currentReply);
    m_currentReply->deleteLater();
    m_currentReply = nullptr;
    if (valid) {
      m_downloader->download(finalUrl, m_destinationPath);
    } else {
      emit failed("Validation failed: The direct URL does not point to a supported archive file format.");
    }
  }

private:
  void requestInitialPage(const QUrl& url) {
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::UserAgentHeader,
                      "Mozilla/5.0 (X11; Linux x86_64; rv:109.0) Gecko/20100101 Firefox/115.0");
    m_currentReply = m_networkManager.get(request);
    connect(m_currentReply, &QNetworkReply::finished,
            this, &OnlineModDownloader::onInitialPageFinished);
  }

  void checkDirectUrl(const QUrl& url) {
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::UserAgentHeader,
                      "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36");
    m_currentReply = m_networkManager.head(request);
    connect(m_currentReply, &QNetworkReply::finished,
            this, &OnlineModDownloader::onHeadFinished);
  }

  static bool isArchiveFile(const QUrl& url, QNetworkReply* headReply) {
    const QString path = url.path().toLower();
    static const QStringList extensions = {
      ".zip", ".rar", ".7z", ".tar", ".gz", ".bz2", ".xz",
      ".tgz", ".tbz2", ".zst", ".iso"
    };
    for (const QString& extension : extensions) {
      if (path.endsWith(extension)) return true;
    }
    if (!headReply) return false;
    const QString disposition =
      headReply->header(QNetworkRequest::ContentDispositionHeader).toString().toLower();
    for (const QString& extension : extensions) {
      if (disposition.contains(extension)) return true;
    }
    const QString contentType =
      headReply->header(QNetworkRequest::ContentTypeHeader).toString().toLower();
    return contentType.contains("zip") || contentType.contains("compressed");
  }

  void parseGoogleDrivePage(const QString& htmlContent) {
    const QByteArray utf8Data = htmlContent.toUtf8();
    lxb_html_document_t* document = lxb_html_document_create();
    if (!document) {
      emit failed("Failed to create Lexbor HTML document instance.");
      return;
    }
    if (lxb_html_document_parse(document, reinterpret_cast<const lxb_char_t*>(utf8Data.constData()),
                                utf8Data.size()) != LXB_STATUS_OK) {
      lxb_html_document_destroy(document);
      emit failed("Lexbor failed to parse Google Drive warning page HTML.");
      return;
    }
    lxb_dom_collection_t* collection =
      lxb_dom_collection_make(&document->dom_document, 16);
    if (!collection) {
      lxb_html_document_destroy(document);
      emit failed("Failed to allocate Lexbor DOM collection.");
      return;
    }

    lxb_dom_element_t* root = lxb_dom_interface_element(document->body);
    QString actionUrl;
    if (lxb_dom_elements_by_tag_name(root, collection,
                                     reinterpret_cast<const lxb_char_t*>("form"), 4) == LXB_STATUS_OK &&
        lxb_dom_collection_length(collection) > 0) {
      lxb_dom_element_t* form = lxb_dom_collection_element(collection, 0);
      size_t length = 0;
      const lxb_char_t* action =
        lxb_dom_element_get_attribute(form, reinterpret_cast<const lxb_char_t*>("action"), 6, &length);
      if (action) actionUrl = QString::fromUtf8(reinterpret_cast<const char*>(action), length);
    }
    lxb_dom_collection_clean(collection);
    if (actionUrl.isEmpty()) {
      lxb_dom_collection_destroy(collection, true);
      lxb_html_document_destroy(document);
      emit failed("Could not locate download form action URL via Lexbor parser.");
      return;
    }
    actionUrl.replace("&amp;", "&");
    if (actionUrl.startsWith("/")) actionUrl.prepend("https://drive.google.com");

    QUrl url(actionUrl);
    QUrlQuery query;
    if (lxb_dom_elements_by_tag_name(root, collection,
                                     reinterpret_cast<const lxb_char_t*>("input"), 5) == LXB_STATUS_OK) {
      const size_t length = lxb_dom_collection_length(collection);
      for (size_t i = 0; i < length; ++i) {
        lxb_dom_element_t* input = lxb_dom_collection_element(collection, i);
        size_t nameLength = 0, valueLength = 0, typeLength = 0;
        const lxb_char_t* typeValue =
          lxb_dom_element_get_attribute(input, reinterpret_cast<const lxb_char_t*>("type"), 4, &typeLength);
        const QString type = typeValue
          ? QString::fromUtf8(reinterpret_cast<const char*>(typeValue), typeLength).toLower()
          : QString();
        if (type == "hidden" || type == "submit" || type.isEmpty()) {
          const lxb_char_t* nameValue =
            lxb_dom_element_get_attribute(input, reinterpret_cast<const lxb_char_t*>("name"), 4, &nameLength);
          if (nameValue) {
            const QString name =
              QString::fromUtf8(reinterpret_cast<const char*>(nameValue), nameLength);
            const lxb_char_t* value =
              lxb_dom_element_get_attribute(input, reinterpret_cast<const lxb_char_t*>("value"), 5, &valueLength);
            const QString stringValue = value
              ? QString::fromUtf8(reinterpret_cast<const char*>(value), valueLength)
              : QString();
            query.addQueryItem(name, stringValue);
          }
        }
      }
    }
    lxb_dom_collection_destroy(collection, true);
    lxb_html_document_destroy(document);
    url.setQuery(query);
    m_downloader->download(url, m_destinationPath);
  }

  void parseMediaFirePage(const QString& htmlContent) {
    const QByteArray utf8Data = htmlContent.toUtf8();
    lxb_html_document_t* document = lxb_html_document_create();
    if (!document) {
      emit failed("Failed to create Lexbor HTML document instance for MediaFire.");
      return;
    }
    if (lxb_html_document_parse(document, reinterpret_cast<const lxb_char_t*>(utf8Data.constData()),
                                utf8Data.size()) != LXB_STATUS_OK) {
      lxb_html_document_destroy(document);
      emit failed("Lexbor failed to parse MediaFire landing page HTML.");
      return;
    }
    lxb_dom_collection_t* collection =
      lxb_dom_collection_make(&document->dom_document, 16);
    if (!collection) {
      lxb_html_document_destroy(document);
      emit failed("Failed to allocate Lexbor DOM collection for MediaFire.");
      return;
    }
    lxb_dom_element_t* root = lxb_dom_interface_element(document->body);
    QString downloadUrl;
    if (lxb_dom_elements_by_tag_name(root, collection,
                                     reinterpret_cast<const lxb_char_t*>("a"), 1) == LXB_STATUS_OK) {
      const size_t length = lxb_dom_collection_length(collection);
      for (size_t i = 0; i < length; ++i) {
        lxb_dom_element_t* element = lxb_dom_collection_element(collection, i);
        size_t idLength = 0;
        const lxb_char_t* idValue =
          lxb_dom_element_get_attribute(element, reinterpret_cast<const lxb_char_t*>("id"), 2, &idLength);
        if (idValue &&
            QString::fromUtf8(reinterpret_cast<const char*>(idValue), idLength) == "downloadButton") {
          size_t hrefLength = 0;
          const lxb_char_t* hrefValue =
            lxb_dom_element_get_attribute(element, reinterpret_cast<const lxb_char_t*>("href"), 4, &hrefLength);
          if (hrefValue) {
            downloadUrl =
              QString::fromUtf8(reinterpret_cast<const char*>(hrefValue), hrefLength);
          }
          break;
        }
      }
    }
    lxb_dom_collection_destroy(collection, true);
    lxb_html_document_destroy(document);
    if (downloadUrl.isEmpty()) {
      emit failed("Could not locate MediaFire direct download link via Lexbor parser.");
      return;
    }
    downloadUrl.replace("&amp;", "&");
    QTimer::singleShot(QRandomGenerator::global()->bounded(3000, 4000), this,
                       [this, downloadUrl]() {
      if (!m_cancelled) m_downloader->download(QUrl(downloadUrl), m_destinationPath);
    });
  }

  QNetworkAccessManager m_networkManager;
  QNetworkReply* m_currentReply = nullptr;
  FileDownloader* m_downloader;
  QString m_originalUrl;
  QString m_destinationPath;
  bool m_cancelled = false;
};

QString userReadableSize(qint64 bytes) {
  if (bytes < 1024) {
    return QString("%1 B").arg(bytes);
  } else if (bytes < 1024 * 1024) {
    return QString("%1 KB").arg(bytes / 1024.0, 0, 'f', 2);
  } else if (bytes < 1024 * 1024 * 1024) {
    return QString("%1 MB").arg(bytes / (1024.0 * 1024.0), 0, 'f', 2);
  } else {
    return QString("%1 GB").arg(bytes / (1024.0 * 1024.0 * 1024.0), 0, 'f', 2);
  }
}

class DownloadDialogContent : public DialogContent {
  Q_OBJECT
private:
  OnlineMod m_mod;
  OnlineModDownloader* m_downloader = nullptr;
  QProgressBar* m_progressBar = nullptr;
  QLabel* m_statusLabel = nullptr;
  Button* m_cancelButton = nullptr;
  QMetaObject::Connection m_cancelConnection;
  QMetaObject::Connection m_dialogCloseConnection;
  std::function<void(const std::string&)> m_onGo;

  void setErrorStatus(const QString& message) {
    m_statusLabel->setText(message);
    if (auto* contentLayout = layout()) {
      contentLayout->activate();
    }
    adjustSize();
    if (auto* parentDialog = dialog()) {
      if (auto* dialogLayout = parentDialog->layout()) {
        dialogLayout->activate();
      }
      parentDialog->adjustSize();
    }
  }

  void finishTask() {
    setAllowClosing(true);
    QObject::disconnect(m_dialogCloseConnection);
    if (m_cancelButton) {
      m_cancelButton->setEnabled(false);
    }
  }

  static QString downloadFileName(const OnlineMod& mod) {
    /*
    auto fileName = QFileInfo(QUrl(QString::fromStdString(mod.url)).path()).fileName();
    if (fileName.isEmpty()) {
      fileName = QString::fromStdString(mod.name).trimmed();
      fileName.replace(QRegularExpression("[^A-Za-z0-9._-]+"), "_");
      if (fileName.isEmpty()) {
        fileName = "mod-download";
      }
    }
    if (QFileInfo(fileName).suffix().isEmpty()) {
      fileName += ".zip";
    }
    */
    return QString::fromStdString(mod.name).replace(QRegularExpression("[^A-Za-z0-9._-]+"), "_") + ".zip";
  }

  static QString installedModName(const OnlineMod& mod) {
    auto name = QString::fromStdString(mod.name);
    const auto version = QString::fromStdString(mod.version).trimmed();
    if (!version.isEmpty()) {
      name += QString(" (%1)").arg(version);
    }
    return name;
  }

public:
  explicit DownloadDialogContent(
      OnlineMod mod, std::function<void(const std::string&)> onGo,
      QWidget* parent = nullptr)
    : DialogContent(parent), m_mod(std::move(mod)), m_onGo(std::move(onGo)) {
    setWindowTitle(tr("Download mod"));
    setAllowClosing(true);
    setFixedWidth(420);
    QPointer<DownloadDialogContent> self(this);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(25, 20, 25, 20);
    layout->setSpacing(12);

    auto* titleLabel = new QLabel(tr("Downloading %1").arg(QString::fromStdString(m_mod.name)), this);
    titleLabel->setWordWrap(true);
    titleLabel->setFont(QFont("Quicksand", 12, QFont::Weight::Bold));
    layout->addWidget(titleLabel);

    m_progressBar = new QProgressBar(this);
    m_progressBar->setRange(0, 100);
    m_progressBar->setValue(0);
    layout->addWidget(m_progressBar);

    m_statusLabel = new QLabel(tr("Starting download..."), this);
    m_statusLabel->setWordWrap(true);
    layout->addWidget(m_statusLabel);

    m_cancelButton = new Button(tr("Cancel"), this);
    m_cancelButton->setEnabled(true);
    layout->addWidget(m_cancelButton, 0, Qt::AlignHCenter);

    m_downloader = new OnlineModDownloader(this);
    auto onCancel = [self]() {
      if (!self || !self->m_downloader) return;
      self->m_downloader->cancel();
    };
    m_cancelConnection = connect(m_cancelButton, &Button::clicked, this, onCancel);
    QTimer::singleShot(0, this, [this, onCancel]() {
      if (dialog()) {
        m_dialogCloseConnection = connect(dialog(), &Dialog::closed, this, onCancel);
      }
    });
    connect(m_downloader, &OnlineModDownloader::cancelled, this, [self]() {
      if (!self) return;
      self->m_statusLabel->setText(tr("Download cancelled."));
      self->finishTask();
    });
    connect(m_downloader, &OnlineModDownloader::storageFull, this, [self]() {
      if (!self) return;
      self->setErrorStatus(
          tr("The disk containing the launcher storage directory is out of space. "
             "Change the directory in Global Settings, then try again."));
      self->finishTask();
    });
    // opens the mod url in the default browser if the download fails 
    // might not be ideal in a few cases though
    auto fallbackRoute = [self, modUrl = m_mod.url]() {
      if (!self) return;
      QDesktopServices::openUrl(QUrl(QString::fromStdString(modUrl)));
      self->finishTask();
    };
    connect(m_downloader, &OnlineModDownloader::progress, this,
            [self](qint64 bytesReceived, qint64 bytesTotal) {
              if (!self) return;
              if (bytesTotal > 0) {
                self->m_progressBar->setValue(static_cast<int>((bytesReceived * 100) / bytesTotal));
                self->m_statusLabel->setText(tr("Downloading... %1 / %2")
                                         .arg(userReadableSize(bytesReceived))
                                         .arg(userReadableSize(bytesTotal)));
              } else {
                self->m_progressBar->setRange(0, 0);
                //m_statusLabel->setText(tr("Downloaded %1 bytes").arg(bytesReceived));
              }
            });
    connect(m_downloader, &OnlineModDownloader::finished, this,
            [self, fallbackRoute, modName = m_mod.name,
             installedName = installedModName(m_mod),
             onlineId = m_mod.id](const QString& filePath) {
      if (!self) return;
      self->m_cancelButton->setEnabled(false);
      self->setAllowClosing(false);
      self->m_statusLabel->setText(tr("Extracting mod..."));
      auto iconResolver =
          QSettings().value(GSTK_DISABLE_MOD_ICON_DIALOG, false).toBool()
              ? ModsIndex::IconResolver{}
              : ModIconPicker::makeResolver();
      QThreadPool::globalInstance()->start(
          [self, filePath, fallbackRoute, modName, installedName, onlineId,
           iconResolver = std::move(iconResolver)]() mutable {
        const auto storagePath = QSettings().value(GSTK_STORAGE_PATH).toString();
        QDir storageDir(storagePath);
        if (storagePath.isEmpty() || !storageDir.mkpath(".")) {
          QMetaObject::invokeMethod(qApp, [self, fallbackRoute]() {
            if (!self) return;
            self->setErrorStatus(tr("Could not access the mod storage path."));
            fallbackRoute();
          }, Qt::QueuedConnection);
          return;
        }
        // set extract folder to a subdirectory
        auto extractDir = QDir(storageDir.filePath(QString::fromStdString(modName).replace(QRegularExpression("[^A-Za-z0-9._-]+"), "_")));
        try {
          const auto result = ModArchiveInstaller::installFromArchive(
              filePath, extractDir.path(),
              [self](int extractedFiles, int totalFiles) {
                QMetaObject::invokeMethod(
                    qApp,
                    [self, extractedFiles, totalFiles]() {
                      if (!self) return;
                      self->m_progressBar->setRange(0, totalFiles);
                      self->m_progressBar->setValue(extractedFiles);
                    },
                    Qt::QueuedConnection);
              },
              onlineId, std::move(iconResolver));

          if (!result.installed) {
            QMetaObject::invokeMethod(qApp, [self, extractDir]() {
              if (!self) return;
              self->setErrorStatus(
                  tr("The downloaded mod does not contain a recognizable Ren'Py game structure. Please check the extracted folder at %1 for installation instructions.")
                      .arg(extractDir.path()));
              QDesktopServices::openUrl(QUrl::fromLocalFile(extractDir.path()));
              self->finishTask();
            }, Qt::QueuedConnection);
            return;
          }

          QFile::remove(filePath);
          QMetaObject::invokeMethod(
              qApp, [self, installedModId = result.installedModId,
                     installedName]() {
            if (!self) return;
            QString completionMessage = tr("Download complete.");
            bool completionHasError = false;
            try {
              auto installedMod =
                  ModsIndex::get()->getModByID(installedModId);
              installedMod.name = installedName.toStdString();
              ModsIndex::get()->updateMod(installedMod);
            } catch (const std::exception& error) {
              completionMessage =
                  tr("Download complete, but the mod could not be renamed: %1")
                      .arg(QString::fromStdString(error.what()));
              completionHasError = true;
            }
            self->m_progressBar->setValue(100);
            if (completionHasError) {
              self->setErrorStatus(completionMessage);
            } else {
              self->m_statusLabel->setText(completionMessage);
            }
            self->finishTask();
            self->m_cancelButton->setText(tr("Go"));
            self->m_cancelButton->setLucideIcon(LucideIcons::arrow_right);
            self->m_cancelButton->setEnabled(true);
            QObject::disconnect(self->m_cancelConnection);
            self->m_cancelConnection = connect(
                self->m_cancelButton, &Button::clicked, self,
                [self, installedModId]() {
                  if (!self) return;
                  self->closeDialog();
                  self->m_onGo(installedModId);
                });
          }, Qt::QueuedConnection);
        } catch (const ModArchiveInstaller::Error& error) {
          QMetaObject::invokeMethod(
              qApp, [self, fallbackRoute, errorMessage = error.what(),
                     storageFull = error.storageFull,
                     stage = error.stage]() {
                if (!self) return;
                if (storageFull) {
                  emit self->m_downloader->storageFull();
                  return;
                }
                const QString message =
                    stage == ModArchiveInstaller::ErrorStage::Extraction
                        ? tr("Could not extract the downloaded mod: %1")
                              .arg(QString::fromStdString(errorMessage))
                        : tr("Could not install the downloaded mod: %1")
                              .arg(QString::fromStdString(errorMessage));
                self->setErrorStatus(message);
                fallbackRoute();
              },
              Qt::QueuedConnection);
        } catch (const std::exception& error) {
          QMetaObject::invokeMethod(
              qApp, [self, fallbackRoute, errorMessage = error.what()]() {
                if (!self) return;
                self->setErrorStatus(
                    tr("Could not extract the downloaded mod: %1")
                        .arg(QString::fromStdString(errorMessage)));
                fallbackRoute();
              },
              Qt::QueuedConnection);
        }
      });
    });
    connect(m_downloader, &OnlineModDownloader::failed, this,
            [self, fallbackRoute](const QString& reason) {
        if (!self) return;
        self->setErrorStatus(tr("Download failed. Please download & install the mod manually.\nReason: %1").arg(reason));
        fallbackRoute();
      });

    const auto storagePath = QSettings().value(GSTK_STORAGE_PATH).toString();
    if (storagePath.isEmpty()) {
      // this only happens if the user edits the configs file.
      // or maybe unreachable because it's reset to the default in main
      setErrorStatus(tr("Mod storage path is not set. Please set it in the settings."));
      finishTask();
      return;
    }
    const auto tempPath = QDir(storagePath).filePath("tempdl");
    if (!QDir().mkpath(tempPath)) {
      setErrorStatus(tr("Could not create the temporary download directory. Please check the folder permission of %1").arg(tempPath));
      fallbackRoute();
      return;
    }

    m_downloader->download(
      QString::fromStdString(m_mod.url),
      QDir(tempPath).filePath(downloadFileName(m_mod))
    );
  }
};

class AlternativeVersionsDialogContent : public DialogContent {
  Q_OBJECT
private:
  OnlineMod m_mod;
  Router* m_router = nullptr;

public:
  explicit AlternativeVersionsDialogContent(OnlineMod mod,
                                            Router* router,
                                            QWidget* parent = nullptr)
      : DialogContent(parent), m_mod(std::move(mod)), m_router(router) {
    setWindowTitle(tr("Available versions"));
    setFixedWidth(560);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(20, 16, 20, 20);
    layout->setSpacing(8);

    auto* scrollArea = new QScrollArea(this);
    scrollArea->setWidgetResizable(true);
    scrollArea->setFrameShape(QFrame::NoFrame);
    scrollArea->setStyleSheet("QScrollArea { background: transparent; }");
    scrollArea->viewport()->setStyleSheet("background: transparent;");
    scrollArea->setMaximumHeight(400);

    auto* list = new QWidget();
    auto* listLayout = new QVBoxLayout(list);
    listLayout->setContentsMargins(0, 0, 0, 0);
    listLayout->setSpacing(8);

    auto versions = m_mod.alternativeUrls;
    std::sort(versions.begin(), versions.end(),
              [](const auto& left, const auto& right) {
                return left.name < right.name;
              });

    for (const auto& version : versions) {
      auto* item = new QFrame(list);
      item->setObjectName("alternativeVersionItem");
      item->setStyleSheet(
          "QFrame#alternativeVersionItem {"
          "  background-color: rgba(255, 255, 255, 45);"
          "  border: 1px solid rgba(255, 255, 255, 65);"
          "  border-radius: 6px;"
          "}");
      auto* itemLayout = new QHBoxLayout(item);
      itemLayout->setContentsMargins(10, 8, 10, 8);
      itemLayout->setSpacing(8);

      auto* versionLabel =
          new QLabel(QString::fromStdString(version.name), item);
      versionLabel->setFont(QFont("Quicksand", 11, QFont::DemiBold));
      versionLabel->setWordWrap(true);
      itemLayout->addWidget(versionLabel, 1);

      const auto urlText = QString::fromStdString(version.url);
      auto* copyButton = new IconButton(LucideIcons::link, item);
      copyButton->setToolTip(tr("Copy download URL"));
      copyButton->setAccessibleName(tr("Copy download URL"));
      connect(copyButton, &QPushButton::clicked, this, [urlText]() {
        QApplication::clipboard()->setText(urlText);
      });
      itemLayout->addWidget(copyButton);

      auto* downloadButton =
          new Button(tr("Download"), LucideIcons::download, item);
      const auto onlineId = version.id;
      const auto downloadText = tr("Download");
      const auto downloadedText = tr("Downloaded");
      setOnlineDownloadButtonState(
          downloadButton, isOnlineModDownloaded(onlineId), downloadText,
          downloadedText);
      connect(ModsIndex::get().get(), &ModsIndex::modInstalled, this,
              [downloadButton, onlineId, downloadText, downloadedText](
                  const ModsIndex::Mod& installedMod) {
                if (installedMod.onlineId != onlineId) return;
                setOnlineDownloadButtonState(downloadButton, true,
                                             downloadText, downloadedText);
              });
      connect(ModsIndex::get().get(), &ModsIndex::modRemoved, this,
              [downloadButton, onlineId, downloadText, downloadedText](
                  const QString&) {
                setOnlineDownloadButtonState(
                    downloadButton, isOnlineModDownloaded(onlineId),
                    downloadText, downloadedText);
              });
      connect(downloadButton, &QPushButton::clicked, this,
              [this, url = version.url, onlineId,
               versionName = version.name]() {
        OnlineMod downloadMod = m_mod;
        downloadMod.url = url;
        downloadMod.id = onlineId;
        downloadMod.version = versionName;
        QPointer<AlternativeVersionsDialogContent> self(this);
        auto onGo = [self, router = m_router](const std::string& modId) {
          if (self) self->closeDialog();
          router->navigate(QString("/mods/%1").arg(QString::fromStdString(modId)));
        };
        Dialog::showContentDialog(
            dialog(),
            new DownloadDialogContent(std::move(downloadMod), std::move(onGo)));
      });
      itemLayout->addWidget(downloadButton);
      listLayout->addWidget(item);
    }

    listLayout->addStretch();
    scrollArea->setWidget(list);
    layout->addWidget(scrollArea);
  }
};

OnlineModInfoScreen::OnlineModInfoScreen(Router* router, OnlineMod mod,
                                         QWidget* parent)
    : QWidget(parent), m_router(router), m_mod(std::move(mod)) {
    m_nm = createNetworkAccessManager(this);
    setWindowTitle(QString::fromStdString(m_mod.name));

    auto* outerLayout = new QVBoxLayout(this);
    outerLayout->setContentsMargins(24, 24, 24, 24);
    outerLayout->setSpacing(8);

    auto* backButton = new IconButton(LucideIcons::arrow_left, this);
    backButton->setToolTip(tr("Back"));
    backButton->setAccessibleName(tr("Back"));
    connect(backButton, &QPushButton::clicked, this, [this]() {
      m_router->navigate("/mods/online");
    });
    outerLayout->addWidget(backButton, 0, Qt::AlignLeft);

    auto* content = new QWidget(this);
    setupGradientWidget(content);
    outerLayout->addWidget(content);

    auto* layout = new QVBoxLayout(content);
    layout->setSpacing(4);
    layout->setContentsMargins(12, 8, 8, 12);
    layout->setAlignment(Qt::AlignTop);


    auto* titleLabel = new ElidedLabel(QString::fromStdString(m_mod.name), this);
    titleLabel->setFont(QFont("Quicksand", 18, QFont::Weight::Bold));
    titleLabel->setMaxLines(2);

    auto* authorLabel = new QLabel(QString::fromStdString(m_mod.author), this);
    authorLabel->setFont(QFont("Quicksand", 15, QFont::Weight::DemiBold));

    auto* creationDateLineLayout = new QHBoxLayout();
    creationDateLineLayout->setContentsMargins(0, 0, 0, 0);
    creationDateLineLayout->setSpacing(4);
    creationDateLineLayout->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    
    {
      auto* icon = new PixmapWidget(LucideIcons::calendar.pixmap({16,16}, c_secondaryColor));
      icon->setFixedSize({16,16});
      creationDateLineLayout->addWidget(icon);

      auto* creationDateLabel = new QLabel(
        QString::fromStdString(m_mod.creationDate.has_value() ? format_date(m_mod.creationDate.value()) : "Not provided")
      , this);
      creationDateLabel->setFont(QFont("Quicksand", 12));
      creationDateLineLayout->addWidget(creationDateLabel);
    }

    auto* metadata = new QWidget(this);
    auto* metadataLayout = new QVBoxLayout(metadata);
    metadataLayout->setContentsMargins(0, 0, 0, 0);
    metadataLayout->setSpacing(4);
    metadataLayout->addWidget(titleLabel);
    metadataLayout->addWidget(authorLabel);
    metadataLayout->addLayout(creationDateLineLayout);

    auto* copyDownloadURLButton = new IconButton(LucideIcons::link, this);
    connect(copyDownloadURLButton, &QPushButton::clicked, this, [this]() {
      QClipboard* clipboard = QApplication::clipboard();
      clipboard->setText(QString::fromStdString(m_mod.url));
    });

    auto* downloadButton = new Button(tr("Download"), LucideIcons::download, this);
    const auto downloadText = tr("Download");
    const auto downloadedText = tr("Downloaded");
    setOnlineDownloadButtonState(
      downloadButton, isOnlineModDownloaded(m_mod.id), downloadText,
      downloadedText);
    connect(ModsIndex::get().get(), &ModsIndex::modInstalled, this,
            [downloadButton, onlineId = m_mod.id, downloadText,
             downloadedText](const ModsIndex::Mod& installedMod) {
              if (installedMod.onlineId != onlineId) return;
              setOnlineDownloadButtonState(downloadButton, true, downloadText,
                                           downloadedText);
            });
    connect(ModsIndex::get().get(), &ModsIndex::modRemoved, this,
            [downloadButton, onlineId = m_mod.id, downloadText,
             downloadedText](const QString&) {
              setOnlineDownloadButtonState(
                  downloadButton, isOnlineModDownloaded(onlineId), downloadText,
                  downloadedText);
            });
    connect(downloadButton, &QPushButton::clicked, this, [this]() {
      auto onGo = [router = m_router](const std::string& modId) {
        router->navigate(QString("/mods/%1").arg(QString::fromStdString(modId)));
      };
      Dialog::showContentDialog(
        getMainWindow(), new DownloadDialogContent(m_mod, std::move(onGo))
      );
    });

    Button* alternativeVersionsButton = nullptr;
    if (!m_mod.alternativeUrls.empty()) {
      alternativeVersionsButton = new Button(tr("Other versions"), this);
      connect(alternativeVersionsButton, &QPushButton::clicked, this, [this]() {
        Dialog::showContentDialog(
            getMainWindow(),
            new AlternativeVersionsDialogContent(m_mod, m_router));
      });
    }

    auto* metadataRow = new QHBoxLayout();
    metadataRow->setContentsMargins(0, 0, 0, 0);
    metadataRow->setSpacing(12);
    metadataRow->addWidget(metadata);
    metadataRow->addWidget(copyDownloadURLButton, 0, Qt::AlignVCenter);
    metadataRow->addWidget(downloadButton, 0, Qt::AlignVCenter);
    if (alternativeVersionsButton) {
      metadataRow->addWidget(alternativeVersionsButton, 0, Qt::AlignVCenter);
    }
    layout->addLayout(metadataRow);

    auto* scrollArea = new QScrollArea(this);
    scrollArea->setWidgetResizable(true);
    scrollArea->setFrameShape(QFrame::NoFrame);
    scrollArea->setStyleSheet("QScrollArea { background: transparent; }");
    scrollArea->viewport()->setStyleSheet("background: transparent;");
    auto* scrollContent = new QWidget();
    auto* scrollLayout = new QVBoxLayout(scrollContent);
    scrollLayout->setContentsMargins(0, 0, 0, 0);
    scrollArea->setWidget(scrollContent);
    layout->addWidget(scrollArea);



    QList<QUrl> imageUrls;
    if (!m_mod.imageUrl.empty()) {
      imageUrls.append(QUrl::fromUserInput(QString::fromStdString(m_mod.imageUrl)));
    }
    for (const auto& imageUrl : m_mod.screenshotImageUrls) {
      imageUrls.append(QUrl::fromUserInput(QString::fromStdString(imageUrl)));
    }

    if (!imageUrls.isEmpty()) {
      auto* imageRow = new QHBoxLayout();
      imageRow->setContentsMargins(0, 0, 0, 0);
      imageRow->setSpacing(0);
      imageRow->setAlignment(Qt::AlignHCenter);

      auto* previewButton = new QPushButton(scrollContent);
      previewButton->setFixedSize(500, 281);
      previewButton->setCursor(Qt::PointingHandCursor);
      previewButton->setStyleSheet(
          "QPushButton { background: transparent; border: none; padding: 0; }"
          "QPushButton:hover { background: transparent; }");
      auto* previewLayout = new QVBoxLayout(previewButton);
      previewLayout->setContentsMargins(0, 0, 0, 0);
      previewLayout->setSpacing(0);

      auto* previewImage = new ImageLoadingWidget(imageUrls.first(), m_nm,
                                                   "", previewButton);
      previewImage->setAttribute(Qt::WA_TransparentForMouseEvents);
      previewLayout->addWidget(previewImage);
      imageRow->addWidget(previewButton);

      if (imageUrls.size() > 1) {
        auto* stackIndicator = new QWidget(scrollContent);
        stackIndicator->setFixedSize(24, 281);
        stackIndicator->setAttribute(Qt::WA_TransparentForMouseEvents);
        stackIndicator->setStyleSheet("background: transparent;");

        auto* rearCard = new QFrame(stackIndicator);
        rearCard->setGeometry(16, 22, 16, 237);
        auto* frontCard = new QFrame(stackIndicator);
        frontCard->setGeometry(0, 12, 16, 257);

        const auto setAccentColor = [rearCard, frontCard](const QColor& color) {
          rearCard->setStyleSheet(
              QString("background-color: rgba(%1, %2, %3, 150);")
                  .arg(color.red()).arg(color.green()).arg(color.blue()));
          frontCard->setStyleSheet(
              QString("background-color: rgba(%1, %2, %3, 220);")
                  .arg(color.red()).arg(color.green()).arg(color.blue()));
        };
        setAccentColor(c_secondaryColor);
        connect(previewImage, &ImageLoadingWidget::imageLoaded, this,
                [setAccentColor](const QPixmap& pixmap) {
          setAccentColor(imageAccentColor(pixmap));
        });
        imageRow->addWidget(stackIndicator);
      }

      scrollLayout->addLayout(imageRow);
      connect(previewButton, &QPushButton::clicked, this,
              [imageUrls]() {
        auto* viewer = new ImageViewer(imageUrls, getMainWindow());
        viewer->setAttribute(Qt::WA_DeleteOnClose);
        viewer->show();
      });
    }

    scrollLayout->addSpacing(12);

    auto* descriptionLabel = new QLabel(QString::fromStdString(m_mod.description), scrollContent);
    descriptionLabel->setWordWrap(true);
    descriptionLabel->setFont(QFont("Quicksand", 12));
    scrollLayout->addWidget(descriptionLabel);
}

#include "OnlineModInfo.moc"
