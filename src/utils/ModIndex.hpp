#ifndef ModIndex_H
#define ModIndex_H

#include <filesystem>
#include <QObject>
#include <string>
#include <vector>
#include "utils/YamlSettings.hpp"

class ModsIndex : public QObject {
  Q_OBJECT

public:
  struct Mod {
    std::string id;
    std::string name;
    std::string version;
    std::string buildId;

    std::string modPath;

    bool enableDeveloper;
    bool forceRecompile;
    std::string onlineId;

    std::string getIconPath() const;

    using PlaytimePair = std::pair<std::chrono::seconds, std::chrono::seconds>;

    std::optional<PlaytimePair> getPlaytime() const;

    bool operator==(const Mod& other) const = default;
  };

  struct ModFolder {
    std::string id;
    std::string name;
    std::vector<std::string> modIds;
  };

private:
  std::shared_ptr<YamlSettings> m_store;
  std::vector<Mod> m_modsList;
  std::vector<ModFolder> m_modFolders;
  bool saveToStore();

public:
  explicit ModsIndex(const QString &path);
  ModsIndex() = delete;

  ~ModsIndex();
  static std::shared_ptr<ModsIndex> get();

  void addModToRecentlyPlayed(const std::string& id);
  void removeModFromRecentlyPlayed(const std::string& id);
  const std::vector<Mod>& getRecentlyPlayed();

signals:
  void recentlyPlayedUpdated();
  void modInstalled(Mod mod);
  void modUpdated(Mod mod);
  void modRemoved(QString modId);

public:
  const std::vector<Mod>& getMods();
  const std::vector<ModFolder>& getModFolders() const;
  bool createModFolder(const std::string& name,
                       const std::vector<std::string>& modIds);
  bool moveMod(const std::string& modId, std::size_t newIndex);
  // Install a mod from a directory.
  Mod installMod(std::filesystem::path path, const std::string& onlineId = {});
  // Install a mod with metadata from another mod. or copy
  Mod installMod(const Mod& mod);
  void updateMod(const Mod& mod, const QString& iconPath = {});
  void removeMod(Mod& mod);
  const Mod& getModByID(std::string id);
};

Q_DECLARE_METATYPE(ModsIndex::Mod)

#endif
