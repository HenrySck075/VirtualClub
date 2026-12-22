#pragma once

#include <QObject>

class ModIndexTests : public QObject {
  Q_OBJECT

private slots:
  void deserializesAndPersistsMods();
  void reordersAndPersistsMods();
  void createsAndPersistsModFolders();
  void updatesAndRemovesMods();
  void recentlyPlayedIsUniqueAndLimited();
};
