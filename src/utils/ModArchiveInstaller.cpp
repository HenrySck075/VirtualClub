#include "ModArchiveInstaller.hpp"

#include "ModIndex.hpp"

#include <archive.h>
#include <archive_entry.h>
#include <QDir>
#include <cerrno>
#include <filesystem>
#include <stdexcept>
#include <string_view>
#include <utility>

namespace {

bool isSafeArchivePath(const char* filename) {
  const std::filesystem::path path(filename);
  if (path.is_absolute()) {
    return false;
  }
  for (const auto& component : path) {
    if (component == "..") {
      return false;
    }
  }
  return true;
}

bool isOutOfStorage(int errorNumber) {
  if (errorNumber == ENOSPC) {
    return true;
  }
#ifdef EDQUOT
  return errorNumber == EDQUOT;
#else
  return false;
#endif
}

int countArchiveEntries(const char* archiveName) {
  auto* archive = archive_read_new();
  archive_read_support_filter_all(archive);
  archive_read_support_format_all(archive);
  if (archive_read_open_filename(archive, archiveName, 10240) != ARCHIVE_OK) {
    const char* message = archive_error_string(archive);
    const std::string error = message ? message : "Could not open the archive.";
    archive_read_free(archive);
    throw ModArchiveInstaller::Error(ModArchiveInstaller::ErrorStage::Extraction,
                                     error);
  }

  int count = 0;
  archive_entry* entry = nullptr;
  int result = ARCHIVE_OK;
  while ((result = archive_read_next_header(archive, &entry)) == ARCHIVE_OK) {
    ++count;
    archive_read_data_skip(archive);
  }
  const char* message = archive_error_string(archive);
  const std::string error = message ? message : "Could not read the archive.";
  archive_read_free(archive);
  if (result != ARCHIVE_EOF) {
    throw ModArchiveInstaller::Error(ModArchiveInstaller::ErrorStage::Extraction,
                                     error);
  }
  return count;
}

std::string extractArchive(const char* archiveName, const char* extractDirectory,
                           int totalFiles,
                           const ModArchiveInstaller::ProgressCallback& progress) {
  auto* archive = archive_read_new();
  archive_read_support_filter_all(archive);
  archive_read_support_format_all(archive);
  if (archive_read_open_filename(archive, archiveName, 10240) != ARCHIVE_OK) {
    const char* message = archive_error_string(archive);
    const std::string error = message ? message : "Could not open the archive.";
    archive_read_free(archive);
    throw ModArchiveInstaller::Error(ModArchiveInstaller::ErrorStage::Extraction,
                                     error);
  }

  auto* disk = archive_write_disk_new();
  archive_write_disk_set_options(
      disk, ARCHIVE_EXTRACT_TIME | ARCHIVE_EXTRACT_PERM |
                ARCHIVE_EXTRACT_ACL | ARCHIVE_EXTRACT_FFLAGS |
                ARCHIVE_EXTRACT_SECURE_SYMLINKS);
  archive_write_disk_set_standard_lookup(disk);

  const std::filesystem::path destination(extractDirectory);
  archive_entry* entry = nullptr;
  int result = ARCHIVE_OK;
  int extractedFiles = 0;
  std::string modDirectory;
  if (progress) {
    progress(0, totalFiles);
  }

  while ((result = archive_read_next_header(archive, &entry)) == ARCHIVE_OK) {
    const char* filename = archive_entry_pathname(entry);
    if (filename == nullptr || !isSafeArchivePath(filename)) {
      archive_write_free(disk);
      archive_read_free(archive);
      throw ModArchiveInstaller::Error(
          ModArchiveInstaller::ErrorStage::Extraction,
          "Archive contains an unsafe path.");
    }
    const std::string memberName(filename);
    const auto outputPath = destination / std::filesystem::path(memberName);
    archive_entry_set_pathname(entry, outputPath.string().c_str());
    result = archive_write_header(disk, entry);
    if (result < ARCHIVE_WARN) {
      const char* message = archive_error_string(disk);
      const std::string error =
          message ? message : "Could not write an extracted file.";
      const bool storageFull = isOutOfStorage(archive_errno(disk));
      archive_write_free(disk);
      archive_read_free(archive);
      throw ModArchiveInstaller::Error(ModArchiveInstaller::ErrorStage::Extraction,
                                       error, storageFull);
    }

    const void* buffer = nullptr;
    size_t size = 0;
    la_int64_t offset = 0;
    int readResult = ARCHIVE_OK;
    while ((readResult = archive_read_data_block(archive, &buffer, &size,
                                                 &offset)) == ARCHIVE_OK) {
      const la_ssize_t bytesWritten = archive_write_data(disk, buffer, size);
      if (bytesWritten < 0 || static_cast<size_t>(bytesWritten) != size) {
        const char* message = archive_error_string(disk);
        const std::string error =
            message ? message : "Could not write an extracted file.";
        const bool storageFull = isOutOfStorage(archive_errno(disk));
        archive_write_free(disk);
        archive_read_free(archive);
        throw ModArchiveInstaller::Error(
            ModArchiveInstaller::ErrorStage::Extraction, error, storageFull);
      }
    }
    if (readResult != ARCHIVE_EOF) {
      const char* message = archive_error_string(archive);
      const std::string error =
          message ? message : "Could not read an archive entry.";
      archive_write_free(disk);
      archive_read_free(archive);
      throw ModArchiveInstaller::Error(ModArchiveInstaller::ErrorStage::Extraction,
                                       error);
    }
    result = archive_write_finish_entry(disk);
    if (result < ARCHIVE_WARN) {
      const char* message = archive_error_string(disk);
      const std::string error =
          message ? message : "Could not finish extracting an archive entry.";
      const bool storageFull = isOutOfStorage(archive_errno(disk));
      archive_write_free(disk);
      archive_read_free(archive);
      throw ModArchiveInstaller::Error(ModArchiveInstaller::ErrorStage::Extraction,
                                       error, storageFull);
    }

    const std::string_view memberView(memberName);
    if (memberView.ends_with("scripts.rpa") ||
        memberView.ends_with("script.rpyc")) {
      const std::filesystem::path memberPath(memberName);
      modDirectory =
          (destination / memberPath.parent_path().parent_path()).string();
    } else if (memberView.ends_with("vcmeta.json")) {
      const std::filesystem::path memberPath(memberName);
      modDirectory = (destination / memberPath.parent_path()).string();
    }

    if (progress) {
      progress(++extractedFiles, totalFiles);
    }
  }

  const char* message = archive_error_string(archive);
  const std::string error = message ? message : "Could not finish reading the archive.";
  archive_write_free(disk);
  archive_read_free(archive);
  if (result != ARCHIVE_EOF) {
    throw ModArchiveInstaller::Error(ModArchiveInstaller::ErrorStage::Extraction,
                                     error);
  }
  return modDirectory;
}

}

ModArchiveInstaller::Result ModArchiveInstaller::installFromArchive(
    const QString& archivePath, const QString& extractionDirectory,
    ProgressCallback progress, const std::string& onlineId,
    ModsIndex::IconResolver iconResolver) {
  const QByteArray archivePathBytes = archivePath.toUtf8();
  const QByteArray extractionDirectoryBytes = extractionDirectory.toUtf8();
  if (!QDir().mkpath(extractionDirectory)) {
    throw Error(ErrorStage::Extraction,
                "Could not create the archive extraction directory.");
  }
  const int totalFiles = countArchiveEntries(archivePathBytes.constData());

  const std::string modDirectory = extractArchive(
      archivePathBytes.constData(), extractionDirectoryBytes.constData(),
      totalFiles, progress);

  Result result{extractionDirectory, false, {}};
  if (modDirectory.empty()) {
    return result;
  }

  try {
    result.installedModId =
        ModsIndex::get()->installMod(modDirectory, onlineId,
                                     std::move(iconResolver)).id;
  } catch (const std::exception& error) {
    throw Error(ErrorStage::Installation, error.what());
  }
  result.installed = true;
  return result;
}
