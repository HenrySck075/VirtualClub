#ifndef SCREENS_ModInfo_H
#define SCREENS_ModInfo_H

#include <QWidget>
#include <QLabel>
#include <optional>
#include "utils/ModIndex.hpp"
#include "ui/PixmapWidget.hpp"
#include "ui/MESWidgets.hpp"
#include "ui/Router.hpp"

class ModInfoScreen : public QWidget {
  Q_OBJECT
public:
  explicit ModInfoScreen(Router* router, QWidget *parent = nullptr);

  void setDisplayingMod(const ModsIndex::Mod& mod);
signals:
  void backButtonClicked();
  void modUninstalled(std::string modId);
private:
  void onPlayButtonClicked();
  void play(const QString& saveId = "");
  void onOpenModDirClicked();
  void onDeleteButtonClicked();
  void onEditButtonClicked();
  void onRestoreWhiteoutsClicked();
  void updatePlaytimeLabel();

  void setMutationWidgetsEnabled(bool enabled);

  PixmapWidget* m_modIconLabel = nullptr;
  QLabel* m_modNameLabel = nullptr;
  QLabel* m_modVersionLabel = nullptr;
  QLabel* m_modIdLabel = nullptr;
  QLabel* m_playtimeLabel = nullptr;

  Button* m_playButton = nullptr;
  Button* m_playFromSaveButton = nullptr;
  Button* m_deleteButton = nullptr;
  Button* m_editButton = nullptr;

  Button* m_restoreWhiteoutsButton = nullptr;
  Button* m_unmountButton = nullptr;

  Switch* m_developerModeSwitch = nullptr;
  Switch* m_forceRecompileSwitch = nullptr;

  Router* m_router = nullptr;

  std::optional<ModsIndex::Mod> m_mod;

  friend class SaveSelectDialogContent;
};

#endif
