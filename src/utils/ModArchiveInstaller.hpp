#ifndef UTILS_MODARCHIVEINSTALLER_HPP
#define UTILS_MODARCHIVEINSTALLER_HPP

#include <QString>
#include <functional>
#include <stdexcept>
#include <string>

namespace ModArchiveInstaller {

struct Result {
  QString extractionDirectory;
  bool installed = false;
};

enum class ErrorStage {
  Extraction,
  Installation
};

class Error : public std::runtime_error {
public:
  Error(ErrorStage stage, const std::string& message)
      : std::runtime_error(message), stage(stage) {}

  ErrorStage stage;
};

using ProgressCallback = std::function<void(int extractedFiles, int totalFiles)>;

Result installFromArchive(const QString& archivePath,
                          const QString& extractionDirectory,
                          ProgressCallback progress = {});

}

#endif
