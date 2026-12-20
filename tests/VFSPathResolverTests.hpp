#pragma once

#include <QObject>

class VFSPathResolverTests : public QObject {
  Q_OBJECT

private slots:
  void modOverridesBaseAndWriteUsesDelta();
  void baseIsFallback();
  void libUsesModOrBaseEngine();
  void enginePathsBypassDelta();
  void launcherPatchOverridesAllLayers();
  void readLayersCentralizeLayerPaths();
  void standaloneModScriptHidesBaseArchive();
  void whiteoutStoreListsAndRestoresEntries();
  void sharedWhiteoutStoresShareState();
  void mountAndUnmount();
};
