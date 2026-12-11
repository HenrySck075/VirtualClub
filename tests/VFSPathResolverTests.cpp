#include "vfs/VFSPathResolver.hpp"
#include "VFSPathResolverTests.hpp"
#include "utils/ProfileSettings.hpp"
#include "vfs/vfs.hpp"
#include "consts.hpp"
#include "utils/macros.h"

#ifndef QT_TESTCASE_SOURCEDIR
#define QT_TESTCASE_SOURCEDIR "."
#endif

#include <QDir>
#include <QTemporaryDir>
#include <QSettings>
#include <QtTest>

#include <fstream>

void VFSPathResolverTests::modOverridesBaseAndWriteUsesDelta() {
  QTemporaryDir temp;
  QVERIFY(temp.isValid());
  const auto root = std::filesystem::path(temp.path().toStdString());
  std::filesystem::create_directories(root / "base/game");
  std::filesystem::create_directories(root / "mod/game");
  std::filesystem::create_directories(root / "delta/content");
  std::ofstream(root / "base/game/shared.rpy") << "base";
  std::ofstream(root / "mod/game/shared.rpy") << "mod";

  VFSPathResolver resolver(root / "base", root / "mod", root / "delta",
                           root / "launcher", "test-mod", true);
  QCOMPARE(resolver.getPath("/game/shared.rpy"),
           (root / "mod/game/shared.rpy").string());
  QCOMPARE(resolver.getPath("/game/shared.rpy", true),
           (root / "delta/content/game/shared.rpy").string());
}

void VFSPathResolverTests::baseIsFallback() {
  QTemporaryDir temp;
  QVERIFY(temp.isValid());
  const auto root = std::filesystem::path(temp.path().toStdString());
  std::filesystem::create_directories(root / "base/game");
  std::filesystem::create_directories(root / "mod/game");
  std::ofstream(root / "base/game/base-only.rpy") << "base";

  VFSPathResolver resolver(root / "base", root / "mod", root / "delta",
                           root / "launcher", "test-mod", true);
  QCOMPARE(resolver.getPath("/game/base-only.rpy"),
           (root / "base/game/base-only.rpy").string());
}

void VFSPathResolverTests::libUsesModOrBaseEngine() {
  QTemporaryDir temp;
  QVERIFY(temp.isValid());
  const auto root = std::filesystem::path(temp.path().toStdString());
  std::filesystem::create_directories(root / "base/lib");
  std::filesystem::create_directories(root / "mod/lib");
  std::ofstream(root / "base/lib/pythonw") << "base engine";
  std::ofstream(root / "mod/lib/mod-only") << "mod engine";

  VFSPathResolver modEngine(root / "base", root / "mod", root / "delta",
                            root / "launcher", "test-mod", true);
  QCOMPARE(modEngine.getPath("/lib/pythonw"),
           (root / "mod/lib/pythonw").string());
  QCOMPARE(modEngine.getPath("/lib/mod-only"),
           (root / "mod/lib/mod-only").string());
#ifdef _WIN32
  QCOMPARE(modEngine.getPath("/LIB/pythonw"),
           (root / "mod/LIB/pythonw").string());
#endif

  VFSPathResolver baseEngine(root / "base", root / "mod", root / "delta",
                             root / "launcher", "test-mod", false);
  QCOMPARE(baseEngine.getPath("/lib/pythonw"),
           (root / "base/lib/pythonw").string());
}

void VFSPathResolverTests::enginePathsBypassDelta() {
  QTemporaryDir temp;
  QVERIFY(temp.isValid());
  const auto root = std::filesystem::path(temp.path().toStdString());
  std::filesystem::create_directories(root / "mod/lib");
  std::filesystem::create_directories(root / "mod/renpy");
  std::filesystem::create_directories(root / "delta/content/lib");
  std::filesystem::create_directories(root / "delta/content/renpy");
  std::ofstream(root / "mod/lib/engine-file") << "mod engine";
  std::ofstream(root / "mod/renpy/module.py") << "mod renpy";
  std::ofstream(root / "delta/content/lib/engine-file") << "delta engine";
  std::ofstream(root / "delta/content/renpy/module.py") << "delta renpy";

  VFSPathResolver resolver(root / "base", root / "mod", root / "delta",
                           root / "launcher", "test-mod", true);
  QCOMPARE(resolver.getPath("/lib/engine-file"),
           (root / "mod/lib/engine-file").string());
  QCOMPARE(resolver.getPath("/lib/engine-file", true),
           (root / "mod/lib/engine-file").string());
  QCOMPARE(resolver.getPath("/renpy/module.py"),
           (root / "mod/renpy/module.py").string());
  QCOMPARE(resolver.getPath("/renpy/module.py", true),
           (root / "mod/renpy/module.py").string());
  QCOMPARE(resolver.getReadLayers("/lib/engine-file").size(), std::size_t{1});
  QCOMPARE(resolver.getReadLayers("/renpy/module.py").size(), std::size_t{2});
  QCOMPARE(resolver.getPath("/library/ordinary-file", true),
           (root / "delta/content/library/ordinary-file").string());
}

void VFSPathResolverTests::launcherPatchOverridesAllLayers() {
  QTemporaryDir temp;
  QVERIFY(temp.isValid());
  const auto root = std::filesystem::path(temp.path().toStdString());
  std::filesystem::create_directories(root / "launcher/assets/patches/game");
  std::ofstream(root / "launcher/assets/patches/game/patched.rpy") << "patch";

  VFSPathResolver resolver(root / "base", root / "mod", root / "delta",
                           root / "launcher", "test-mod", true);
  QCOMPARE(resolver.getPath("/game/_launcher_patches/game/patched.rpy"),
           (root / "launcher/assets/patches/game/patched.rpy").string());
}

void VFSPathResolverTests::readLayersCentralizeLayerPaths() {
  QTemporaryDir temp;
  QVERIFY(temp.isValid());
  const auto root = std::filesystem::path(temp.path().toStdString());

  VFSPathResolver resolver(root / "base", root / "mod", root / "delta",
                           root / "launcher", "test-mod", false);
  const auto layers = resolver.getReadLayers("/lib/pythonw");
  QCOMPARE(layers.size(), std::size_t{1});
  QCOMPARE(layers[0].path, root / "base/lib/pythonw");

  const auto patchLayers =
    resolver.getReadLayers("/game/_launcher_patches/fix.rpy");
  QCOMPARE(patchLayers.size(), std::size_t{4});
  QCOMPARE(patchLayers[0].path,
           root / "launcher/assets/patches/fix.rpy");
  QCOMPARE(patchLayers[1].path,
           root / "delta/content/game/_launcher_patches/fix.rpy");
  QCOMPARE(patchLayers[2].path, root / "mod/game/_launcher_patches/fix.rpy");
  QCOMPARE(patchLayers[3].path, root / "base/game/_launcher_patches/fix.rpy");
}

void VFSPathResolverTests::mountAndUnmount() {
#ifndef MVC_VFS_AVAILABLE
  QSKIP("VFS mounting is not available on this platform.");
#else
  QTemporaryDir storage;
  QVERIFY(storage.isValid());

  const QString sourceRoot = QString::fromUtf8(QT_TESTCASE_SOURCEDIR);
  const QString basePath = QDir::cleanPath(
    QString("%1/tests/subject/base").arg(sourceRoot));
  const QString modPath = QDir::cleanPath(
    QString("%1/tests/subject/mod").arg(sourceRoot));
  const QString launcherRoot = QDir::cleanPath(sourceRoot);

  auto profile = ProfileSettings::getOf("test");
  profile->setValue(STK_BASEPATH, basePath);
  profile->save();

  QSettings settings;
  settings.setValue(GSTK_STORAGE_PATH, storage.path());

  ModsIndex::Mod mod {
    "mount-test",
    "Mount Test",
    "1.0",
    "DDLC",
    modPath.toStdString(),
    false,
    false
  };

  VFSInstance vfs(launcherRoot, mod);
  QVERIFY(vfs.mount());
  QVERIFY(!vfs.mountPath().isEmpty());
  QVERIFY(QDir(vfs.mountPath()).exists());

  vfs.unmount();
  QVERIFY(!QDir(vfs.mountPath()).exists());
#endif
}
