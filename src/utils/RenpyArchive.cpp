#include "RenpyArchive.hpp"
#include <algorithm>
#include <fstream>
#include <map>
#include <optional>
#include <pybind11/embed.h>
#include <set>
#include <stdexcept>
#include <QFile>
#include <QDebug>
#include <QTextStream>
#include <utils/qdebug_log.hpp>

namespace py = pybind11;

namespace ArchiveReader {
  std::optional<py::module_> rpaReader = std::nullopt;
  std::optional<py::module_> rpycReader = std::nullopt;

  py::module_ rpaReaderModule() {return rpaReader.value();};
  py::module_ rpycReaderModule() {return rpycReader.value();};

  static py::bytes readFileToBytes(const std::filesystem::path& filepath) {
    
    std::ifstream file(filepath, std::ios::binary | std::ios::ate);
    if (!file.is_open()) {
      qWarning() << "ArchiveReader: could not open" << QString::fromStdString(filepath.string());
      throw std::runtime_error("Could not open file: " + filepath.string());
    }

    const auto size = file.tellg();
    file.seekg(0, std::ios::beg);
    std::vector<char> buffer(static_cast<size_t>(size));
    if (!file.read(buffer.data(), size)) {
      qWarning() << "ArchiveReader: short read for" << QString::fromStdString(filepath.string());
      throw std::runtime_error("Failed to read file contents: " + filepath.string());
    }
    
    return py::bytes(buffer.data(), buffer.size());
  }

  py::object readGameFile(const std::vector<std::filesystem::path>& gameDirs,
                          const std::string& filepath) {
    
    std::map<std::string, std::pair<std::string, py::object>, std::greater<std::string>> indexes;

    for (const auto& gameDir : gameDirs) {
      const auto looseFile = gameDir / filepath;
      if (std::filesystem::exists(looseFile)) {
        
        return readFileToBytes(looseFile);
      }

      if (!std::filesystem::exists(gameDir)) {
        qWarning() << "ArchiveReader: game directory does not exist"
                   << QString::fromStdString(gameDir.string());
        continue;
      }
      for (const auto& entry : std::filesystem::recursive_directory_iterator(gameDir)) {
        if (!entry.is_regular_file() || entry.path().extension() != ".rpa") {
          continue;
        }

        const auto archivePath = entry.path().string();
        const auto archiveName = entry.path().filename().string();
        if (indexes.contains(archiveName)) {
          continue;
        }
        
        indexes[archiveName] = {
          archivePath,
          rpaReaderModule().attr("read_rpa_index")(archivePath)
        };
      }
    }

    for (const auto& [archiveName, archive] : indexes) {
      const auto& archiveIndex = archive.second;
      if (archiveIndex.contains(filepath.c_str())) {
        qDebug() << "ArchiveReader: extracting" << QString::fromStdString(filepath)
                 << "from" << QString::fromStdString(archive.first);
        return rpaReaderModule().attr("extract_single_file")(
          archive.first, filepath, archiveIndex
        );
      }
    }
    
    return py::none{};
  }

  py::list parseGameScripts(
      const std::vector<std::filesystem::path>& gameDirs) {
    struct ArchiveIndex {
      std::string name;
      std::string path;
      py::object index;
    };

    std::vector<ArchiveIndex> archiveIndexes;
    std::set<std::string> archiveNames;
    std::set<std::string> scriptPaths;

    for (const auto& gameDir : gameDirs) {
      if (!std::filesystem::exists(gameDir)) {
        qWarning() << "ArchiveReader: game directory does not exist"
                   << QString::fromStdString(gameDir.string());
        continue;
      }

      for (const auto& entry :
           std::filesystem::recursive_directory_iterator(gameDir)) {
        if (!entry.is_regular_file())
          continue;

        if (entry.path().extension() == ".rpyc") {
          scriptPaths.insert(
              entry.path().lexically_relative(gameDir).generic_string());
        } else if (entry.path().extension() == ".rpa") {
          const auto archiveName = entry.path().filename().string();
          if (!archiveNames.insert(archiveName).second)
            continue;

          auto archivePath = entry.path().string();
          auto index = rpaReaderModule().attr("read_rpa_index")(archivePath);
          for (const auto& item : index.attr("keys")()) {
            const auto scriptPath = py::cast<std::string>(item);
            if (std::filesystem::path(scriptPath).extension() == ".rpyc")
              scriptPaths.insert(scriptPath);
          }
          archiveIndexes.push_back(
              {archiveName, std::move(archivePath), std::move(index)});
        }
      }
    }

    std::sort(archiveIndexes.begin(), archiveIndexes.end(),
              [](const ArchiveIndex& left, const ArchiveIndex& right) {
                return left.name > right.name;
              });

    py::list statements;
    auto rpycReader = rpycReaderModule();
    for (const auto& scriptPath : scriptPaths) {
      py::object contents = py::none();

      for (const auto& gameDir : gameDirs) {
        const auto looseFile = gameDir / scriptPath;
        if (std::filesystem::is_regular_file(looseFile)) {
          contents = readFileToBytes(looseFile);
          break;
        }
      }

      for (const auto& archive : archiveIndexes) {
        if (!contents.is_none())
          break;
        if (!archive.index.contains(scriptPath.c_str()))
          continue;
        contents = rpaReaderModule().attr("extract_single_file")(
            archive.path, scriptPath, archive.index);
      }

      if (contents.is_none())
        continue;

      auto parsedStatements = rpycReader.attr("get_rpyc_statements")(
          rpycReader.attr("peek_rpyc")(contents));
      statements.attr("extend")(parsedStatements);
    }

    return statements;
  }

  std::string readBuildId(const std::filesystem::path& gameDir) {
    
    auto optionsRpyc = readGameFile({gameDir}, "options.rpyc");
    if (optionsRpyc.is_none()) {
      throw std::runtime_error("Could not find options.rpyc in base game.");
    }

    auto rpycReader = rpycReaderModule();
    auto statements = rpycReader.attr("get_rpyc_statements")(
      rpycReader.attr("peek_rpyc")(optionsRpyc)
    ).cast<py::list>();
    py::list buildDefines;
    buildDefines.append("name");
    py::dict requestedDefines;
    requestedDefines["build"] = buildDefines;
    auto defines = rpycReader.attr("lookup_defines")(
      statements, requestedDefines
    ).cast<py::dict>();

    return defines.contains("build.name")
      ? defines["build.name"].cast<std::string>()
      : "DDLC";
  }

  void loadArchiveReaderModules() {
    
    rpaReader = py::module_::create_extension_module("rpaReader", "very simple .rpa reader", new PyModuleDef{});
    {
      auto file = QFile(":/renpy_archive/rpaReader.py");
      if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        qWarning() << "Could not open rpaReader.py";
        return; // uhm
      }
      QTextStream in(&file);
      qDebug() << "rpa reader file size" << file.size();
      py::exec(in.readAll().toStdString(), rpaReader->attr("__dict__"));
#ifndef NDEBUG
      rpaReader->attr("DEBUG") = true;
#else
      rpaReader->attr("DEBUG") = false;
#endif
      qDebug() << rpaReader->attr("__dict__").attr("keys")().cast<py::list>();
    }

    rpycReader = py::module_::create_extension_module("rpycReader", "very simple .rpyc reader, simple to the point you have to analyze the ast yourself lmao", new PyModuleDef{});

    {
      auto file = QFile(":/renpy_archive/rpycReader.py");
      if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        qWarning() << "Could not open rpycReader.py";
        return;
      }
      QTextStream in(&file);
      qDebug() << "rpyc reader file size" << file.size();
      py::exec(file.readAll().toStdString(), rpycReader->attr("__dict__"));
#if 0
#ifndef NDEBUG
      rpycReader->attr("DEBUG") = true;
#else
      rpycReader->attr("DEBUG") = false;
#endif 
#endif
      qDebug() << rpycReader->attr("__dict__").attr("keys")().cast<py::list>();
    }
  }
}
