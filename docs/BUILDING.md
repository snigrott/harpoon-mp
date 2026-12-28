# Building Harpoon MP 2.6

**Active branch:** `version-2.6`. Follow the [Development Workflow](DEVELOPMENT_WORKFLOW.md).

This guide covers the full repository: authoritative server, Qt desktop client and regression tests. A fresh clone of the main repository includes all components.

## 1. Get the complete source

`git clone --branch version-2.6 --single-branch https://github.com/snigrott/harpoon-mp.git`  
`cd harpoon-mp`

The branch should be `version-2.6`.

For an existing checkout: `git switch version-2.6`, then `git pull --ff-only origin version-2.6`. Check `git status` before updating. CMake embeds the current seven-character Git commit in the server/client build; reconfigure after updating to refresh it.

## 2. Dependencies

On macOS and Debian/Ubuntu/Linux Mint, `./build_and_run.sh` installs everything the game needs, and Ninja and `ccache` for faster building. The commands below are for manual builds.

| Dependency | Requirement | Used by |
|---|---|---|
| CMake | 3.20+ | All CMake builds |
| Compiler | C++20 | Server, desktop client and tests |
| Qt | Qt 6 Widgets 6.2+ | Desktop client |
| Git | Current supported version | Checkout and CMake FetchContent |
| Python | Python 3 | Scenario/map tooling |
| ENet | commit `5a9c537` (after 1.3.18) | Networking; fetched by CMake |
| nlohmann/json | 3.11.3 | JSON; fetched by CMake |

Initial CMake configuration needs network access to fetch ENet and nlohmann/json from GitHub.

### Building while developing

`cmake --preset dev`, `cmake --build --preset dev`, `ctest --preset dev`. This needs Ninja and CMake 3.21 (macOS: `brew install ninja ccache`, and add `-DCMAKE_PREFIX_PATH="$(brew --prefix qt)"` to the first command). It builds with little or no optimization in `build-dev/`, several times faster than a release build. Play the release build: `build_and_run.sh`, or the commands below.

With `ccache` installed, unchanged source is not compiled twice, in any build folder of the same clone. `-DHARPOON_CCACHE=OFF` turns it off.

## 3. Debian 13 / Linux

Install: `sudo apt update && sudo apt install -y build-essential ca-certificates cmake git python3 qt6-base-dev`.

Desktop/server configure, build and test:
- `cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON`
- `cmake --build build --parallel`
- `ctest --test-dir build --output-on-failure`

## 4. macOS

Install: `brew update && brew install cmake git python qt`; install Apple's command-line tools with `xcode-select --install` if needed.

Desktop/server configure, build and test:
- `cmake -S . -B build -DCMAKE_PREFIX_PATH="$(brew --prefix qt)" -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON`
- `cmake --build build --parallel`
- `ctest --test-dir build --output-on-failure`

### Older Intel Macs

Homebrew has made no packages for Intel Macs since September 2026, no longer runs on macOS 10.15 and older, and [stops on Intel in September 2027](https://docs.brew.sh/Support-Tiers). On an Intel Mac, `./build_and_run.sh` therefore uses Homebrew only if everything needed is already there. Otherwise it installs the compiler, CMake and Qt 6 from [conda-forge](https://conda-forge.org) with [micromamba](https://mamba.readthedocs.io/en/latest/user_guide/micromamba.html), about 200 MB to download.

- It needs macOS 10.14 or newer. Each macOS gets the newest packages that run on it, for example Qt 6.6 on macOS 10.15.
- The tools go into `~/.harpoon-tools`, without an administrator password. Set `HARPOON_TOOLS_DIR` for another folder. Delete the folder to remove them, or to install them again.
- Apple's Command Line Tools are still needed, for git and the macOS headers. The script opens their installer. If macOS says they are not available, get them from [Apple](https://developer.apple.com/download/all/); the script names the version for your macOS.
- Apple silicon Macs keep using Homebrew.
- The `Setup on Intel Macs` workflow, started by hand on GitHub, runs this on macOS 15, also with the packages chosen for macOS 10.15 and 11. It has not been tried on those versions themselves.

The integrated launcher detects the Homebrew Qt prefix automatically.

## 5. Windows 11

Windows 11 x64 uses Visual Studio's MSVC compiler and a matching Qt MSVC kit. **Follow [Compile and run Harpoon MP on Windows 11](WINDOWS.md)** for installation, firewall setup and troubleshooting.

Desktop/server configure, build and test, in PowerShell:
- `cmake -S . -B build -A x64 -DCMAKE_PREFIX_PATH="C:/Qt/6.8.3/msvc2022_64" -DBUILD_TESTING=ON`
- `cmake --build build --config Release --parallel`
- `ctest --test-dir build -C Release --output-on-failure`

To make the Windows installer on macOS or Linux, see [Make the installer](WINDOWS.md#8-make-the-installer).

Visual Studio selects the configuration at build time, so use `--config Release` and `-C Release` instead of `CMAKE_BUILD_TYPE`. Debian/Linux and macOS remain the maintainer's primary platforms; CI also builds and tests Windows.

## 6. Targets and tests

Primary targets:
- `sim_server` — authoritative simulation server.
- `sim_client` — Qt 6 desktop tactical client.
- `test_network_state`, `test_units`, `test_core`, `test_display_history`, `test_map_palette`, `test_geographic_map_layer`, `test_contact_symbols`, `test_platform_import`, `test_start_game`, `test_local_server` — regression tests.

The root CMake project builds all of them.

## 7. Integrated build/test/run

On Debian/Linux and macOS, run `./build_and_run.sh` from the repository root; on Windows, run `.\build_and_run.cmd`. It requires Git, CMake and a clean working tree. It fetches and fast-forward-pulls the `version-2.6` branch, refuses detached HEAD/divergent/local changes, clean-builds server and desktop client, runs CTest and opens the [start window](RUNNING.md#start-window). With `--side` it starts the desktop clients and runs the server in the foreground instead. It refuses to run on any branch other than `version-2.6`.

The simulation server uses UDP 7777. See [RUNNING.md](RUNNING.md) for environment overrides.

## 8. Continuous integration

The main `Build and test 2.6` workflow builds/tests on Debian 13 (GCC/C++20) and Windows Server 2022 (MSVC v143, Qt 6.8). Its macOS 15 job (Apple Clang/C++20, Homebrew Qt 6) runs only when started by hand. It also checks the syntax of both launchers. CI success does not replace trying the game.

## 9. Clean rebuild and troubleshooting

`Killed signal terminated program cc1plus` means that Linux ran out of memory. `./build_and_run.sh` compiles only as many files at a time as fit, about 2 GB each; `HARPOON_JOBS=1 ./build_and_run.sh` sets the number yourself. In a manual build, use `--parallel 2` instead of `--parallel`.

When compiler, Qt, CMake configuration or fetched dependencies change, remove `build/`, then repeat the platform configure/build/test commands. If Qt is not found on macOS, pass `-DCMAKE_PREFIX_PATH="$(brew --prefix qt)"`. If FetchContent fails, verify GitHub network access and retry after cleaning the build directory.
