#pragma once

#include <filesystem>
#include <string>
#include <vector>

class VFSPathResolver {
public:
  enum class Layer {
    Delta,
    Mod,
    Base,
    LauncherPatch,
  };

  struct LayerPath {
    Layer layer;
    std::filesystem::path path;
  };

  VFSPathResolver(std::filesystem::path baseFolder,
                  std::filesystem::path modFolder,
                  std::filesystem::path deltaFolder,
                  std::filesystem::path launcherRoot,
                  std::string modId,
                  bool containsRenpyEngine);

  std::string getPath(const std::string& path, bool write = false) const;
  std::filesystem::path getLayerPath(const std::string& path, Layer layer) const;
  std::vector<LayerPath> getReadLayers(const std::string& path) const;

private:
  std::filesystem::path baseFolder;
  std::filesystem::path modFolder;
  std::filesystem::path deltaFolder;
  std::filesystem::path launcherRoot;
  std::string modId;
  bool containsRenpyEngine;

  std::string stripLeadingSlash(const std::string& path) const;
  std::string normalizePath(const std::string& path) const;
};
