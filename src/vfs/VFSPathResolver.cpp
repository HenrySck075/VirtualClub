#include "VFSPathResolver.hpp"
#include <QDebug>

#include <cctype>
#include <filesystem>
#include <string_view>

namespace fs = std::filesystem;

namespace {

bool isLibPath(const std::string& path) {
  constexpr std::string_view prefix = "/lib";
  if (path.size() < prefix.size() ||
      (path.size() > prefix.size() && path[prefix.size()] != '/'))
    return false;

  for (std::size_t i = 0; i < prefix.size(); ++i) {
#ifdef _WIN32
    if (std::tolower(static_cast<unsigned char>(path[i])) != prefix[i])
      return false;
#else
    if (path[i] != prefix[i]) return false;
#endif
  }
  return true;
}

bool isRenpyPath(const std::string& path) {
  constexpr std::string_view prefix = "/renpy";
  if (path.size() < prefix.size() ||
      (path.size() > prefix.size() && path[prefix.size()] != '/'))
    return false;
  for (std::size_t i = 0; i < prefix.size(); ++i) {
#ifdef _WIN32
    if (std::tolower(static_cast<unsigned char>(path[i])) != prefix[i])
      return false;
#else
    if (path[i] != prefix[i]) return false;
#endif
  }
  return true;
}

bool isEnginePath(const std::string& path) {
  return isLibPath(path) || isRenpyPath(path);
}

constexpr std::string_view launcherPatches = "/game/_launcher_patches";
constexpr std::string_view launcherPatchesPrefix = "/game/_launcher_patches/";

bool isLauncherPatchPath(const std::string& path) {
  return path == launcherPatches ||
         path.rfind(launcherPatchesPrefix, 0) == 0;
}

} // namespace

VFSPathResolver::VFSPathResolver(fs::path baseFolder,
                                 fs::path modFolder,
                                 fs::path deltaFolder,
                                 fs::path launcherRoot,
                                 std::string modId,
                                 bool containsRenpyEngine)
  : baseFolder(std::move(baseFolder)),
    modFolder(std::move(modFolder)),
    deltaFolder(std::move(deltaFolder)),
    launcherRoot(std::move(launcherRoot)),
    modId(std::move(modId)),
    containsRenpyEngine(containsRenpyEngine) {}

std::string VFSPathResolver::stripLeadingSlash(const std::string& path) const {
  if (!path.empty() && (path[0] == '/' || path[0] == '\\')) {
    return path.substr(1);
  }
  return path;
}

std::string VFSPathResolver::normalizePath(const std::string& path) const {
  std::string normalized = path;
  while (!normalized.empty() &&
         (normalized.back() == '/' || normalized.back() == '\\')) {
    normalized.pop_back();
  }
  if (normalized.empty()) return "/";
  if (normalized[0] != '/' && normalized[0] != '\\') return "/" + normalized;
  return normalized;
}

fs::path VFSPathResolver::getLayerPath(const std::string& path,
                                       Layer layer) const {
  const std::string normalized = normalizePath(path);
  const std::string stripped = stripLeadingSlash(normalized);
  switch (layer) {
  case Layer::Delta:
    return deltaFolder / "content" / stripped;
  case Layer::Mod:
    return modFolder / stripped;
  case Layer::Base:
    return baseFolder / stripped;
  case Layer::LauncherPatch: {
    const std::string suffix = isLauncherPatchPath(normalized)
      ? normalized == launcherPatches
        ? std::string{}
        : normalized.substr(launcherPatchesPrefix.size())
      : stripped;
    return launcherRoot / "assets" / "patches" / suffix;
  }
  }
  return {};
}

std::vector<VFSPathResolver::LayerPath>
VFSPathResolver::getReadLayers(const std::string& path) const {
  const std::string normalized = normalizePath(path);
  std::vector<LayerPath> layers;
  if (isLauncherPatchPath(normalized)) {
    layers.push_back({Layer::LauncherPatch,
                      getLayerPath(normalized, Layer::LauncherPatch)});
  }
  if (!isEnginePath(normalized)) {
    layers.push_back({Layer::Delta, getLayerPath(normalized, Layer::Delta)});
  }

  if (isLibPath(normalized)) {
    const Layer engineLayer = containsRenpyEngine ? Layer::Mod : Layer::Base;
    layers.push_back({engineLayer, getLayerPath(normalized, engineLayer)});
  } else {
    layers.push_back({Layer::Mod, getLayerPath(normalized, Layer::Mod)});
    layers.push_back({Layer::Base, getLayerPath(normalized, Layer::Base)});
  }

  return layers;
}

std::string VFSPathResolver::getPath(const std::string& path, bool write) const {
  //#define returnLog(...) {qDebug() << "[VFSPathResolver::getPath]" << path << (write ? "W" : "R") << "->" << __VA_ARGS__; return __VA_ARGS__;}
  #define returnLog(...) return __VA_ARGS__;
  const auto layers = getReadLayers(path);
  if (write) {
    if (isLauncherPatchPath(normalizePath(path))) {
      const fs::path patchPath = getLayerPath(path, Layer::LauncherPatch);
      if (fs::exists(patchPath) || fs::exists(patchPath.parent_path()))
        returnLog(patchPath.string());
    }
    if (isEnginePath(normalizePath(path))) {
      const LayerPath* preferredLayer = nullptr;
      for (const auto& layer : layers) {
        if (layer.layer != Layer::LauncherPatch &&
            layer.layer != Layer::Delta) {
          if (!preferredLayer) preferredLayer = &layer;
          if (fs::exists(layer.path)) returnLog(layer.path.string());
        }
      }
      if (preferredLayer) returnLog(preferredLayer->path.string());
    }
    returnLog(getLayerPath(path, Layer::Delta).string());
  }

  for (const auto& layer : layers) {
    if (fs::exists(layer.path)) returnLog(layer.path.string());
  }
  returnLog(layers.back().path.string());

#undef returnLog
}
