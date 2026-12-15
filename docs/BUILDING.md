# Building Harpoon MP 2.2

This page contains the complete developer setup, dependency, build, and test instructions for Harpoon MP 2.2.

## Dependencies

Harpoon MP requires:

| Dependency | Requirement | Purpose |
| --- | --- | --- |
| CMake | 3.20+ | Build configuration |
| C++ compiler | C++20 capable | Server, client, and tests |
| Qt | Qt 6 Widgets 6.2+ | Desktop client |
| Git | Current supported version | Source checkout and CMake dependency retrieval |
| Ninja | Recommended | Fast, consistent builds |
| Python | Python 3 | Scenario/integration tooling |
| ENet | 1.3.18 | Networking; fetched automatically by CMake |
| nlohmann/json | 3.11.3 | JSON handling; fetched automatically by CMake |

The first CMake configure requires network access because ENet and nlohmann/json are downloaded with CMake `FetchContent`.

## Linux

The project CI builds against Debian 13. Debian 13 or a current Ubuntu release is recommended for local Linux development.

### Debian 13 / Debian-based systems

Install the required packages:

```sh
sudo apt update
sudo apt install -y \
  build-essential \
  ca-certificates \
  cmake \
  git \
  ninja-build \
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

### Configure

From the repository root:

```sh
cmake -S . -B build \
  -G Ninja \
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

## macOS

The supported macOS build uses Homebrew for Qt 6 and Ninja.

If Homebrew is not already installed, install it from the official Homebrew project before continuing.

Install the required packages:

```sh
brew update
brew install cmake git ninja python qt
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
  -G Ninja \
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

## Clean rebuild

When CMake configuration, compiler, or Qt changes, a clean rebuild is often useful:

```sh
rm -rf build
```

Then repeat the configure, build, and test commands for your platform.

## Build targets

The main CMake targets are:

- `sim_server` — multiplayer simulation server.
- `sim_client` — Qt 6 desktop client.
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

## Continuous integration

The `Build and test 2.2` GitHub Actions workflow performs clean builds on both:

- Debian 13 with GCC/C++20.
- macOS 15 with Apple Clang/C++20 and Homebrew Qt 6.

CI configures with `BUILD_TESTING=ON`, builds the server, client, and registered test targets, then runs CTest.

## Troubleshooting

### Qt 6 not found on macOS

Make sure CMake receives the Homebrew Qt prefix:

```sh
cmake -S . -B build -G Ninja \
  -DCMAKE_PREFIX_PATH="$(brew --prefix qt)" \
  -DCMAKE_BUILD_TYPE=Release \
  -DBUILD_TESTING=ON
```

### Dependency download fails

ENet and nlohmann/json are fetched during CMake configuration. Confirm that the machine has Internet access and can reach GitHub, then remove the incomplete build directory and configure again:

```sh
rm -rf build
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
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
