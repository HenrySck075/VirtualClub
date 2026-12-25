#include "ModIndex.hpp"
#include "consts.hpp"
#include "utils/ProfileSettings.hpp"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <QStandardPaths>
#include <QCoreApplication>
#include <QThread>
#include <QUuid>
#include <qsettings.h>
#include <stdexcept>
#include <utility>
#include "RenpyArchive.hpp"
#include "macros.h"
#include "utils/ProfileSingleApp.hpp"
#include "utils/utils.hpp"
#include <QDebug>
#include "utils/ExecutableIcon.hpp"
#include <utils/qdebug_log.hpp>

#define STB_IMAGE_IMPLEMENTATION
#include "../third_party/stb/stb_image.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "../third_party/stb/stb_image_write.h"
#define STB_IMAGE_RESIZE2_IMPLEMENTATION
#include "../third_party/stb/stb_image_resize2.h"


ModsIndex::ModsIndex(const QString &path)
: QObject(nullptr), m_store(std::make_shared<YamlSettings>(path)) {
  qRegisterMetaType<ModsIndex::Mod>();
  
  m_modsList.clear();

  auto mods = m_store->value("mods").toMap();
  

  for (const auto& modVariant : mods.asKeyValueRange()) {
    
    auto modMap = modVariant.second.toMap();
    Mod mod {
      modVariant.first.toStdString(),
      modMap["name"].toString().toStdString(),
      modMap["version"].toString().toStdString(),
      modMap["buildId"].toString().toStdString(),
      modMap["path"].toString().toStdString(),
      modMap["enableDeveloper"].toBool(),
      modMap["forceRecompile"].toBool(),
      modMap["onlineId"].toString().toStdString()
    };
    m_modsList.push_back(mod);
  }

  std::vector<std::string> assignedModIds;
  for (const auto& folderVariant : m_store->value(STK_MOD_FOLDERS).toList()) {
    const auto folderMap = folderVariant.toMap();
    ModFolder folder{
        folderMap.value("id").toString().toStdString(),
        folderMap.value("name").toString().trimmed().toStdString(),
        {}};
    for (const auto& modIdValue : folderMap.value("modIds").toList()) {
      const auto modId = modIdValue.toString().toStdString();
      const bool exists = std::any_of(
          m_modsList.begin(), m_modsList.end(),
          [&modId](const Mod& mod) { return mod.id == modId; });
      if (exists &&
          std::find(assignedModIds.begin(), assignedModIds.end(), modId) ==
              assignedModIds.end()) {
        folder.modIds.push_back(modId);
        assignedModIds.push_back(modId);
      }
    }
    if (!folder.modIds.empty()) {
      if (folder.id.empty())
        folder.id = QUuid::createUuid().toString(QUuid::WithoutBraces).toStdString();
      if (folder.name.empty())
        folder.name = "Folder";
      m_modFolders.push_back(std::move(folder));
    }
  }

  std::vector<std::string> assignedFolderIds;
  const auto appendModOrFolder = [this, &assignedFolderIds](
                                     const std::string& modId) {
    const auto modIt = std::find_if(
        m_modsList.begin(), m_modsList.end(),
        [&modId](const Mod& mod) { return mod.id == modId; });
    if (modIt == m_modsList.end())
      return;

    const auto folderIt = std::find_if(
        m_modFolders.begin(), m_modFolders.end(),
        [&modId](const ModFolder& folder) {
          return std::find(folder.modIds.begin(), folder.modIds.end(), modId) !=
                 folder.modIds.end();
        });
    if (folderIt == m_modFolders.end()) {
      const LayoutItem item{LayoutItem::Type::Mod, modId};
      if (std::find(m_layoutOrder.begin(), m_layoutOrder.end(), item) ==
          m_layoutOrder.end())
        m_layoutOrder.push_back(item);
      return;
    }

    if (std::find(assignedFolderIds.begin(), assignedFolderIds.end(),
                  folderIt->id) == assignedFolderIds.end()) {
      m_layoutOrder.push_back({LayoutItem::Type::Folder, folderIt->id});
      assignedFolderIds.push_back(folderIt->id);
    }
  };
  const auto savedOrder = m_store->value(STK_MODS_ORDER).toList();
  for (const auto& value : savedOrder) {
    const auto token = value.toString().toStdString();
    const auto item = LayoutItem::fromStorageString(token);
    if (item) {
      const bool exists =
          item->type == LayoutItem::Type::Mod
              ? std::any_of(m_modsList.begin(), m_modsList.end(),
                            [&item, &assignedModIds](const Mod& mod) {
                              return mod.id == item->id &&
                                     std::find(assignedModIds.begin(),
                                               assignedModIds.end(),
                                               item->id) ==
                                         assignedModIds.end();
                            })
              : std::any_of(m_modFolders.begin(), m_modFolders.end(),
                            [&item](const ModFolder& folder) {
                              return folder.id == item->id;
                            });
      if (exists &&
          std::find(m_layoutOrder.begin(), m_layoutOrder.end(), *item) ==
              m_layoutOrder.end()) {
        m_layoutOrder.push_back(*item);
        if (item->type == LayoutItem::Type::Folder)
          assignedFolderIds.push_back(item->id);
      }
    } else {
      appendModOrFolder(token);
    }
  }
  for (const auto& mod : m_modsList)
    appendModOrFolder(mod.id);
  for (const auto& folder : m_modFolders) {
    const LayoutItem item{LayoutItem::Type::Folder, folder.id};
    if (std::find(m_layoutOrder.begin(), m_layoutOrder.end(), item) ==
        m_layoutOrder.end())
      m_layoutOrder.push_back(item);
  }
}

std::shared_ptr<ModsIndex> ModsIndex::get() {
  
  static auto newInstance =
     std::shared_ptr<ModsIndex>(new ModsIndex(QString("profiles/mods/%1.yaml").arg(
        ProfileSingleApp::instance()->profileId()
      )));
  qDebug() << "ModsIndex::get: singleton ready for profile"
           << ProfileSingleApp::instance()->profileId();
  return newInstance;
}

const std::vector<ModsIndex::Mod>& ModsIndex::getMods() {
  
  return m_modsList;
}

const std::vector<ModsIndex::ModFolder>& ModsIndex::getModFolders() const {
  return m_modFolders;
}

const std::vector<ModsIndex::LayoutItem>& ModsIndex::getLayoutOrder() const {
  return m_layoutOrder;
}

bool ModsIndex::createModFolder(const std::string& name,
                                const std::vector<std::string>& modIds) {
  const auto folderName = QString::fromStdString(name).trimmed();
  if (folderName.isEmpty() || modIds.size() < 2)
    return false;

  std::vector<std::string> uniqueIds;
  for (const auto& modId : modIds) {
    const bool exists = std::any_of(
        m_modsList.begin(), m_modsList.end(),
        [&modId](const Mod& mod) { return mod.id == modId; });
    const bool alreadyAssigned = std::any_of(
        m_modFolders.begin(), m_modFolders.end(),
        [&modId](const ModFolder& folder) {
          return std::find(folder.modIds.begin(), folder.modIds.end(), modId) !=
                 folder.modIds.end();
        });
    if (!exists || alreadyAssigned ||
        std::find(uniqueIds.begin(), uniqueIds.end(), modId) != uniqueIds.end()) {
      return false;
    }
    uniqueIds.push_back(modId);
  }

  ModFolder folder{
      QUuid::createUuid().toString(QUuid::WithoutBraces).toStdString(),
      folderName.toStdString(), std::move(uniqueIds)};
  const LayoutItem folderItem{LayoutItem::Type::Folder, folder.id};
  std::vector<LayoutItem> newOrder;
  newOrder.reserve(m_layoutOrder.size());
  bool insertedFolder = false;
  for (const auto& item : m_layoutOrder) {
    const bool selectedMod =
        item.type == LayoutItem::Type::Mod &&
        std::find(folder.modIds.begin(), folder.modIds.end(), item.id) !=
            folder.modIds.end();
    if (selectedMod) {
      if (!insertedFolder) {
        newOrder.push_back(folderItem);
        insertedFolder = true;
      }
    } else {
      newOrder.push_back(item);
    }
  }
  if (!insertedFolder)
    newOrder.push_back(folderItem);

  m_modFolders.push_back(std::move(folder));
  auto previousOrder = std::move(m_layoutOrder);
  m_layoutOrder = std::move(newOrder);
  if (saveToStore())
    return true;

  m_modFolders.pop_back();
  m_layoutOrder = std::move(previousOrder);
  return false;
}

bool ModsIndex::renameModFolder(const std::string& folderId,
                                const std::string& name) {
  const auto folderName = QString::fromStdString(name).trimmed();
  if (folderName.isEmpty())
    return false;

  const auto folderIt =
      std::find_if(m_modFolders.begin(), m_modFolders.end(),
                   [&folderId](const ModFolder& folder) {
                     return folder.id == folderId;
                   });
  if (folderIt == m_modFolders.end())
    return false;

  const auto previousName = folderIt->name;
  folderIt->name = folderName.toStdString();
  if (saveToStore())
    return true;

  folderIt->name = previousName;
  return false;
}

bool ModsIndex::addModToFolder(const std::string& modId,
                               const std::string& folderId) {
  const auto folderIt =
      std::find_if(m_modFolders.begin(), m_modFolders.end(),
                   [&folderId](const ModFolder& folder) {
                     return folder.id == folderId;
                   });
  const LayoutItem modItem{LayoutItem::Type::Mod, modId};
  const auto layoutIt =
      std::find(m_layoutOrder.begin(), m_layoutOrder.end(), modItem);
  const bool modExists =
      std::any_of(m_modsList.begin(), m_modsList.end(),
                  [&modId](const Mod& mod) { return mod.id == modId; });
  if (folderIt == m_modFolders.end() || layoutIt == m_layoutOrder.end() ||
      !modExists) {
    return false;
  }

  const auto layoutIndex =
      static_cast<std::size_t>(std::distance(m_layoutOrder.begin(), layoutIt));
  m_layoutOrder.erase(layoutIt);
  folderIt->modIds.push_back(modId);
  if (saveToStore())
    return true;

  folderIt->modIds.pop_back();
  m_layoutOrder.insert(m_layoutOrder.begin() +
                           static_cast<std::ptrdiff_t>(layoutIndex),
                       modItem);
  return false;
}

bool ModsIndex::removeModFromFolder(const std::string& modId) {
  const auto folderIt =
      std::find_if(m_modFolders.begin(), m_modFolders.end(),
                   [&modId](const ModFolder& folder) {
                     return std::find(folder.modIds.begin(),
                                      folder.modIds.end(), modId) !=
                            folder.modIds.end();
                   });
  const bool modExists =
      std::any_of(m_modsList.begin(), m_modsList.end(),
                  [&modId](const Mod& mod) { return mod.id == modId; });
  if (folderIt == m_modFolders.end() || !modExists)
    return false;

  const LayoutItem folderItem{LayoutItem::Type::Folder, folderIt->id};
  const auto layoutIt =
      std::find(m_layoutOrder.begin(), m_layoutOrder.end(), folderItem);
  if (layoutIt == m_layoutOrder.end())
    return false;

  auto previousFolders = m_modFolders;
  auto previousOrder = m_layoutOrder;
  const auto layoutIndex =
      static_cast<std::size_t>(std::distance(m_layoutOrder.begin(), layoutIt));
  std::erase(folderIt->modIds, modId);
  const bool folderRemains = !folderIt->modIds.empty();
  if (!folderRemains) {
    m_modFolders.erase(folderIt);
    m_layoutOrder.erase(layoutIt);
  }
  const auto modItem = LayoutItem{LayoutItem::Type::Mod, modId};
  m_layoutOrder.insert(m_layoutOrder.begin() +
                           static_cast<std::ptrdiff_t>(
                               layoutIndex + (folderRemains ? 1 : 0)),
                       modItem);
  if (saveToStore())
    return true;

  m_modFolders = std::move(previousFolders);
  m_layoutOrder = std::move(previousOrder);
  return false;
}

bool ModsIndex::moveLayoutItem(const LayoutItem& item, const LayoutItem& target,
                               bool insertAfter) {
  const auto itemIt = std::find(m_layoutOrder.begin(), m_layoutOrder.end(), item);
  const auto targetIt =
      std::find(m_layoutOrder.begin(), m_layoutOrder.end(), target);
  if (itemIt == m_layoutOrder.end() || targetIt == m_layoutOrder.end()) {
    qWarning() << "ModsIndex::moveLayoutItem: unknown layout item";
    return false;
  }

  const auto sourceIndex = static_cast<std::size_t>(
      std::distance(m_layoutOrder.begin(), itemIt));
  const auto targetIndex = static_cast<std::size_t>(
      std::distance(m_layoutOrder.begin(), targetIt));
  const auto itemToMove = *itemIt;
  std::size_t destinationIndex = targetIndex + (insertAfter ? 1 : 0);
  if (sourceIndex < destinationIndex)
    --destinationIndex;
  if (sourceIndex == destinationIndex)
    return true;

  auto previousOrder = m_layoutOrder;
  m_layoutOrder.erase(m_layoutOrder.begin() +
                      static_cast<std::ptrdiff_t>(sourceIndex));
  m_layoutOrder.insert(
      m_layoutOrder.begin() + static_cast<std::ptrdiff_t>(destinationIndex),
      itemToMove);
  if (saveToStore())
    return true;

  m_layoutOrder = std::move(previousOrder);
  return false;
}

bool ModsIndex::saveToStore() {
  QMap<QString, QVariant> mods;
  for (const auto& mod : m_modsList) {
    QVariantMap modMap;

    modMap["name"] = QString::fromStdString(mod.name);
    modMap["version"] = QString::fromStdString(mod.version);
    modMap["buildId"] = QString::fromStdString(mod.buildId);
    modMap["path"] = QString::fromStdString(mod.modPath);
    modMap["enableDeveloper"] = mod.enableDeveloper;
    modMap["forceRecompile"] = mod.forceRecompile;
    modMap["onlineId"] = QString::fromStdString(mod.onlineId);
    mods[QString::fromStdString(mod.id)] = modMap;
  }
  m_store->setValue("mods", mods);

  QVariantList savedOrder;
  for (const auto& item : m_layoutOrder)
    savedOrder.append(QString::fromStdString(item.toStorageString()));
  m_store->setValue(STK_MODS_ORDER, savedOrder);

  QVariantList savedFolders;
  for (const auto& folder : m_modFolders) {
    QVariantMap folderMap;
    folderMap["id"] = QString::fromStdString(folder.id);
    folderMap["name"] = QString::fromStdString(folder.name);
    QVariantList modIds;
    for (const auto& modId : folder.modIds)
      modIds.append(QString::fromStdString(modId));
    folderMap["modIds"] = modIds;
    savedFolders.append(folderMap);
  }
  m_store->setValue(STK_MOD_FOLDERS, savedFolders);
  return m_store->save();
}

const ModsIndex::Mod& ModsIndex::getModByID(std::string id) {
  
  auto it = std::find_if(m_modsList.begin(), m_modsList.end(), [&id](const Mod& mod) {
    return mod.id == id;
  });

  if (it != m_modsList.end()) {
    qDebug() << "ModsIndex::getModByID: found" << QString::fromStdString(it->name)
             << "at" << QString::fromStdString(it->modPath);
    return *it;
  } else {
    qWarning() << "ModsIndex::getModByID: mod not found:" << QString::fromStdString(id);
    throw std::runtime_error("Mod with ID " + id + " not found.");
  }
}


ModsIndex::~ModsIndex() { saveToStore(); }

void writeIcons(std::string id, const unsigned char* buffer, int len) {
  qDebug() << "ModsIndex: decoding icon for mod" << QString::fromStdString(id)
           << "size" << len;
  int x,y,comp;
  unsigned char* content = stbi_load_from_memory(buffer, len, &x, &y, &comp, 0);
  
  if (!content) {
    qWarning() << "ModsIndex: failed to decode icon for mod" << QString::fromStdString(id)
               << ":" << stbi_failure_reason();
    throw std::invalid_argument(std::string("Failed to decode image: ") + stbi_failure_reason());
  }
  

  static auto iconsDir = std::filesystem::path(
    QStandardPaths::writableLocation(QStandardPaths::AppDataLocation).toStdString()
  ) / "icons";

  // save the (.png'd) original under {id}.png
  // and a 80x80 downscaled version under {id}.scaled.png

  if (!std::filesystem::exists(iconsDir)) {
    
    std::error_code ec;
    std::filesystem::create_directories(iconsDir, ec);
    if (ec) {
      qWarning() << "ModsIndex: could not create icon directory:" << QString::fromStdString(ec.message());
      throw std::filesystem::filesystem_error("Could not create icon directory", iconsDir, ec);
    }
  }

  std::filesystem::path originalPath = iconsDir / (id + ".png");
  std::filesystem::path scaledPath = iconsDir / (id + ".scaled.png");

  
  if (!stbi_write_png(originalPath.string().c_str(), x, y, comp, content, x * comp)) {
    qWarning() << "ModsIndex: failed to write original icon";
  }
  unsigned char* scaledContent = new unsigned char[80 * 80 * comp];
  stbir_resize_uint8_linear(content, x, y, 0, scaledContent, 80, 80, 0, (stbir_pixel_layout)(comp));
  
  if (!stbi_write_png(scaledPath.string().c_str(), 80, 80, comp, scaledContent, 80 * comp)) {
    qWarning() << "ModsIndex: failed to write scaled icon";
  }

  stbi_image_free(content);
  delete[] scaledContent;
}
void writeIconsFromFile(std::string id, std::string file) {
  
  std::ifstream inputFile(file, std::ios::binary);
  if (!inputFile) {
      qWarning() << "ModsIndex: could not open icon file" << QString::fromStdString(file);
      throw std::runtime_error("Could not open file: " + file);
  }
  auto fileSize = std::filesystem::file_size(file);
  
  std::vector<unsigned char> buffer(fileSize);
  inputFile.read(reinterpret_cast<char*>(buffer.data()), fileSize);
  writeIcons(id, buffer.data(), fileSize);
}

void ModsIndex::updateMod(const Mod& mod, const QString& iconPath) {
  auto it = std::find_if(m_modsList.begin(), m_modsList.end(),
                         [&mod](const Mod& candidate) {
                           return candidate.id == mod.id;
                         });
  if (it == m_modsList.end()) {
    throw std::invalid_argument("Supplied mod of ID " + mod.id + " does not exist.");
  }

  *it = mod;

  if (!iconPath.isEmpty()) {
    QPixmap source(iconPath);
    if (source.isNull()) {
      throw std::invalid_argument("Could not load the selected icon image.");
    }

    QSize squareSize(std::max(source.width(), source.height()),
                     std::max(source.width(), source.height()));
    QPixmap square = source.scaled(squareSize, Qt::KeepAspectRatioByExpanding,
                                   Qt::SmoothTransformation);
    QRect crop((square.width() - std::min(source.width(), source.height())) / 2,
               (square.height() - std::min(source.width(), source.height())) / 2,
               std::min(source.width(), source.height()),
               std::min(source.width(), source.height()));
    square = square.copy(crop);
    square = square.scaled(512, 512, Qt::IgnoreAspectRatio,
                           Qt::SmoothTransformation);

    const auto iconsDir = std::filesystem::path(
      QStandardPaths::writableLocation(QStandardPaths::AppDataLocation).toStdString()
    ) / "icons";
    std::error_code ec;
    std::filesystem::create_directories(iconsDir, ec);
    if (ec) {
      throw std::filesystem::filesystem_error("Could not create icon directory", iconsDir, ec);
    }

    const auto originalPath = iconsDir / (mod.id + ".png");
    const auto scaledPath = iconsDir / (mod.id + ".scaled.png");
    if (!square.save(QString::fromStdString(originalPath.string()), "PNG")) {
      throw std::runtime_error("Could not write the mod icon.");
    }
    const QPixmap scaled = square.scaled(80, 80, Qt::IgnoreAspectRatio,
                                         Qt::SmoothTransformation);
    if (!scaled.save(QString::fromStdString(scaledPath.string()), "PNG")) {
      throw std::runtime_error("Could not write the scaled mod icon.");
    }
  }

  QMap<QString, QVariant> mods;
  for (const auto& storedMod : m_modsList) {
    QVariantMap modMap;
    modMap["name"] = QString::fromStdString(storedMod.name);
    modMap["version"] = QString::fromStdString(storedMod.version);
    modMap["buildId"] = QString::fromStdString(storedMod.buildId);
    modMap["path"] = QString::fromStdString(storedMod.modPath);
    modMap["enableDeveloper"] = storedMod.enableDeveloper;
    modMap["forceRecompile"] = storedMod.forceRecompile;
    modMap["onlineId"] = QString::fromStdString(storedMod.onlineId);
    mods[QString::fromStdString(storedMod.id)] = modMap;
  }
  m_store->setValue("mods", mods);
  m_store->save();
  emit modUpdated(mod);
}

std::string ModsIndex::Mod::getIconPath() const {
  
  const auto iconsDir = std::filesystem::path(
    QStandardPaths::writableLocation(QStandardPaths::AppDataLocation).toStdString()
  ) / "icons";
  const auto iconPath = iconsDir / (id + ".png");
  if (std::filesystem::is_regular_file(iconPath)) {
    return iconPath.string();
  }
  return "qrc:/missing.png";
};

ModsIndex::Mod ModsIndex::installMod(std::filesystem::path path,
                                     const std::string& onlineId,
                                     IconResolver iconResolver) {
  // installMod() may be invoked by a QThreadPool worker. pybind11 objects
  // require an active GIL whenever they are created or destroyed.
  std::string name;
  std::string version;
  std::string buildId;
  const std::string id = generate_uuid_v4();
  bool iconWritten = false;
  std::vector<IconCandidate> iconCandidates;
  std::size_t defaultIconIndex = 0;

  {
    py::gil_scoped_acquire gil;
    auto settings = ProfileSettings::get();
    auto modGameDir = path / "game";
    auto baseGameDir =
        std::filesystem::path(settings->value(STK_BASEPATH).toString().toStdString()) /
        "game";

    auto readGameFile = [&modGameDir, &baseGameDir](const std::string& filepath) {
      return ArchiveReader::readGameFile({modGameDir, baseGameDir}, filepath);
    };
    auto optionsRpyc = readGameFile("options.rpyc");
    if (optionsRpyc.is_none()) {
      qWarning() << "ModsIndex::installMod: options.rpyc not found";
      throw std::runtime_error("Could not find options.rpyc in mod or base game.");
    }

    auto rpycReaderModule = ArchiveReader::rpycReaderModule();
    py::list statements;
    if (ArchiveReader::readGameFile({modGameDir}, "options.rpyc").is_none()) {
      auto baseStatements = rpycReaderModule.attr("get_rpyc_statements")(
          rpycReaderModule.attr("peek_rpyc")(optionsRpyc));
      statements.attr("extend")(baseStatements);
    }
    statements.attr("extend")(ArchiveReader::parseGameScripts({modGameDir}));

#define PYDICT_INIT(...) ({\
    py::dict ret;\
    __VA_ARGS__\
    ret;\
  })
#define PYDICT_ARG(key,value) ret[key] = value;
#define PYLIST_INIT__() PYLIST_INIT_
#define PYLIST_INIT_(i, ...) \
  ret2.append(i);\
  __VA_OPT__(DEFER1(PYLIST_INIT__)()(__VA_ARGS__))
#define PYLIST_INIT(...) ({\
    py::list ret2;\
    EVAL(PYLIST_INIT_(__VA_ARGS__))\
    ret2;\
  })

    py::dict requestedDefines = PYDICT_INIT(
      PYDICT_ARG("config", PYLIST_INIT("name", "window_icon", "version", "save_directory"))
      PYDICT_ARG("build", PYLIST_INIT("name"))
    );
    auto defines = rpycReaderModule.attr("lookup_defines")(statements, requestedDefines)
                        .cast<py::dict>();

    name = defines.contains("config.name")
               ? defines["config.name"].cast<std::string>()
               : "Doki Doki Modding Club!";
    version = defines.contains("config.version")
                  ? defines["config.version"].cast<std::string>()
                  : "1.0.0";
    std::string icon =
        defines.contains("config.window_icon")
            ? defines["config.window_icon"].cast<py::str>().attr("removeprefix")("/")
                  .cast<std::string>()
            : "";
    buildId = defines.contains("build.name")
                  ? defines["build.name"].cast<std::string>()
                  : "DDLC";

    if (!iconResolver) {
      py::object iconContentPy = py::none();
      bool iconFallsBackToBase = false;
      bool usingMenuLogo = false;
      if (settings->value(STK_BASEGAMEID).toString() == "DDLC") {
        auto menuLogoPath = rpycReaderModule.attr("find_menu_logo_path")(statements);
        qDebug() << "ModsIndex::installMod: menu logo path:" << menuLogoPath;
        if (!menuLogoPath.is_none()) {
          auto candidate = py::cast<std::string>(menuLogoPath);
          if (candidate.starts_with("/"))
            candidate.erase(0, 1);
          auto candidateContent = ArchiveReader::readGameFile({modGameDir}, candidate);
          bool candidateFallsBackToBase = false;
          if (candidateContent.is_none()) {
            candidateContent = ArchiveReader::readGameFile({baseGameDir}, candidate);
            candidateFallsBackToBase = !candidateContent.is_none();
          }
          if (!candidateContent.is_none()) {
            icon = std::move(candidate);
            usingMenuLogo = true;
            iconContentPy = std::move(candidateContent);
            iconFallsBackToBase = candidateFallsBackToBase;
          }
        }
      }

      if (!icon.empty() && iconContentPy.is_none()) {
        iconContentPy = ArchiveReader::readGameFile({modGameDir}, icon);
        if (iconContentPy.is_none()) {
          iconContentPy = ArchiveReader::readGameFile({baseGameDir}, icon);
          iconFallsBackToBase = !iconContentPy.is_none();
        }
      }

      if (iconFallsBackToBase && !usingMenuLogo) {
        const auto executableIcon = ExecutableIcon::extractWindowsExecutableIcon(
            path / (buildId + ".exe"));
        if (!executableIcon.isEmpty() &&
            executableIcon.size() <= std::numeric_limits<int>::max()) {
          try {
            writeIcons(id, reinterpret_cast<const unsigned char*>(executableIcon.constData()),
                       static_cast<int>(executableIcon.size()));
            iconWritten = true;
          } catch (const std::exception& error) {
            qWarning() << "ModsIndex::installMod: could not write executable icon for mod"
                       << QString::fromStdString(name) << ":" << error.what();
          }
        }
      }

      if (!iconWritten) {
        if (iconContentPy.is_none()) {
          qWarning() << "ModsIndex::installMod: icon content is null for mod"
                     << QString::fromStdString(name);
        } else {
          std::string_view sv = iconContentPy.cast<py::bytes>();
          const unsigned char* ptr =
              reinterpret_cast<const unsigned char*>(sv.data());
          try {
            writeIcons(id, ptr, static_cast<int>(sv.size()));
          } catch (const std::exception& error) {
            qWarning() << "ModsIndex::installMod: could not write icon for mod"
                       << QString::fromStdString(name) << ":" << error.what();
          }
        }
      }
    } else {
      auto addCandidate = [&iconCandidates](
                              const py::object& content, IconSource source,
                              bool fromBaseGame) -> std::optional<std::size_t> {
        if (content.is_none())
          return std::nullopt;
        const std::string bytes = content.cast<py::bytes>();
        if (bytes.empty() ||
            bytes.size() > static_cast<std::size_t>(std::numeric_limits<int>::max())) {
          return std::nullopt;
        }
        iconCandidates.push_back({
            QByteArray(bytes.data(), static_cast<qsizetype>(bytes.size())),
            source,
            fromBaseGame
        });
        return iconCandidates.size() - 1;
      };

      bool windowIconFallsBackToBase = false;
      std::optional<std::size_t> windowIconIndex;
      if (!icon.empty()) {
        auto windowIconContent = ArchiveReader::readGameFile({modGameDir}, icon);
        if (windowIconContent.is_none()) {
          windowIconContent = ArchiveReader::readGameFile({baseGameDir}, icon);
          windowIconFallsBackToBase = !windowIconContent.is_none();
        }
        windowIconIndex = addCandidate(windowIconContent, IconSource::WindowIcon,
                                       windowIconFallsBackToBase);
      }

      bool usingMenuLogo = false;
      if (settings->value(STK_BASEGAMEID).toString() == "DDLC") {
        auto menuLogoPath = rpycReaderModule.attr("find_menu_logo_path")(statements);
        if (!menuLogoPath.is_none()) {
          auto candidate = py::cast<std::string>(menuLogoPath);
          if (candidate.starts_with("/"))
            candidate.erase(0, 1);
          auto menuLogoContent = ArchiveReader::readGameFile({modGameDir}, candidate);
          bool menuLogoFromBaseGame = false;
          if (menuLogoContent.is_none()) {
            menuLogoContent = ArchiveReader::readGameFile({baseGameDir}, candidate);
            menuLogoFromBaseGame = !menuLogoContent.is_none();
          }
          if (auto menuLogoIndex = addCandidate(
                  menuLogoContent, IconSource::MenuLogo, menuLogoFromBaseGame)) {
            defaultIconIndex = *menuLogoIndex;
            usingMenuLogo = true;
          }
        }
      }

      const auto executableIcon = ExecutableIcon::extractWindowsExecutableIcon(
          path / (buildId + ".exe"));
      if (!executableIcon.isEmpty() &&
          executableIcon.size() <= std::numeric_limits<int>::max()) {
        iconCandidates.push_back({
            executableIcon,
            IconSource::WindowsExecutable,
            false
        });
        if (windowIconFallsBackToBase && !usingMenuLogo)
          defaultIconIndex = iconCandidates.size() - 1;
      }
      if (windowIconIndex && !usingMenuLogo &&
          !(windowIconFallsBackToBase &&
            iconCandidates.size() > *windowIconIndex + 1)) {
        defaultIconIndex = *windowIconIndex;
      }
      if (!iconCandidates.empty() && defaultIconIndex >= iconCandidates.size())
        defaultIconIndex = 0;
    }
  }

  if (iconResolver && !iconCandidates.empty()) {
    if (iconCandidates.size() > 1) {
      if (QCoreApplication::instance() &&
          QThread::currentThread() == QCoreApplication::instance()->thread()) {
        throw std::logic_error(
            "The icon resolver must be used from a worker thread.");
      }
      auto future = iconResolver(iconCandidates, defaultIconIndex);
      future.waitForFinished();
      const auto selectedIndex = future.result();
      if (selectedIndex) {
        if (*selectedIndex >= iconCandidates.size())
          throw std::out_of_range("The icon resolver selected an invalid candidate.");
        defaultIconIndex = *selectedIndex;
      }
    }
    const auto& selectedIcon = iconCandidates.at(defaultIconIndex).imageData;
    try {
      writeIcons(id, reinterpret_cast<const unsigned char*>(selectedIcon.constData()),
                 static_cast<int>(selectedIcon.size()));
    } catch (const std::exception& error) {
      qWarning() << "ModsIndex::installMod: could not write selected icon for mod"
                 << QString::fromStdString(name) << ":" << error.what();
    }
  }

  ModsIndex::Mod mod {
    id,
    name,
    version,
    buildId,
    path.string(),
    false,
    false,
    onlineId
  };
  m_modsList.push_back(mod);
  m_layoutOrder.push_back({LayoutItem::Type::Mod, mod.id});

  emit modInstalled(mod);
  return mod;
}


ModsIndex::Mod ModsIndex::installMod(const Mod& mod) {
  const auto id = generate_uuid_v4();

  // copy icons images under the new id
  auto iconsDir = std::filesystem::path(
    QStandardPaths::writableLocation(QStandardPaths::AppDataLocation).toStdString()
  ) / "icons";
  auto originalIcon = iconsDir / (mod.id + ".png");
  auto scaledIcon = iconsDir / (mod.id + ".scaled.png");
  auto newOriginalIcon = iconsDir / (id + ".png");
  auto newScaledIcon = iconsDir / (id + ".scaled.png");
  std::error_code ec;
  std::filesystem::copy_file(originalIcon, newOriginalIcon, std::filesystem::copy_options::overwrite_existing, ec);
  if (ec) qWarning() << "ModsIndex::installMod: could not copy original icon:" << QString::fromStdString(ec.message());
  ec.clear();
  std::filesystem::copy_file(scaledIcon, newScaledIcon, std::filesystem::copy_options::overwrite_existing, ec);
  if (ec) qWarning() << "ModsIndex::installMod: could not copy scaled icon:" << QString::fromStdString(ec.message());

  Mod newMod = mod;
  newMod.id = id;
  newMod.name += " (Copy)";
  m_modsList.push_back(newMod);
  m_layoutOrder.push_back({LayoutItem::Type::Mod, newMod.id});
  emit modInstalled(newMod);
  return newMod;
}

void ModsIndex::removeMod(Mod& mod) {
  const auto modId = mod.id;
  auto i = std::find(m_modsList.begin(), m_modsList.end(), mod);
  if (i == m_modsList.end()) {
    qWarning() << "ModsIndex::removeMod: mod not found:" << QString::fromStdString(mod.id);
    throw std::invalid_argument("Supplied mod of ID " + mod.id + " does not exist.");
  }
  m_modsList.erase(i);
  removeModFromRecentlyPlayed(modId);
  for (auto& folder : m_modFolders) {
    std::erase(folder.modIds, modId);
  }
  std::erase_if(m_layoutOrder, [&modId](const LayoutItem& item) {
    return item.type == LayoutItem::Type::Mod && item.id == modId;
  });
  std::vector<std::string> removedFolderIds;
  for (const auto& folder : m_modFolders) {
    if (folder.modIds.empty())
      removedFolderIds.push_back(folder.id);
  }
  std::erase_if(m_layoutOrder, [&removedFolderIds](const LayoutItem& item) {
    return item.type == LayoutItem::Type::Folder &&
           std::find(removedFolderIds.begin(), removedFolderIds.end(),
                     item.id) != removedFolderIds.end();
  });
  std::erase_if(m_modFolders, [](const ModFolder& folder) {
    return folder.modIds.empty();
  });

  // delete the icons
  auto iconsDir = std::filesystem::path(
    QStandardPaths::writableLocation(QStandardPaths::AppDataLocation).toStdString()
  ) / "icons";
  auto originalIcon = iconsDir / (modId + ".png");
  auto scaledIcon = iconsDir / (modId + ".scaled.png");
  std::error_code ec;
  std::filesystem::remove(originalIcon, ec);
  if (ec) qWarning() << "ModsIndex::removeMod: could not remove original icon:" << QString::fromStdString(ec.message());
  ec.clear();
  std::filesystem::remove(scaledIcon, ec);
  if (ec) qWarning() << "ModsIndex::removeMod: could not remove scaled icon:" << QString::fromStdString(ec.message());
  
  // If the mod is stored inside the launcher's storage, 
  // check if the remaining installed mods also points to the same directory,
  // and only also delete it when none do

  QSettings settings;
  auto modPath = std::filesystem::path(mod.modPath);
  if (modPath.string().find(settings.value(GSTK_STORAGE_PATH).toString().toStdString()) == 0) {
    bool anyOtherModUsesSamePath = std::any_of(m_modsList.begin(), m_modsList.end(), [&modPath](const Mod& otherMod) {
      return std::filesystem::path(otherMod.modPath) == modPath;
    });
    if (!anyOtherModUsesSamePath) {
      std::filesystem::remove_all(modPath, ec);
      if (ec) qWarning() << "ModsIndex::removeMod: could not remove mod directory:" << QString::fromStdString(ec.message());
    }
  }

  if (!saveToStore())
    qWarning() << "ModsIndex::removeMod: could not save mod list and folders";
  emit modRemoved(QString::fromStdString(modId));
}


void ModsIndex::addModToRecentlyPlayed(const std::string& id) {
  
  auto qid = QString::fromStdString(id);
  auto list = m_store->value(STK_RECENTLIST, QVariantList()).toList();

  if (list.contains(qid)) {
    list.removeAll(qid);
  }
  if (list.size() >= 10) {
    list.removeLast();
  }
  list.prepend(qid);
  m_store->setValue(STK_RECENTLIST, list);
  
  emit recentlyPlayedUpdated();
}

void ModsIndex::removeModFromRecentlyPlayed(const std::string& id) {
  
  auto qid = QString::fromStdString(id);
  auto list = m_store->value(STK_RECENTLIST, QVariantList()).toList();

  if (list.contains(qid)) {
    list.removeAll(qid);
    m_store->setValue(STK_RECENTLIST, list);
    emit recentlyPlayedUpdated();
  }
}
const std::vector<ModsIndex::Mod>& ModsIndex::getRecentlyPlayed() {
  
  static std::vector<Mod> recentlyPlayed;
  recentlyPlayed.clear();

  auto list = m_store->value(STK_RECENTLIST, QVariantList()).toList();
  

  for (const auto& idVariant : list) {
    QString id = idVariant.toString();
    auto it = std::find_if(m_modsList.begin(), m_modsList.end(), [&id](const Mod& mod) {
      return QString::fromStdString(mod.id) == id;
    });
    if (it != m_modsList.end()) {
      recentlyPlayed.push_back(*it);
    } else {
      qWarning() << "ModsIndex::recent: skipping missing mod" << id;
    }
  }
  

  return recentlyPlayed;
}

std::optional<ModsIndex::Mod::PlaytimePair> ModsIndex::Mod::getPlaytime() const {
  const QString qSavedir = QString("%1/saves/%2")
                               .arg(QStandardPaths::writableLocation(
                                        QStandardPaths::AppDataLocation),
                                    this->id);

  const std::filesystem::path filePath =
      std::filesystem::path(qSavedir.toStdString()) / ".mvc_playtime";
  qDebug() << "ModsIndex::playtime: reading" << QString::fromStdString(filePath.string())
           << "for mod" << QString::fromStdString(id);

  std::ifstream file(filePath);
  if (!file.is_open()) {
    
    return std::nullopt;
  }

  long long rawSeconds = 0;
  long long activeSeconds = 0;

  if (file >> rawSeconds >> activeSeconds) {
    qDebug() << "ModsIndex::playtime: mod" << QString::fromStdString(id)
             << "raw seconds" << rawSeconds << "active seconds" << activeSeconds;
    return std::make_pair(std::chrono::seconds(rawSeconds),
                          std::chrono::seconds(activeSeconds));
  }

  qWarning() << "ModsIndex::playtime: malformed playtime file" << QString::fromStdString(filePath.string());
  return std::nullopt;
}
