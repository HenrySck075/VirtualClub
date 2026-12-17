#include "FileDownloader.hpp"
#include <QDebug>
#include <QStorageInfo>

namespace {

bool isOutOfStorage(const QString& errorString, const QString& destinationPath) {
    const QString normalizedError = errorString.toLower();
    if (normalizedError.contains("no space left") ||
        normalizedError.contains("not enough space") ||
        normalizedError.contains("disk full") ||
        normalizedError.contains("quota exceeded")) {
        return true;
    }

    const QStorageInfo storage(destinationPath);
    return storage.isValid() && storage.bytesAvailable() == 0;
}

}

FileDownloader::FileDownloader(QObject *parent) : QObject(parent) {}

void FileDownloader::reportFileFailure(const QString& errorString) {
    if (isOutOfStorage(errorString, m_destinationPath)) {
        emit storageFull();
    } else {
        emit failed(errorString);
    }
}

void FileDownloader::cancel() {
    if (m_cancelled) return;
    m_cancelled = true;

    if (m_saveFile) {
        m_saveFile->cancelWriting();
        m_saveFile.reset();
    }

    if (m_currentReply) {
        auto *reply = m_currentReply;
        m_currentReply = nullptr;
        reply->abort();
        reply->deleteLater();
    }

    emit cancelled();
}

void FileDownloader::download(const QUrl &url, const QString &destinationFilePath) {
    m_cancelled = false;
    qDebug() << "FileDownloader: download requested from" << url
             << "to" << destinationFilePath;
    m_destinationPath = destinationFilePath;

    if (m_currentReply) {
        
        m_currentReply->abort();
        m_currentReply->deleteLater();
        m_currentReply = nullptr;
    }

    if (m_cancelled) return;
    
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::UserAgentHeader, "Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36");

    m_saveFile = std::make_unique<QSaveFile>(m_destinationPath);
    if (!m_saveFile->open(QIODevice::WriteOnly)) {
        const QString error = m_saveFile->errorString();
        m_saveFile.reset();
        reportFileFailure(
            QString("Could not open destination file path for writing: %1 (%2)")
                .arg(m_destinationPath, error));
        return;
    }

    m_currentReply = m_networkManager.get(request);
    
    connect(m_currentReply, &QNetworkReply::downloadProgress, this, &FileDownloader::onDownloadProgress);
    connect(m_currentReply, &QNetworkReply::finished, this, &FileDownloader::onDownloadFinished);
}

void FileDownloader::onDownloadProgress(qint64 bytesReceived, qint64 bytesTotal) {
    emit progress(bytesReceived, bytesTotal);
}

void FileDownloader::onDownloadFinished() {
    if (!m_currentReply) return;
    if (m_cancelled) {
        m_currentReply->deleteLater();
        m_currentReply = nullptr;
        m_saveFile.reset();
        return;
    }

    if (m_currentReply->error() == QNetworkReply::NoError) {
        const QByteArray data = m_currentReply->readAll();
        const qint64 bytesWritten = m_saveFile->write(data);
        if (bytesWritten != data.size()) {
            const QString error = m_saveFile->errorString();
            m_saveFile->cancelWriting();
            m_saveFile.reset();
            reportFileFailure(error);
        } else if (m_saveFile->commit()) {
            emit finished(m_destinationPath);
        } else {
            const QString error = m_saveFile->errorString();
            m_saveFile.reset();
            reportFileFailure(error.isEmpty()
                                  ? "Failed to commit downloaded bytes to storage."
                                  : error);
        }
    } else {
        QString err = m_currentReply->errorString();
        m_saveFile->cancelWriting();
        emit failed(QString("Download stream interrupted: %1").arg(err));
    }

    m_currentReply->deleteLater();
    m_currentReply = nullptr;
}

