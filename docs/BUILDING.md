> **Branch policy:** All current work and updates must use `version-2.4` only. Follow the [Development Workflow](DEVELOPMENT_WORKFLOW.md).

# Building Harpoon MP 2.4

This page is a complete start-to-finish guide for obtaining, building, testing, and updating Harpoon MP 2.4 on Linux or macOS. The active development branch is `version-2.4`.

## 1. Get the source code

Choose a directory where you want to keep the project, then clone Harpoon MP directly from the active `version-2.4` branch:

```sh
git clone --branch version-2.4 --single-branch https://github.com/snigrott/harpoon-mp.git
cd harpoon-mp
```

Confirm that you are on the correct branch:

```sh
git branch --show-current
```

The command should print:

```text
version-2.4
```

You can also confirm the current revision with:

```sh
git log -1 --oneline
```

CMake embeds the current seven-character Git commit in the server/client build alongside the Harpoon MP release version. Re-run the CMake configure step after pulling a new commit so the displayed build identifier is refreshed.

If you already cloned the repository without selecting a branch, use:

```sh
cd harpoon-mp
git fetch origin
git switch version-2.4
git pull --ff-only origin version-2.4
```

## 2. Install dependencies


Harpoon MP requires:

| Dependency | Requirement | Purpose |
| --- | --- | --- |
| CMake | 3.20+ | Build configuration |
| C++ compiler | C++20 capable | Server, client, and tests |
| Qt | Qt 6 Widgets 6.2+ | Desktop client |
| Git | Current supported version | Source checkout and CMake dependency retrieval |
| Python | Python 3 | Scenario/integration tooling |
| ENet | 1.3.18 | Networking; fetched automatically by CMake |
| nlohmann/json | 3.11.3 | JSON handling; fetched automatically by CMake |

The first CMake configure requires network access because ENet and nlohmann/json are downloaded with CMake `FetchContent`.

### Linux

The project CI builds against Debian 13. Debian 13 or a current Ubuntu release is recommended for local Linux development.

#### Debian 13 / Debian-based systems

Install the required packages:

```sh
sudo apt update
sudo apt install -y \
  build-essential \
  ca-certificates \
  cmake \
  git \
  python3 \
  qt6-base-dev
```

Verify the main tools:

```sh
cmake --version
c++ --version
python3 --version
git --version
```

##### Configure

From the repository root:

```sh
cmake -S . -B build \
  -DCMAKE_BUILD_TYPE=Release \
  -DBUILD_TESTING=ON
```

##### Build

```sh
cmake --build build --parallel
```

##### Test

```sh
ctest --test-dir build --output-on-failure
```

### macOS

The supported macOS build uses Homebrew for Qt 6 and the required build tools.

If Homebrew is not already installed, install it from the official Homebrew project before continuing.

Install the required packages:

```sh
brew update
brew install cmake git python qt
```

Apple's Command Line Tools provide the C/C++ compiler. Install them if needed:

```sh
xcode-select --install
```

Verify the main tools:

```sh
cmake --version
clang++ --version
python3 --version
git --version
brew --prefix qt
```

### Configure

From the repository root:

```sh
cmake -S . -B build \
  -DCMAKE_PREFIX_PATH="$(brew --prefix qt)" \
  -DCMAKE_BUILD_TYPE=Release \
  -DBUILD_TESTING=ON
```

### Build

```sh
cmake --build build --parallel
```

### Test

```sh
ctest --test-dir build --output-on-failure
```

## 3. Update an existing installation

To pull the newest Harpoon MP 2.4 source later, enter the repository and make sure you are on the active branch:

```sh
cd harpoon-mp
git switch version-2.4
git pull --ff-only origin version-2.4
```

Then re-run the platform's CMake configure command, rebuild, and test:

```sh
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

Reconfiguring after an update is recommended even when dependencies did not change because the configure step refreshes the embedded Git commit shown in the live server status header.

To see whether your checkout contains local changes before pulling:

```sh
git status
```

The `--ff-only` option intentionally prevents Git from creating an unexpected merge commit in a normal user checkout. If Git refuses to pull because you have local changes or divergent commits, review `git status` rather than deleting or overwriting your work.

## 4. Clean rebuild


When CMake configuration, compiler, or Qt changes, a clean rebuild is often useful:

```sh
rm -rf build
```

Then repeat the configure, build, and test commands for your platform.

## 5. Build targets

The main CMake targets are:

- `sim_server` — multiplayer simulation server.
- `sim_client` — Qt 6 desktop client.
- `test_units` — scenario unit conversion and validation tests.
- `test_map_palette` — palette parsing and presentation configuration tests.
- `test_core` — core simulation/contact-model regression tests.
- `test_display_history` — display-history regression tests.
- `test_platform_import` — platform/reference-data import tests.

Build a single target with:

```sh
cmake --build build --target sim_server
```

or:

```sh
cmake --build build --target sim_client
```

## 6. Continuous integration

The `Build and test 2.4` GitHub Actions workflow performs clean builds on both:

- Debian 13 with GCC/C++20.
- macOS 15 with Apple Clang/C++20 and Homebrew Qt 6.

CI configures with `BUILD_TESTING=ON`, builds the server, client, and registered test targets, then runs CTest.

## 7. Troubleshooting

### Qt 6 not found on macOS

Make sure CMake receives the Homebrew Qt prefix:

```sh
cmake -S . -B build \
  -DCMAKE_PREFIX_PATH="$(brew --prefix qt)" \
  -DCMAKE_BUILD_TYPE=Release \
  -DBUILD_TESTING=ON
```

### Dependency download fails

ENet and nlohmann/json are fetched during CMake configuration. Confirm that the machine has Internet access and can reach GitHub, then remove the incomplete build directory and configure again:

```sh
rm -rf build
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
```

On macOS, include the Qt `CMAKE_PREFIX_PATH` option shown above.

### Show failing test output

```sh
ctest --test-dir build --output-on-failure
```

For more detail:

```sh
ctest --test-dir build --verbose
```
