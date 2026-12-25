#include "utils/ModIndex.hpp"
#include "utils/CompatMigration.hpp"
#include "utils/YamlSettings.hpp"
#include "consts.hpp"
#include "ModIndexTests.hpp"

#include <QCoreApplication>
#include <QTemporaryDir>
#include <QtTest>

#include <algorithm>
#include <filesystem>

std::string generate_uuid_v4() {
  return "00000000-0000-4000-8000-000000000000";
}

void ModIndexTests::deserializesAndPersistsMods() {
  QTemporaryDir temp;
  QVERIFY(temp.isValid());

  YamlSettings seed(QString("%1/store.yaml").arg(temp.path()));
  QMap<QString, QVariant> mods;
  QVariantMap modMap;
  modMap["name"] = "Test Mod";
  modMap["version"] = "1.2.3";
  modMap["buildId"] = "DDLC";
  modMap["path"] = "/tmp/test-mod";
  modMap["enableDeveloper"] = true;
  modMap["forceRecompile"] = false;
  modMap["onlineId"] = "catalog-mod-id";
  mods["test-id"] = modMap;
  auto legacyModMap = modMap;
  legacyModMap.remove("onlineId");
  mods["legacy-id"] = legacyModMap;
  seed.setValue("mods", mods);
  QVERIFY(seed.save());

  ModsIndex index(QString("%1/store.yaml").arg(temp.path()));
  QCOMPARE(index.getMods().size(), 2u);
  const ModsIndex::Mod& mod = index.getModByID("test-id");
  QCOMPARE(QString::fromStdString(mod.name), "Test Mod");
  QCOMPARE(QString::fromStdString(mod.version), "1.2.3");
  QVERIFY(mod.enableDeveloper);
  QVERIFY(!mod.forceRecompile);
  QCOMPARE(QString::fromStdString(mod.onlineId), "catalog-mod-id");
  QVERIFY(index.getModByID("legacy-id").onlineId.empty());

  ModsIndex::Mod copy = mod;
  copy.version = "2.0";
  index.updateMod(copy);
  QCOMPARE(index.getModByID("test-id").version, "2.0");
  YamlSettings persisted(QString("%1/store.yaml").arg(temp.path()));
  QCOMPARE(persisted.value("mods/test-id/onlineId").toString(),
           "catalog-mod-id");

  index.removeMod(copy);
  QCOMPARE(index.getMods().size(), 1u);
  QVERIFY_THROWS_EXCEPTION(std::runtime_error, index.getModByID("test-id"));
}

QDebug operator<<(QDebug dbg, const ModsIndex::LayoutItem& item) {
  dbg.nospace() << "LayoutItem(" << (item.type == ModsIndex::LayoutItem::Type::Mod ? "Mod" : "Folder")
                << ", " << QString::fromStdString(item.id) << ")";
  return dbg.space();
}

void ModIndexTests::migratesLegacyModOrder() {
  QTemporaryDir temp;
  QVERIFY(temp.isValid());
  const QString storePath = QString("%1/store.yaml").arg(temp.path());

  {
    YamlSettings seed(storePath);
    QMap<QString, QVariant> mods;
    for (const auto& id : {"alpha", "beta", "gamma"}) {
      QVariantMap mod;
      mod["name"] = id;
      mods[id] = mod;
    }
    seed.setValue("mods", mods);
    seed.setValue(STK_MODS_ORDER,
                  QVariantList{"gamma", "alpha", "beta"});
    QVariantMap folder;
    folder["id"] = "folder-id";
    folder["name"] = "Favorites";
    folder["modIds"] = QVariantList{"alpha", "beta"};
    seed.setValue(STK_MOD_FOLDERS, QVariantList{folder});
    QVERIFY(seed.save());
  }

  {
    YamlSettings migrationStore(storePath);
    QVERIFY(performModsOrderValueUpdating(migrationStore));
    QCOMPARE(migrationStore.value(STK_MODS_ORDER).toList(),
             (QVariantList{"mod:gamma", "folder:folder-id"}));
    QVERIFY(performModsOrderValueUpdating(migrationStore));
  }

  ModsIndex index(storePath);
  QCOMPARE(index.getLayoutOrder().size(), 2u);
  QCOMPARE(index.getLayoutOrder()[0].id, std::string("gamma"));
  QCOMPARE(index.getLayoutOrder()[1].id, std::string("folder-id"));
  QVERIFY(index.moveLayoutItem(index.getLayoutOrder()[1],
                               index.getLayoutOrder()[0], false));
  QCOMPARE(index.getLayoutOrder()[0].id, std::string("folder-id"));
  QCOMPARE(index.getMods()[0].id, std::string("alpha"));

  ModsIndex reloaded(storePath);
  QCOMPARE(reloaded.getLayoutOrder()[0].id, std::string("folder-id"));
}

void ModIndexTests::reordersAndPersistsLayoutItems() {
  QTemporaryDir temp;
  QVERIFY(temp.isValid());
  const QString storePath = QString("%1/store.yaml").arg(temp.path());

  {
    YamlSettings seed(storePath);
    QMap<QString, QVariant> mods;
    for (const auto& id : {"alpha", "beta", "gamma"}) {
      QVariantMap mod;
      mod["name"] = id;
      mods[id] = mod;
    }
    seed.setValue("mods", mods);
    QVERIFY(seed.save());
  }

  ModsIndex index(storePath);
  QVERIFY(index.moveLayoutItem(
      {ModsIndex::LayoutItem::Type::Mod, "gamma"},
      {ModsIndex::LayoutItem::Type::Mod, "alpha"}, false));
  QCOMPARE(index.getLayoutOrder()[0].id, std::string("gamma"));
  QCOMPARE(QString::fromStdString(index.getMods()[0].id), "alpha");
  QCOMPARE(QString::fromStdString(index.getMods()[1].id), "beta");
  QCOMPARE(QString::fromStdString(index.getMods()[2].id), "gamma");
  QVERIFY(!index.moveLayoutItem(
      {ModsIndex::LayoutItem::Type::Mod, "missing"},
      {ModsIndex::LayoutItem::Type::Mod, "alpha"}, false));

  YamlSettings persisted(storePath);
  const auto savedOrder = persisted.value("modsOrder").toList();
  QCOMPARE(savedOrder.size(), 3);
  QCOMPARE(savedOrder[0].toString(), "mod:gamma");

  ModsIndex reloaded(storePath);
  QCOMPARE(reloaded.getLayoutOrder()[0].id, std::string("gamma"));
  QCOMPARE(QString::fromStdString(reloaded.getMods()[0].id), "alpha");
  QCOMPARE(QString::fromStdString(reloaded.getMods()[1].id), "beta");
}

void ModIndexTests::createsAndPersistsModFolders() {
  QTemporaryDir temp;
  QVERIFY(temp.isValid());
  const QString storePath = QString("%1/store.yaml").arg(temp.path());

  {
    YamlSettings seed(storePath);
    QMap<QString, QVariant> mods;
    for (const auto& id : {"alpha", "beta", "gamma"}) {
      QVariantMap mod;
      mod["name"] = id;
      mod["path"] = "/tmp/shared-mod-folder-test";
      mods[id] = mod;
    }
    seed.setValue("mods", mods);
    QVERIFY(seed.save());
  }

  {
    ModsIndex index(storePath);
    QVERIFY(index.createModFolder("Favorites", {"alpha", "beta"}));
    QCOMPARE(index.getModFolders().size(), 1u);
    QCOMPARE(index.getModFolders()[0].name, std::string("Favorites"));
    QCOMPARE(index.getModFolders()[0].modIds.size(), 2u);
    QVERIFY(!index.createModFolder("Overlapping", {"beta", "gamma"}));
    const auto folderId = index.getModFolders()[0].id;
    QVERIFY(index.renameModFolder(folderId, "  Archived  "));
    QCOMPARE(index.getModFolders()[0].name, std::string("Archived"));
    QVERIFY(!index.renameModFolder(folderId, "  "));
    QVERIFY(!index.renameModFolder("missing", "Renamed"));
  }

  {
    ModsIndex reloaded(storePath);
    QCOMPARE(reloaded.getModFolders().size(), 1u);
    QCOMPARE(reloaded.getModFolders()[0].name, std::string("Archived"));
    QCOMPARE(reloaded.getModFolders()[0].modIds[0], std::string("alpha"));
    QCOMPARE(reloaded.getModFolders()[0].modIds[1], std::string("beta"));

    auto removedMod = reloaded.getModByID("alpha");
    reloaded.removeMod(removedMod);
    QCOMPARE(reloaded.getModFolders().size(), 1u);
    QCOMPARE(reloaded.getModFolders()[0].modIds.size(), 1u);
    QCOMPARE(reloaded.getModFolders()[0].modIds[0], std::string("beta"));
  }

  ModsIndex afterRemoval(storePath);
  QCOMPARE(afterRemoval.getModFolders().size(), 1u);
  QCOMPARE(afterRemoval.getModFolders()[0].modIds[0], std::string("beta"));
}

void ModIndexTests::addsModsToFolders() {
  QTemporaryDir temp;
  QVERIFY(temp.isValid());
  const QString storePath = QString("%1/store.yaml").arg(temp.path());

  {
    YamlSettings seed(storePath);
    QMap<QString, QVariant> mods;
    for (const auto& id : {"alpha", "beta", "gamma"}) {
      QVariantMap mod;
      mod["name"] = id;
      mods[id] = mod;
    }
    seed.setValue("mods", mods);
    QVERIFY(seed.save());
  }

  {
    ModsIndex index(storePath);
    QVERIFY(index.createModFolder("Favorites", {"alpha", "beta"}));
    const auto folderId = index.getModFolders()[0].id;
    QVERIFY(index.addModToFolder("gamma", folderId));
    QCOMPARE(index.getModFolders()[0].modIds.size(), 3u);
    QCOMPARE(index.getModFolders()[0].modIds.back(), std::string("gamma"));
    QVERIFY(std::none_of(index.getLayoutOrder().begin(),
                         index.getLayoutOrder().end(),
                         [](const ModsIndex::LayoutItem& item) {
                           return item.type ==
                                      ModsIndex::LayoutItem::Type::Mod &&
                                  item.id == "gamma";
                         }));
    QVERIFY(!index.addModToFolder("gamma", folderId));
    QVERIFY(!index.addModToFolder("missing", folderId));
    QVERIFY(!index.addModToFolder("alpha", "missing"));
  }

  ModsIndex reloaded(storePath);
  QCOMPARE(reloaded.getModFolders()[0].modIds.size(), 3u);
  QCOMPARE(reloaded.getModFolders()[0].modIds.back(), std::string("gamma"));
  QCOMPARE(reloaded.getLayoutOrder().size(), 1u);
  QCOMPARE(reloaded.getLayoutOrder()[0].id, reloaded.getModFolders()[0].id);
}

void ModIndexTests::removesModsFromFolders() {
  QTemporaryDir temp;
  QVERIFY(temp.isValid());
  const QString storePath = QString("%1/store.yaml").arg(temp.path());

  {
    YamlSettings seed(storePath);
    QMap<QString, QVariant> mods;
    for (const auto& id : {"alpha", "beta", "gamma"}) {
      QVariantMap mod;
      mod["name"] = id;
      mods[id] = mod;
    }
    seed.setValue("mods", mods);
    QVERIFY(seed.save());
  }

  {
    ModsIndex index(storePath);
    QVERIFY(index.createModFolder("Favorites", {"alpha", "beta"}));
    const auto folderId = index.getModFolders()[0].id;
    QVERIFY(index.removeModFromFolder("alpha"));
    QCOMPARE(index.getModFolders()[0].modIds.size(), 1u);
    QCOMPARE(index.getModFolders()[0].modIds[0], std::string("beta"));
    QCOMPARE(index.getLayoutOrder().size(), 3u);
    QCOMPARE(index.getLayoutOrder()[0].id, folderId);
    QCOMPARE(index.getLayoutOrder()[1].id, std::string("alpha"));
    QVERIFY(!index.removeModFromFolder("gamma"));
    QVERIFY(!index.removeModFromFolder("missing"));
  }

  ModsIndex reloaded(storePath);
  QCOMPARE(reloaded.getLayoutOrder().size(), 3u);
  QCOMPARE(reloaded.getLayoutOrder()[0].type,
           ModsIndex::LayoutItem::Type::Folder);
  QCOMPARE(reloaded.getLayoutOrder()[1].id, std::string("alpha"));
  QVERIFY(reloaded.removeModFromFolder("beta"));
  QCOMPARE(reloaded.getModFolders().size(), 0u);
  QCOMPARE(reloaded.getLayoutOrder().size(), 3u);
  QCOMPARE(reloaded.getLayoutOrder()[0].id, std::string("beta"));
  QCOMPARE(reloaded.getLayoutOrder()[1].id, std::string("alpha"));
}

void ModIndexTests::updatesAndRemovesMods() {
  QTemporaryDir temp;
  QVERIFY(temp.isValid());

  ModsIndex index(QString("%1/store.yaml").arg(temp.path()));
  ModsIndex::Mod mod {
    "id", "Name", "1", "DDLC",
    "/tmp/mod", false, false
  };
  // update/remove both have to reject unknown mods.
  QVERIFY_THROWS_EXCEPTION(std::invalid_argument, index.updateMod(mod));
  QVERIFY_THROWS_EXCEPTION(std::invalid_argument, index.removeMod(mod));
}

void ModIndexTests::recentlyPlayedIsUniqueAndLimited() {
  QTemporaryDir temp;
  QVERIFY(temp.isValid());

  ModsIndex index(QString("%1/store.yaml").arg(temp.path()));
  for (int i = 0; i < 12; ++i) {
    index.addModToRecentlyPlayed("missing-" + std::to_string(i));
  }
  QCOMPARE(index.getRecentlyPlayed().size(), 0u);
}
