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
| OpenSSL | 3.x development files | Gateway WebSocket handshake |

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

The gateway requires OpenSSL 3 and uses POSIX networking APIs. The integrated launcher detects Homebrew Qt and OpenSSL prefixes automatically.

## 5. Optional Windows compiler configuration (not maintainer-tested)

Windows is a planned optional contributor build target. Debian/Linux and macOS remain the maintainer's active development and acceptance platforms. The following documents the intended desktop/server toolchain; it is not evidence of a successful Windows build.

**Intended toolchain:** Windows 10/11 x64; Visual Studio 2022 (17.x), Desktop development with C++; MSVC v143 x64; Windows 10/11 SDK; CMake 3.20+; Qt 6 Widgets built for MSVC 2022 x64; C++20; ENet 1.3.18 and nlohmann/json 3.11.3 through FetchContent.

From a Visual Studio Developer PowerShell with the matching Qt MSVC kit installed, the intended configure/build/test commands are:

- `cmake -S . -B build-win -G "Visual Studio 17 2022" -A x64 -DCMAKE_PREFIX_PATH="C:/Qt/6.x/msvc2022_64" -DBUILD_TESTING=ON`
- `cmake --build build-win --config Release --parallel`
- `ctest --test-dir build-win -C Release --output-on-failure`

Replace the Qt path with the installed MSVC Qt 6 kit. Visual Studio is multi-configuration: select the configuration at build/test time with `--config Release` and `-C Release`. Qt and compiler ABI must match; do not mix MinGW Qt binaries with MSVC. Use the runtime expected by the installed Qt kit.

**Known blockers:** the browser gateway includes POSIX socket headers/APIs and is not Windows-ready; `build_and_run.sh` is POSIX-only; server/client/shared code still require a Windows portability audit for POSIX APIs, signals, paths and compiler flags; Qt runtime deployment (`windeployqt`), data paths, firewall rules and packaging need a Windows procedure. Windows is not in project CI and will not be tested as part of the maintainer's development effort. Until independently ported and verified, describe it as an optional, unverified contributor target—not supported/tested.

## 6. Targets and tests

Primary targets:
- `sim_server` — authoritative simulation server.
- `sim_client` — Qt 6 desktop tactical client.
- `test_network_state`, `test_units`, `test_core`, `test_display_history`, `test_map_palette`, `test_geographic_map_layer`, `test_contact_symbols`, `test_platform_import` — regression tests.
- `harpoon_web_gateway` — separate browser gateway, configured from `web-gateway/CMakeLists.txt`.

The root CMake project builds server/client/tests. The gateway has its own CMake project to preserve independent process boundaries.

## 7. Integrated build/test/run

On Debian/Linux and macOS, run `./build_and_run.sh` from the repository root. It requires Git, CMake, curl and a clean working tree. It fetches and fast-forward-pulls the `version-2.5` branch, refuses detached HEAD/divergent/local changes, clean-builds desktop and gateway, runs CTest, starts gateway and desktop clients, then runs the server in the foreground. It refuses to run on any branch other than `version-2.5`.

The gateway defaults to `127.0.0.1:8088` and simulation UDP `127.0.0.1:7777`. See [RUNNING.md](RUNNING.md) for environment overrides.

## 8. Continuous integration

The main `Build and test 2.5` workflow builds/tests on Debian 13 (GCC/C++20) and macOS 15 (Apple Clang/C++20, Homebrew Qt 6). The `Web Gateway build and checks` workflow builds the standalone gateway and checks browser JavaScript syntax. CI success does not replace live browser/server acceptance.

## 9. Clean rebuild and troubleshooting

When compiler, Qt, CMake configuration or fetched dependencies change, remove `build/` and `build-web-gateway/`, then repeat the platform configure/build/test commands. If Qt is not found on macOS, pass `-DCMAKE_PREFIX_PATH="$(brew --prefix qt)"`. If gateway OpenSSL is not found, install `openssl@3` and pass `-DOPENSSL_ROOT_DIR="$(brew --prefix openssl@3)"`. If FetchContent fails, verify GitHub network access and retry after cleaning the affected build directory.
