#ifndef SCREENS_Mods_H
#define SCREENS_Mods_H

#include "../utils/ModIndex.hpp"
#include "../ui/Router.hpp"
#include <QWidget>
#include <QStackedWidget>
#include <QLabel>
#include <QSoundEffect>

class ModIconWidget;
class ModIconGridWidget;
class QMenu;
class ModsScreen : public QWidget {
  Q_OBJECT
  ModIconGridWidget* m_modIconGrid = nullptr;
  QWidget* m_listContentPlaceholder = nullptr;
  QStackedWidget* m_listContentStack = nullptr;

  QStackedWidget* m_headerContentStack = nullptr;
  QWidget* m_headerContent = nullptr;
  QWidget* m_headerContentMultiselect = nullptr;
  QLabel* m_modsCountLabel = nullptr;
  QWidget* m_createFolderButton = nullptr;

  Router* m_router = nullptr;

public:
  explicit ModsScreen(Router* router, QWidget *parent = nullptr);
  void onAddModButtonClicked();
private:
  void addModItem(ModsIndex::Mod mod);
  void removeModItem(QString modId);
  void rebuildModItems();
  ModIconWidget* createModIcon(const ModsIndex::Mod& mod, QWidget* parent,
                               QWidget* folderPopup = nullptr);
  void createFolderFromSelection();
  void showFolderPopup(const ModsIndex::ModFolder& folder,
                       ModIconWidget* folderIcon);
  void handleModMoveRequest(const QString& itemRef, const QString& targetRef,
                            bool insertAfter);
  void handleModDropOutOfFolder(const QString& modId, QWidget* sourceWidget);
  void openModInfo(const ModsIndex::Mod& mod);

  void updateModsListDisplay();

  void updateModsCountLabel();

  void enableMultiselectToolbar(bool enable);
  void onItemSelected(bool s);
};

#endif
