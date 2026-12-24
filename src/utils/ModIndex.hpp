#ifndef ModIndex_H
#define ModIndex_H

#include <filesystem>
#include <cstddef>
#include <QByteArray>
#include <QFuture>
#include <QObject>
#include <functional>
#include <optional>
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

  struct LayoutItem {
    enum class Type { Mod, Folder };

    Type type;
    std::string id;

    std::string toStorageString() const {
      return (type == Type::Mod ? "mod:" : "folder:") + id;
    }

    static std::optional<LayoutItem> fromStorageString(
        const std::string& value) {
      if (value.starts_with("mod:") && value.size() > 4)
        return LayoutItem{Type::Mod, value.substr(4)};
      if (value.starts_with("folder:") && value.size() > 7)
        return LayoutItem{Type::Folder, value.substr(7)};
      return std::nullopt;
    }

    bool operator==(const LayoutItem& other) const = default;
  };

  enum class IconSource {
    WindowIcon,
    MenuLogo,
    WindowsExecutable
  };

  struct IconCandidate {
    QByteArray imageData;
    IconSource source;
    bool fromBaseGame = false;
  };

  using IconResolver = std::function<QFuture<std::optional<std::size_t>>(
      const std::vector<IconCandidate>& candidates,
      std::size_t defaultIndex)>;

private:
  std::shared_ptr<YamlSettings> m_store;
  std::vector<Mod> m_modsList;
  std::vector<ModFolder> m_modFolders;
  std::vector<LayoutItem> m_layoutOrder;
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
  const std::vector<LayoutItem>& getLayoutOrder() const;
  bool createModFolder(const std::string& name,
                       const std::vector<std::string>& modIds);
  bool addModToFolder(const std::string& modId, const std::string& folderId);
  bool removeModFromFolder(const std::string& modId);
  bool renameModFolder(const std::string& folderId, const std::string& name);
  bool moveLayoutItem(const LayoutItem& item, const LayoutItem& target,
                      bool insertAfter);
  // Install a mod from a directory.
  Mod installMod(std::filesystem::path path, const std::string& onlineId = {},
                 IconResolver iconResolver = {});
  // Install a mod with metadata from another mod. or copy
  Mod installMod(const Mod& mod);
  void updateMod(const Mod& mod, const QString& iconPath = {});
  void removeMod(Mod& mod);
  const Mod& getModByID(std::string id);
};

Q_DECLARE_METATYPE(ModsIndex::Mod)

#endif
