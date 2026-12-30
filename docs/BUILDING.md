# Building Harpoon MP 2.6

**Only want to play on Windows?** You need not build anything: [download the installer](https://github.com/snigrott/harpoon-mp/releases/download/R2.6/HarpoonMP-2.6-Setup.exe) ([more about it](WINDOWS.md#just-play)).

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

The script gets the latest `version-2.6`, builds the game afresh in `build/`, runs the tests and opens the [start window](RUNNING.md#start-window). On macOS and Linux it first installs what is missing and may ask for your password. Run it again to update and play.

| Option | What it does |
|---|---|
| `--skip-tests` | Leaves out the tests: much faster |
| `--build-only` | Builds and tests this folder as it is, without updating or starting |
| `--side=blue` | Plays the default scenario at once as `blue`, `red`, `neutral` or `all`, with the server in the foreground |
| `--vnc-sound` | Linux: plays the game's sound on the computer from which you use VNC. Off by default; [needs some preparation](VNC_SOUND.md) |
| `--help` | Shows all of this |

These are for `build_and_run.sh`; [Windows](WINDOWS.md#3-build-and-play) has `-Side blue`. The script stops if you have changed files or are on another branch, so that it never touches your work. Use `--build-only` or the steps below then.

## 2. What you need

| Tool | Version | For |
|---|---|---|
| C++ compiler | C++20 | Everything |
| CMake | 3.20, or 3.21 for the presets | Everything |
| Qt 6 Widgets | 6.2 | The desktop client |
| Git | Any current one | The source, and what CMake downloads |
| Python 3 | Any current one | Tools for scenarios and maps |
| Ninja and `ccache` | Optional | Faster builds; the `dev` preset needs Ninja |

CMake downloads ENet (commit `5a9c537`, after 1.3.18) and nlohmann/json 3.11.3 from GitHub the first time, so that needs an internet connection.

**Debian, Ubuntu, Mint**

```sh
sudo apt update
sudo apt install -y build-essential ca-certificates cmake git python3 qt6-base-dev ninja-build ccache
```

**macOS**, after `xcode-select --install` for Apple's command-line tools and with [Homebrew](https://brew.sh)

```sh
brew install cmake git python qt ninja ccache
```

**Windows 11 and 10:** Visual Studio 2022 with **Desktop development with C++** and the Qt 6.8.3 kit for MSVC 2022 64-bit. [The Windows guide](WINDOWS.md#1-install-the-tools-once) has the commands.

### Older Intel Macs

Homebrew has made no packages for Intel Macs since September 2026, no longer runs on macOS 10.15 and older, and [stops on Intel in September 2027](https://docs.brew.sh/Support-Tiers). On an Intel Mac, `./build_and_run.sh` therefore uses Homebrew only if everything needed is already there. Otherwise it installs the compiler, CMake and Qt 6 from [conda-forge](https://conda-forge.org) with [micromamba](https://mamba.readthedocs.io/en/latest/user_guide/micromamba.html), about 200 MB to download.

- It needs macOS 10.14 or newer. Each macOS gets the newest packages that run on it, for example Qt 6.6 on macOS 10.15.
- The tools go into `~/.harpoon-tools`, without an administrator password. Set `HARPOON_TOOLS_DIR` for another folder. Delete the folder to remove them, or to install them again.
- Apple's Command Line Tools are still needed, for git and the macOS headers. The script opens their installer. If macOS says they are not available, get them from [Apple](https://developer.apple.com/download/all/); the script names the version for your macOS.
- Apple silicon Macs keep using Homebrew.
- The `Setup on Intel Macs` workflow, started by hand on GitHub, runs this on macOS 15, also with the packages chosen for macOS 10.15 and 11. It has not been tried on those versions themselves.

## 3. Build by hand

From the `harpoon-mp` folder. To update an existing one first: `git switch version-2.6`, then `git pull --ff-only`.

**Linux**

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

**macOS**

```sh
cmake -S . -B build -DCMAKE_PREFIX_PATH="$(brew --prefix qt)" -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

**Windows**, in PowerShell

```powershell
cmake -S . -B build -A x64 -DCMAKE_PREFIX_PATH="C:/Qt/6.8.3/msvc2022_64" -DBUILD_TESTING=ON
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

Then start the game with `./build/sim_client` (`.\build\sim_client.exe`) from this folder, because it reads scenarios, maps and data from here. It starts the server itself. [RUNNING.md](RUNNING.md) shows how to run the two separately.

Server and clients must be built from the same version. The build carries the short Git commit in its version; configure again after an update to refresh it.

## 4. Build while developing

```sh
cmake --preset dev              # macOS: add -DCMAKE_PREFIX_PATH="$(brew --prefix qt)"
cmake --build --preset dev
QT_QPA_PLATFORM=offscreen ctest --preset dev
```

This compiles several times faster, into `build-dev/`, but the game runs slower. Play the release build. `QT_QPA_PLATFORM=offscreen` is for Linux without a screen; leave it out elsewhere.

To build and run only what your change touches:

```sh
cmake --build --preset dev --target test_map_palette
ctest --preset dev -R map_palette
```

With `ccache`, unchanged source is not compiled twice in any build folder of the same clone. `-DHARPOON_CCACHE=OFF` turns it off. How a change gets in is in the [development workflow](DEVELOPMENT_WORKFLOW.md).

## 5. What gets built

| Program | What it is |
|---|---|
| `sim_client` | The game: start window, map and editors |
| `sim_server` | The server that runs the simulation |
| `harpoon_database` | The database editor on its own |
| `test_…` | The tests; `ctest --preset dev -N` lists them |

## 6. Automatic builds and the installer

`Build and test 2.6` on GitHub runs a **Quick check** for every pull request and merge: the `dev` build on Ubuntu 24.04 with all tests. The Debian 13 release build runs as well when a change touches the server, the protocol, the launchers or the build itself, and at night. **Windows and macOS are built only when somebody starts them by hand.** A passed check does not replace trying the game.

The Windows installer is made only on request: run the [Windows installer workflow](https://github.com/snigrott/harpoon-mp/actions/workflows/windows-installer.yml) on `version-2.6` and tick **Replace the installer of the R2.6 release**. It tries the installer on a clean Windows computer before it replaces the download. [Making one yourself](WINDOWS.md#8-make-the-installer) works on macOS and Linux.

## 7. When something goes wrong

| Problem | What to do |
|---|---|
| Errors after changing the compiler, Qt or CMake, or after a big update | Delete `build/` and build again |
| `Could not find Qt6` on macOS | Add `-DCMAKE_PREFIX_PATH="$(brew --prefix qt)"` to the first command |
| `Killed signal terminated program cc1plus` | Linux ran out of memory. Use `--parallel 2`, or `HARPOON_JOBS=1 ./build_and_run.sh`. The script allows about 2 GB for each file it compiles at a time |
| ENet or nlohmann/json cannot be downloaded | Check that you reach github.com, delete `build/` and try again |
| `The checkout has local changes` | `git status` shows them. Commit or stash them, or use `--build-only` |
| A client reports a version mismatch | Update and rebuild both computers |
| Anything on Windows | [Windows troubleshooting](WINDOWS.md#7-troubleshooting) |
