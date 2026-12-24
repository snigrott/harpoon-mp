# Building Harpoon MP 2.5

**Active branch:** `version-2.5`. Follow the [Development Workflow](DEVELOPMENT_WORKFLOW.md).

This guide covers the full repository: authoritative server, Qt desktop client, regression tests, independent browser gateway and browser UI. A fresh clone of the main repository includes all components.

## 1. Get the complete source

`git clone --branch version-2.5 --single-branch https://github.com/snigrott/harpoon-mp.git`  
`cd harpoon-mp`

The branch should be `version-2.5`. The gateway is included in the same clone under `web-gateway/` and `web-ui/`; no separate web repository checkout is required.

For an existing checkout: `git switch version-2.5`, then `git pull --ff-only origin version-2.5`. Check `git status` before updating. CMake embeds the current seven-character Git commit in the server/client build; reconfigure after updating to refresh it.

## 2. Dependencies

| Dependency | Requirement | Used by |
|---|---|---|
| CMake | 3.20+ | All CMake builds |
| Compiler | C++20 | Server, desktop client, gateway and tests |
| Qt | Qt 6 Widgets 6.2+ | Desktop client |
| Git | Current supported version | Checkout and CMake FetchContent |
| Python | Python 3 | Scenario/map tooling |
| ENet | 1.3.18 | Networking; fetched by CMake |
| nlohmann/json | 3.11.3 | JSON; fetched by CMake |
| OpenSSL | 3.x development files (not on Windows) | Gateway WebSocket handshake |

Initial CMake configuration needs network access to fetch ENet and nlohmann/json from GitHub.

## 3. Debian 13 / Linux

Install: `sudo apt update && sudo apt install -y build-essential ca-certificates cmake git python3 qt6-base-dev libssl-dev curl`.

Desktop/server configure, build and test:
- `cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON`
- `cmake --build build --parallel`
- `ctest --test-dir build --output-on-failure`

Gateway build (also performed by the integrated launcher):
- `cmake -S web-gateway -B build-web-gateway -DCMAKE_BUILD_TYPE=Release`
- `cmake --build build-web-gateway --parallel`

## 4. macOS

Install: `brew update && brew install cmake git python qt openssl@3`; install Apple's command-line tools with `xcode-select --install` if needed.

Desktop/server configure, build and test:
- `cmake -S . -B build -DCMAKE_PREFIX_PATH="$(brew --prefix qt)" -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON`
- `cmake --build build --parallel`
- `ctest --test-dir build --output-on-failure`

Gateway build:
- `cmake -S web-gateway -B build-web-gateway -DCMAKE_BUILD_TYPE=Release -DOPENSSL_ROOT_DIR="$(brew --prefix openssl@3)"`
- `cmake --build build-web-gateway --parallel`

The gateway requires OpenSSL 3. The integrated launcher detects Homebrew Qt and OpenSSL prefixes automatically.

## 5. Windows 11

Windows 11 x64 (and Windows 10 1903 or newer) uses Visual Studio's MSVC compiler. The server, desktop client, browser gateway and launcher all run natively; WSL is not needed. Debian/Linux and macOS remain the maintainer's primary platforms; the Windows build is checked by CI.

**Install once**, from a terminal:

- `winget install Git.Git Kitware.CMake Python.Python.3.13`
- Visual Studio 2022 or newer (Community or Build Tools) with the **Desktop development with C++** workload.
- Qt 6 for MSVC x64, either with the Qt online installer (choose "MSVC 2022 64-bit") or with:
  - `py -m pip install aqtinstall`
  - `py -m aqt install-qt windows desktop 6.8.3 win64_msvc2022_64 --outputdir C:\Qt`

OpenSSL is not needed on Windows. Do not use a MinGW Qt kit with MSVC.

**Build, test and run everything:** `.\build_and_run.cmd`. Add `-QtPath C:\path\to\msvc2022_64` if Qt is not below `C:\Qt`.

**Or build by hand**, in PowerShell:

- `cmake -S . -B build -A x64 -DCMAKE_PREFIX_PATH="C:/Qt/6.8.3/msvc2022_64" -DBUILD_TESTING=ON`
- `cmake --build build --config Release --parallel`
- `ctest --test-dir build -C Release --output-on-failure`
- `cmake -S web-gateway -B build-web-gateway -A x64`
- `cmake --build build-web-gateway --config Release --parallel`

Programs are written directly to `build\` and `build-web-gateway\` for every configuration, so use separate build directories to keep Debug and Release side by side. The build copies the Qt DLLs beside `sim_client.exe`. Programs load `scenarios/`, `database/`, `config/` and `maps/` from the checkout; there is no standalone installer or package yet.

## 6. Targets and tests

Primary targets:
- `sim_server` — authoritative simulation server.
- `sim_client` — Qt 6 desktop tactical client.
- `test_network_state`, `test_units`, `test_core`, `test_display_history`, `test_map_palette`, `test_geographic_map_layer`, `test_contact_symbols`, `test_platform_import` — regression tests.
- `harpoon_web_gateway` — separate browser gateway, configured from `web-gateway/CMakeLists.txt`.

The root CMake project builds server/client/tests. The gateway has its own CMake project to preserve independent process boundaries.

## 7. Integrated build/test/run

On Debian/Linux and macOS, run `./build_and_run.sh` from the repository root; on Windows, run `.\build_and_run.cmd`. It requires Git, CMake, curl (not on Windows) and a clean working tree. It fetches and fast-forward-pulls the `version-2.5` branch, refuses detached HEAD/divergent/local changes, clean-builds desktop and gateway, runs CTest, starts gateway and desktop clients, then runs the server in the foreground. It refuses to run on any branch other than `version-2.5`.

The gateway defaults to `127.0.0.1:8088` and simulation UDP `127.0.0.1:7777`. See [RUNNING.md](RUNNING.md) for environment overrides.

## 8. Continuous integration

The main `Build and test 2.5` workflow builds/tests on Debian 13 (GCC/C++20), macOS 15 (Apple Clang/C++20, Homebrew Qt 6) and Windows Server 2022 (MSVC v143, Qt 6.8). The `Web Gateway build and checks` workflow builds the standalone gateway on Linux and Windows, runs its security regressions and checks browser JavaScript syntax. CI success does not replace live browser/server acceptance.

## 9. Clean rebuild and troubleshooting

When compiler, Qt, CMake configuration or fetched dependencies change, remove `build/` and `build-web-gateway/`, then repeat the platform configure/build/test commands. If Qt is not found on macOS, pass `-DCMAKE_PREFIX_PATH="$(brew --prefix qt)"`. If gateway OpenSSL is not found, install `openssl@3` and pass `-DOPENSSL_ROOT_DIR="$(brew --prefix openssl@3)"`. If FetchContent fails, verify GitHub network access and retry after cleaning the affected build directory.
