#include "CompatMigration.hpp"

#include "consts.hpp"
#include "utils/ModIndex.hpp"
#include "utils/ProfileSingleApp.hpp"
#include "utils/YamlSettings.hpp"

#include <QVariantMap>
#include <algorithm>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace {

bool hasMod(const QVariantMap& mods, const std::string& id) {
  return mods.contains(QString::fromStdString(id));
}

}  // namespace


bool performModsOrderValueUpdating(YamlSettings& store) {
  const auto mods = store.value("mods").toMap();
  const auto folders = store.value(STK_MOD_FOLDERS).toList();
  if (!store.contains(STK_MODS_ORDER)) return true;
  const auto savedOrder = store.value(STK_MODS_ORDER).toList();

  std::unordered_map<std::string, std::string> folderForMod;
  std::vector<std::string> folderIds;
  for (const auto& folderValue : folders) {
    const auto folder = folderValue.toMap();
    const auto folderId = folder.value("id").toString().toStdString();
    if (folderId.empty())
      continue;
    bool hasAssignedMods = false;
    for (const auto& modValue : folder.value("modIds").toList()) {
      const auto modId = modValue.toString().toStdString();
      if (hasMod(mods, modId) &&
          folderForMod.try_emplace(modId, folderId).second) {
        hasAssignedMods = true;
      }
    }
    if (hasAssignedMods &&
        std::find(folderIds.begin(), folderIds.end(), folderId) ==
            folderIds.end())
      folderIds.push_back(folderId);
  }

  const bool hasCurrentFormat =
      !savedOrder.isEmpty() &&
      std::all_of(savedOrder.cbegin(), savedOrder.cend(),
                  [](const QVariant& value) {
                    return ModsIndex::LayoutItem::fromStorageString(
                               value.toString().toStdString())
                        .has_value();
                  });

  QVariantList newOrder;
  std::unordered_set<std::string> emitted;
  const auto append = [&newOrder, &emitted](const ModsIndex::LayoutItem& item) {
    const auto value = item.toStorageString();
    if (emitted.insert(value).second)
      newOrder.append(QString::fromStdString(value));
  };

  if (hasCurrentFormat) {
    for (const auto& value : savedOrder) {
      const auto item = ModsIndex::LayoutItem::fromStorageString(
          value.toString().toStdString());
      if (!item)
        continue;
      if (item->type == ModsIndex::LayoutItem::Type::Mod) {
        if (hasMod(mods, item->id) && !folderForMod.contains(item->id))
          append(*item);
      } else if (std::find(folderIds.begin(), folderIds.end(), item->id) !=
                 folderIds.end()) {
        append(*item);
      }
    }
  } else {
    for (const auto& value : savedOrder) {
      const auto modId = value.toString().toStdString();
      if (!hasMod(mods, modId))
        continue;
      const auto folderIt = folderForMod.find(modId);
      if (folderIt == folderForMod.end()) {
        append({ModsIndex::LayoutItem::Type::Mod, modId});
      } else {
        append({ModsIndex::LayoutItem::Type::Folder, folderIt->second});
      }
    }
  }

  for (auto it = mods.cbegin(); it != mods.cend(); ++it) {
    const auto modId = it.key().toStdString();
    const auto folderIt = folderForMod.find(modId);
    if (folderIt == folderForMod.end())
      append({ModsIndex::LayoutItem::Type::Mod, modId});
    else
      append({ModsIndex::LayoutItem::Type::Folder, folderIt->second});
  }
  for (const auto& folderId : folderIds)
    append({ModsIndex::LayoutItem::Type::Folder, folderId});

  if (newOrder == savedOrder)
    return true;

  store.setValue(STK_MODS_ORDER, newOrder);
  return store.save();
}










bool performCompatMigration() {
  YamlSettings store(QString("profiles/mods/%1.yaml")
                         .arg(ProfileSingleApp::instance()->profileId()));
  return performModsOrderValueUpdating(store);
}
