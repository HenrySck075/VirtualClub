#pragma once

#include <QObject>

class ModIndexTests : public QObject {
  Q_OBJECT

private slots:
  void deserializesAndPersistsMods();
  void migratesLegacyModOrder();
  void reordersAndPersistsLayoutItems();
  void createsAndPersistsModFolders();
  void addsModsToFolders();
  void removesModsFromFolders();
  void updatesAndRemovesMods();
  void recentlyPlayedIsUniqueAndLimited();
};
