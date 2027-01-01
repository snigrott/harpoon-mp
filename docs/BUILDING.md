# Building Harpoon MP 2.7

**Only want to play on Windows?** You need not build anything: [download the installer](https://github.com/snigrott/harpoon-mp/releases/download/R2.7/HarpoonMP-2.7-Setup.exe) ([more about it](WINDOWS.md#just-play)).

| You want to | Go to |
|---|---|
| Build and play with one command | [1. Quick start](#1-quick-start) |
| Do each step yourself | [2. What you need](#2-what-you-need) and [3. Build by hand](#3-build-by-hand) |
| Change the game | [4. Build while developing](#4-build-while-developing) |
| Make the Windows installer | [6. Automatic builds and the installer](#6-automatic-builds-and-the-installer) |
| Solve a problem | [7. When something goes wrong](#7-when-something-goes-wrong) |

## 1. Quick start

macOS, Debian 12+, Ubuntu 22.04+ and Linux Mint 21+:

```sh
git clone https://github.com/snigrott/harpoon-mp.git
cd harpoon-mp
./build_and_run.sh
```

Windows, in PowerShell, once the [tools are installed](WINDOWS.md#1-install-the-tools-once):

```powershell
git clone https://github.com/snigrott/harpoon-mp.git
cd harpoon-mp
.\build_and_run.cmd
```

The script gets the latest `version-2.7`, builds the game in `build/` and opens the [start window](RUNNING.md#start-window). On macOS and Linux it first installs what is missing and may ask for your password.

Run it again to update and play. It keeps `build/` and compiles only what changed, so that is much faster than the first time. It starts afresh by itself after an update of the compiler, CMake or Qt.

| macOS and Linux | Windows | What it does |
|---|---|---|
| `--tests` | `-Tests` | Builds and runs the tests too. They take much longer to compile than the game |
| `--clean` | `-Clean` | Deletes `build/` first and compiles everything again |
| `--server-only` | | Gets the latest version and builds only the server, for a computer without players. Starts and stops nothing: restart your server yourself afterwards |
| `--build-only` | `-BuildOnly` | Builds this folder as it is, without updating or starting |
| `--side=blue` | `-Side blue` | Plays the default scenario at once as `blue`, `red`, `neutral` or `all`, with the server in the foreground |
| `--vnc-sound` | | Linux: plays the game's sound on the computer from which you use VNC. Off by default; [needs some preparation](VNC_SOUND.md) |
| `--help` | | Shows all of this |

The script stops if you have changed files or are on another branch, so that it never touches your work. Use `--build-only` or the steps below then.

## 2. What you need

| Tool | Version | For |
|---|---|---|
| C++ compiler | C++20 | Everything |
| CMake | 3.20, or 3.21 for the presets | Everything |
| Qt 6 Widgets | 6.2 | The desktop client |
| Git | Any current one | The source and its updates |
| Python 3 | Any current one | Tools for scenarios and maps |
| Ninja and `ccache` | Any current one | Faster builds. Without Ninja, leave out `-G Ninja` below; the `dev` preset needs it |

CMake downloads ENet, nlohmann/json, miniaudio and libwebp from GitHub the first time, about 9 MB, so that needs an internet connection. The versions are in `CMakeLists.txt`.

**Debian, Ubuntu, Mint**

```sh
sudo apt update
sudo apt install -y build-essential ca-certificates cmake git python3 qt6-base-dev ninja-build ccache
```

**macOS**, after `xcode-select --install` for Apple's command-line tools and with [Homebrew](https://brew.sh)

```sh
brew install cmake git python qtbase ninja ccache
```

**Windows 11 and 10:** Visual Studio 2022 with **Desktop development with C++** and the Qt 6.8.3 kit for MSVC 2022 64-bit. [The Windows guide](WINDOWS.md#1-install-the-tools-once) has the commands.

### Older Intel Macs

Homebrew has made no packages for Intel Macs since September 2026, no longer runs on macOS 10.15 and older, and [stops on Intel in September 2027](https://docs.brew.sh/Support-Tiers). On an Intel Mac, `./build_and_run.sh` therefore uses Homebrew only if everything needed is already there. Otherwise it installs the compiler, CMake and Qt 6 from [conda-forge](https://conda-forge.org) with [micromamba](https://mamba.readthedocs.io/en/latest/user_guide/micromamba.html), about 200 MB to download.

- It needs macOS 10.14 or newer. Each macOS gets the newest packages that run on it, for example Qt 6.6 on macOS 10.15.
- The tools go into `~/.harpoon-tools`, without an administrator password. Set `HARPOON_TOOLS_DIR` for another folder. Delete the folder to remove them, or to install them again.
- Apple's Command Line Tools are still needed, for git and the macOS headers. The script opens their installer. If macOS says they are not available, get them from [Apple](https://developer.apple.com/download/all/); the script names the version for your macOS.
- Apple silicon Macs keep using Homebrew.
- The [Launchers workflow](https://github.com/snigrott/harpoon-mp/actions/workflows/old-mac.yml), started by hand on GitHub with **intel-mac**, runs this on macOS 15, also with the packages chosen for macOS 10.15 and 11. It has not been tried on those versions themselves.

## 3. Build by hand

From the `harpoon-mp` folder. To update an existing one first: `git switch version-2.7`, then `git pull --ff-only`. This builds the game without the tests; for those, see [below](#with-the-tests).

**Linux**

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF
cmake --build build
```

**macOS**

```sh
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH="$(brew --prefix)" -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF
cmake --build build
```

**Windows**, in PowerShell

```powershell
cmake -S . -B build -A x64 -DCMAKE_PREFIX_PATH="C:/Qt/6.8.3/msvc2022_64" -DBUILD_TESTING=OFF
cmake --build build --config Release --parallel
```

`--parallel 2`, or `-j 2` in short, compiles fewer files at a time when memory is short. Ninja by itself uses every processor and does not look at the memory. The largest files of the game take up to 1.4 GB each, so allow 3 GB for two at a time. `--target sim_server` builds only the server.

### With the tests

Configure with `-DBUILD_TESTING=ON` instead, build as above, then:

```sh
ctest --test-dir build --output-on-failure             # Linux, macOS
ctest --test-dir build -C Release --output-on-failure  # Windows
```

To test a change, the [`dev` build](#4-build-while-developing) is much faster.

Then start the game with `./build/sim_client` (`.\build\sim_client.exe`) from this folder, because it reads scenarios, maps and data from here. It starts the server itself. [RUNNING.md](RUNNING.md) shows how to run the two separately.

Server and clients must be built from the same version. The build carries the short Git commit in its version.

## 4. Build while developing

```sh
cmake --preset dev              # macOS: add -DCMAKE_PREFIX_PATH="$(brew --prefix)"
cmake --build --preset dev
QT_QPA_PLATFORM=offscreen ctest --preset dev
```

This compiles several times faster, into `build-dev/`, but the game runs slower. Play the release build. `QT_QPA_PLATFORM=offscreen` is for Linux without a screen; leave it out elsewhere.

The preset leaves out the long battles, which run at night. `ctest --test-dir build-dev -L long -j4` runs those.

To build and run only what your change touches:

```sh
cmake --build --preset dev --target test_map_palette
ctest --preset dev -R map_palette
```

With `ccache` (macOS and Linux), unchanged source is not compiled twice in any build folder of the same clone. `-DHARPOON_CCACHE=OFF` turns it off. How a change gets in is in the [development workflow](DEVELOPMENT_WORKFLOW.md).

## 5. What gets built

| Program | What it is |
|---|---|
| `sim_client` | The game: start window, map and editors |
| `sim_server` | The server that runs the simulation |
| `harpoon_database` | The database editor on its own |
| `test_…` | The tests, only if you ask for them; `ctest --preset dev -N` lists them |

## 6. Automatic builds and the installer

`Build and test 2.7` on GitHub runs a **Quick check** for every pull request: the `dev` build on Ubuntu 24.04 with the quick tests, the game and the client side by side. After a merge it only compiles. The Debian 13 release build with all tests, the long battles too, runs at night, for a pull request labelled `full-tests`, and by hand. **Windows and macOS are built only when somebody starts them by hand.** A passed check does not replace trying the game.

The [Launchers workflow](https://github.com/snigrott/harpoon-mp/actions/workflows/old-mac.yml), also by hand, runs `build_and_run` itself on fresh Debian, Ubuntu, Linux Mint, macOS and Windows computers, or on those you choose. Use it after a change to the launchers, `CMakeLists.txt` or the packages they install.

The Windows installer is made only on request: run the [Windows installer workflow](https://github.com/snigrott/harpoon-mp/actions/workflows/windows-installer.yml) on `version-2.7` and tick **Replace the installer of the R2.7 release**. It tries the installer on a clean Windows computer before it replaces the download. [Making one yourself](WINDOWS.md#8-make-the-installer) works on macOS and Linux.

## 7. When something goes wrong

| Problem | What to do |
|---|---|
| Errors after changing the compiler, Qt or CMake, or after a big update | `./build_and_run.sh --clean` (Windows: `.\build_and_run.cmd -Clean`), or delete `build/` and build again |
| `Could not find Qt6` on macOS | Add `-DCMAKE_PREFIX_PATH="$(brew --prefix)"` to the first command |
| `Killed signal terminated program cc1plus` | Linux ran out of memory. Use `--parallel 2`, or `HARPOON_JOBS=1 ./build_and_run.sh`. The script allows 1.6 GB of free memory for each file it compiles at a time, 2 GB with the tests, and counts the limits of a container |
| ENet, nlohmann/json, miniaudio or libwebp cannot be downloaded | Check that you reach github.com, delete `build/` and try again |
| `The checkout has local changes` | `git status` shows them. Commit or stash them, or use `--build-only` |
| A client reports a version mismatch | Update and rebuild both computers |
| Anything on Windows | [Windows troubleshooting](WINDOWS.md#7-troubleshooting) |
