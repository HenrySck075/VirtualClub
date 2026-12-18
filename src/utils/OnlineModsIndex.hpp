#pragma once

#include <chrono>
#include <vector>
#include <QFuture>
#include <QString>
#include <forward_list>


/// This being like a flags enum is solely fot OnlineModIndex,
/// no sane index would mark 2 states of mod statuses simulataneously
enum class ModStatus : uint8_t {
  None         = 0,
  Full         = 1u << 0, // 1
  Demo         = 1u << 1, // 2
  InDev        = 1u << 2, // 4  (Demo release with known active development)
  Discontinued = 1u << 3, // 8
  Active       = 1u << 4, // 16 ({} After Story mods)
  Unspecified  = 1u << 5, // Query filter for mods without a recognized status
};

constexpr ModStatus operator|(ModStatus lhs, ModStatus rhs) noexcept {
  using U = std::underlying_type_t<ModStatus>;
  return static_cast<ModStatus>(static_cast<U>(lhs) | static_cast<U>(rhs));
}

constexpr ModStatus operator&(ModStatus lhs, ModStatus rhs) noexcept {
  using U = std::underlying_type_t<ModStatus>;
  return static_cast<ModStatus>(static_cast<U>(lhs) & static_cast<U>(rhs));
}

constexpr ModStatus operator^(ModStatus lhs, ModStatus rhs) noexcept {
  using U = std::underlying_type_t<ModStatus>;
  return static_cast<ModStatus>(static_cast<U>(lhs) ^ static_cast<U>(rhs));
}

constexpr ModStatus operator~(ModStatus val) noexcept {
  using U = std::underlying_type_t<ModStatus>;
  return static_cast<ModStatus>(~static_cast<U>(val));
}

constexpr ModStatus& operator|=(ModStatus& lhs, ModStatus rhs) noexcept {
  lhs = lhs | rhs;
  return lhs;
}

constexpr ModStatus& operator&=(ModStatus& lhs, ModStatus rhs) noexcept {
  lhs = lhs & rhs;
  return lhs;
}

constexpr ModStatus& operator^=(ModStatus& lhs, ModStatus rhs) noexcept {
  lhs = lhs ^ rhs;
  return lhs;
}

namespace ModStatusCheck {
  // Helper to check if a flag (or combination of flags) is set
  constexpr bool hasFlag(ModStatus value, ModStatus flag) noexcept {
    return (value & flag) == flag;
  }

  // Helper to check if any flags are set
  constexpr bool any(ModStatus value) noexcept {
    using U = std::underlying_type_t<ModStatus>;
    return static_cast<U>(value) != 0;
  }
}


struct OnlineMod {
  struct AlternativeVersion {
    std::string id;

    std::string name;
    std::string url;
  };

  // ID of the mod assigned by the index
  std::string id;

  std::string name;
  std::string description;
  std::string author;
  std::string version;
  ModStatus status;

  std::string imageUrl;
  std::vector<std::string> screenshotImageUrls;

  // Download URL
  std::string url;
  // Other versions
  std::vector<AlternativeVersion> alternativeUrls;

  // Date of the first release
  std::optional<std::chrono::sys_days> creationDate;
  // Date of the latest update of the mod. Should at LEAST be the same as creation date
  std::optional<std::chrono::sys_days> lastUpdated;
};

enum class ListSorting {
  Newest, Oldest, TitleAZ, TitleZA, Author
};
class QNetworkAccessManager;
/// Abstract class to get information about a mod on an online mods index
class OnlineIndex : public QObject {
  Q_OBJECT
  QNetworkAccessManager* m_nm = nullptr;

  /// This list is used by [refresh] to delete the cache of every responses made by this OnlineIndex object.
  std::forward_list<QUrl> m_requestedUrls;
protected:
  QNetworkAccessManager* networkManager() const {return m_nm;}
public:
  struct QueryConfig {
    int page = 0;
    int perPage = 18;
    ListSorting sorting = ListSorting::Newest;
    ModStatus statuses = ModStatus::None;

    std::string searchQuery;
  };
  virtual QFuture<std::vector<OnlineMod>> getMods(QueryConfig config) = 0;
  virtual void refresh();
  virtual int getTotalMods(QueryConfig config) = 0;

  virtual ModStatus statusMap(const std::string& statusStr) const = 0;

  virtual QString displayName() = 0;

  explicit OnlineIndex(QObject* parent = nullptr);
};

/// Subclass for classes getting the entire index at once and does every operation based on that data.
class FullFetchIndex : public OnlineIndex {
  bool m_fetched = false;
  // Mods list in the order of baseSort()
  std::vector<OnlineMod> m_baseModsList;
  std::unordered_map<ListSorting, std::vector<size_t>> m_modsList;
  void createSortedListIfAbsent(ListSorting sorting);
  std::vector<size_t> filterList(
    const std::vector<size_t>& list,
    const QueryConfig& query
  ) const;
  std::vector<OnlineMod> selectList(QueryConfig config);
public:
  virtual ListSorting baseSort() const {return ListSorting::Oldest;}
  QFuture<std::vector<OnlineMod>> getMods(QueryConfig config) override;
  void refresh() override;
  int getTotalMods(QueryConfig config) override;

  virtual QFuture<std::vector<OnlineMod>> fetchMods() = 0;

  explicit FullFetchIndex(QObject* parent = nullptr);
};

///////////////////////////////////////
/// Subclass for dokimods.me
///
/// This one has support for server-side perPage limit but the site sets ?perPage=500 
/// so it basically sends everything anyway and does pagination client-side
///
/// Update: the reason was because the list was sent in TitleZA order... split into several "chunks". or in other words, semi-arbitrary.
/// This endpoint also DOES NOT CACHE. whrer should i report this?
class DokiModsDotMeIndex : public FullFetchIndex {
public:
  QFuture<std::vector<OnlineMod>> fetchMods() override;
  QString displayName() override {return "dokimods.me";}

  ModStatus statusMap(const std::string& statusStr) const override;

  explicit DokiModsDotMeIndex(QObject* parent = nullptr)
    : FullFetchIndex(parent) {};
};


///////////////////////////////////////
/// Subclass for DDMC Mods List 
///
/// sourced from Reddit and mods list spreadsheet snapshot generated as JSON
class DDMCIndex : public FullFetchIndex {
public:
  ListSorting baseSort() const override {return ListSorting::TitleAZ;}
  QFuture<std::vector<OnlineMod>> fetchMods() override;

  ModStatus statusMap(const std::string& statusStr) const override;
  
  QString displayName() override {return "VirtualClub (DDMC)";}

  explicit DDMCIndex(QObject* parent = nullptr)
    : FullFetchIndex(parent) {}
};

///////////////////////////////////////
/// Subclass for Elysium Team (upcoming)
class ElysiumIndex : public OnlineIndex {};
