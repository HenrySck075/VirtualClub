init -2027 python early:
    # check if all the required environment variables is present 
    # (if not then throw an error saying this file should be removed)
    import os
    launcher_env_vars = ["MVC_MOD_ID", "MVC_APPDATA_PATH"]
    if not all(var in os.environ for var in launcher_env_vars):
        raise RuntimeError("Missing required environment variables for launcher integration. "
                           "Please remove 999vboxmgr.rpy (or .rpyc) and accompanying files"
                           "if not using the launcher.")

init -2026 python early:
    def setDeveloperMode():
        import os
        if os.getenv("MVC_DEVELOPER", None) is not None:
            config.developer = True

    setDeveloperMode()

init python:
    setDeveloperMode()

# we're just forcing atp
init 2 python:
    setDeveloperMode()

init 999 python:
    setDeveloperMode()


# initialize VERY LATE to make sure it wont be overridden by the original
init 999 python:
    import os
    import sys

    def get_qt_app_data_location(org_name, app_name):
        """
        Replicates QStandardPaths.writableLocation(QStandardPaths.AppDataLocation)
        Compatible with Python 2 and Python 3.
        """

        return os.getenv("MVC_APPDATA_PATH") 
        # Detect platform
        platform = sys.platform

        if platform.startswith("win"):
            # Windows: APPDATA (Roaming) folder
            # Safe environment lookup fallback to user profile if APPDATA is missing
            base_dir = os.environ.get("APPDATA")
            if not base_dir:
                base_dir = os.path.join(os.environ.get("USERPROFILE", "C:\\"), "AppData", "Roaming")
            
            # Qt formats AppDataLocation as AppData/Roaming/OrgName/AppName on Windows
            return os.path.join(base_dir, org_name, app_name)

        elif platform == "darwin":
            # macOS: ~/Library/Application Support/OrgName/AppName
            home = os.path.expanduser("~")
            return os.path.join(home, "Library", "Application Support", org_name, app_name)

        else:
            # Linux / Unix: Uses XDG_DATA_HOME or defaults to ~/.local/share
            # Qt format: ~/.local/share/OrgName/AppName
            base_dir = os.environ.get("XDG_DATA_HOME")
            if not base_dir:
                base_dir = os.path.join(os.path.expanduser("~"), ".local", "share")
            
            return os.path.join(base_dir, org_name, app_name)

# 1. Calculate the exact standard AppData location
    launcherDataLocation = get_qt_app_data_location("henrysck075", "VirtualClub")

# 2. balls

    mod_uuid = os.getenv("MVC_MOD_ID") # variable provided by the launcher

    icon_filename = mod_uuid + ".scaled.png"
    absolute_icon_path = os.path.join(launcherDataLocation, "icons", icon_filename)

# 3. Apply the icon path directly to Ren'Py's configuration
# Ren'Py accepts absolute path strings for config.window_icon if initialized early
    config.window_icon = None

    try:
        try:
            import pygame_sdl2 as pygame
        except ImportError:
            import pygame
        # Load the image using Pygame's native loader (bypasses Ren'Py's file system)
        native_surface = pygame.image.load(absolute_icon_path)
        
        # Direct SDL window update
        pygame.display.set_icon(native_surface)
        print("Launcher icon set to: {}".format(absolute_icon_path))
    except Exception as e:
        # Fallback or log if the image is corrupted or missing
        print("Failed to apply custom window icon: {}".format(e))


init -67 python early:
    mod_uuid = os.getenv("MVC_MOD_ID") # variable provided by the launcher
    config.save_directory = mod_uuid
    config.savedir = os.path.join(os.getenv("MVC_APPDATA_PATH"), "saves", mod_uuid)


# simple big text in the center saying "Loading save...", in the same style as renpy's reloading screen
screen _launcher_splash_saveloading_screen:
    tag menu
    
    text "Loading save...":
        size 40
        xalign 0.5
        yalign 0.5

label _launcher_splash_saveloading:
    scene black
    stop music
    show screen _launcher_splash_saveloading_screen
    pause 9999

init 999 python:
    import os
    maybeSaveID = os.environ.get("MVC_SAVE_ID", None)
    if maybeSaveID is not None:
        def _override_label():
            import renpy
            renpy.game.script.namemap["splashscreen"] = renpy.game.script.namemap["_launcher_splash_saveloading"]
        config.start_callbacks.append(_override_label)

    config.start_callbacks.append(setDeveloperMode)

    def _autoload_check():
        maybeSaveID = os.environ.pop("MVC_SAVE_ID", None)
        if maybeSaveID is not None:
            import renpy
            renpy.loadsave.load(maybeSaveID)
        config.periodic_callbacks.remove(_autoload_check)

    # conveniently start_callbacks exists since v6.99.11 so base ddlc will still let this through
    config.periodic_callbacks.append(_autoload_check)

