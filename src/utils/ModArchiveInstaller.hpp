#ifndef UTILS_MODARCHIVEINSTALLER_HPP
#define UTILS_MODARCHIVEINSTALLER_HPP

#include <QString>
#include <functional>
#include <stdexcept>
#include <string>
#include "ModIndex.hpp"

namespace ModArchiveInstaller {

struct Result {
  QString extractionDirectory;
  bool installed = false;
  std::string installedModId;
};

enum class ErrorStage {
  Extraction,
  Installation
};

class Error : public std::runtime_error {
public:
  Error(ErrorStage stage, const std::string& message, bool storageFull = false)
      : std::runtime_error(message), stage(stage), storageFull(storageFull) {}

  ErrorStage stage;
  bool storageFull;
};

using ProgressCallback = std::function<void(int extractedFiles, int totalFiles)>;

Result installFromArchive(const QString& archivePath,
                          const QString& extractionDirectory,
                          ProgressCallback progress = {},
                          const std::string& onlineId = {},
                          ModsIndex::IconResolver iconResolver = {});

}

#endif
