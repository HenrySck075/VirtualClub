The name's VirtualClub, there's no space in between contrary to popular belief.<br>
like, the virtual machine, get it?

> This section is mainly for developers. Regular users should skip straight to [the Releases page](https://github.com/HenrySck075/VirtualClub/releases).
> This application is also in an early stage, so there's prone to bugs, although it's mostly on other parts of the app, the core feature of mod launching works fine, hopefully.


looks smth like this atm

![Main menu with recently played mods](readme_assets/ss1.png)
Main menu

![Mods screen with one mod item selected and folder popup](readme_assets/ss2.png)
Mods screen

![Mods screen with several mod items selected](readme_assets/ss3.png)
ditto with multiple items selected by Shift+click

![](readme_assets/ss4.png)
Settings screen and the Switch user dialog

![](readme_assets/ss5.png)
Mod info screen and save selection dialog (by clicking "...from save" button)

![](readme_assets/ss7.png)
Simple online mods browser with support for 2 different providers.

![](readme_assets/ss6.png)
Dialog asking for picking mod icon on installation.

## Notice
This is a completely independent project and is not affiliated with any parties referenced throughout the program's interface, namely Ren'Py (and Team Salvato).

## Installing and Updating
Download and run the installer for your platform from the [Releases page](https://github.com/HenrySck075/VirtualClub/releases). On Windows, the installer requests administrator permission to install additional dependencies, and to enable Windows long-path support. Restart Windows if the installer requests it.

> Version <=0.1.3 users must be updated manually due to changes in distributing the application.

## Development 
yo hiiiiii

### Dependencies
The release installer bundles the application runtime. Building from source requires:
- Git (to get the commit hash for the versioning)
- Qt6
- Python
- FUSE3 (or WinFsp on Windows, requires enabling the driver)
- LibArchive


### Cross-Compiling (Using MinGW)
The cross-compiling snippet you saw on the codebase assumes an Arch Linux setup (i use arch btw).<br>
Additionally, this requires Wine for `--install`ing the app

Start by:
- installing the `mingw-w64` variant of qt packages (you still need the base version of `qt6-tools` to use the qt tools) & Python (available on aur, qt packages can also be installed via the ownstuff repo), 
- install Wine (if you also wanted to `--install`, needed to let the install scripts query windows dlls)
- obtain a copy of `C:\Program Files (x86)\WinFsp` from a Windows installation

Configure the project:
```
x86_64-w64-mingw32-cmake -G Ninja -B build-win64 -DCMAKE_TOOLCHAIN_FILE="$PWD/cmake/mingw64.cmake" -DCMAKE_BUILD_TYPE=Debug -DWINFSP_DIR="/path/to/WinFsp"
```


### How Does This Work
long answer, magic

short answer, the "virtual filesystem" technology allows the launcher to construct a fake folder that replicates the traditional setup of a Ren'Py mod installation without actually consuming more disk spaces from making a copy of both the base game and the mod.<br>meaning you get the benefit of disk space efficiency AND isolated save content. 


