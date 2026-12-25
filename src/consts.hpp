#ifndef CONSTS_HPP
#define CONSTS_HPP

#include <QColor>
#include <QSoundEffect>

const QColor c_primaryColor(137,35,137);
const QColor c_secondaryColor(233,25,133);
const QColor c_primaryLightColor(197,166,196);
const QColor c_secondaryLightColor(227,162,195);
const QColor c_disabledColor(150,150,150);
const QColor c_primaryDarkColor(70,16,74);
const QColor c_secondaryDarkColor(119,11,69);

const QColor c_bgGradientColorTop("#fff7e7");
const QColor c_bgGradientColorBottom("#ffffff");

inline QSoundEffect* c_navigationSfx = nullptr;

inline void initGlobalSfx() {
  if (!c_navigationSfx) {
    c_navigationSfx = new QSoundEffect();
    c_navigationSfx->setSource(QUrl("qrc:/audio/navigation.wav"));
  }
}

// STK_* uses ProfileSettings
// GSTK_* uses QSettings

inline constexpr auto STK_BASEPATH = "baseGameInstallPath";
inline constexpr auto STK_BASEGAMEID = "baseGameId";
inline constexpr auto STK_BGPACK = "background";
inline constexpr auto STK_DISPLAYNAME = "displayName";
inline constexpr auto STK_PFP = "profileImage";
inline constexpr auto STK_RECENTLIST = "recentList"; // storing states as settings? its more likely than you think!
inline constexpr auto STK_MODS_ORDER = "modsOrder";
inline constexpr auto STK_MOD_FOLDERS = "modFolders";
inline constexpr auto STK_LANGUAGE = "lang";
inline constexpr auto GSTK_STORAGE_PATH = "launcherStoragePath";
inline constexpr auto GSTK_SESSION_DATA_MIGRATED = "sessionDataMigrated";
inline constexpr auto GSTK_UPDATE_CHANNEL = "updateChannel";
inline constexpr auto GSTK_UPDATE_FREQUENCY = "updateFrequency";
inline constexpr auto GSTK_UPDATE_LAST_CHECK = "updateLastCheck";
inline constexpr auto GSTK_DISABLE_MOD_ICON_DIALOG = "disableModIconDialog";

#endif
