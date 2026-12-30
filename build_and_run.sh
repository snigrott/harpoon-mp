#!/bin/sh
#
# build_and_run.sh
# Install what is missing, update, build, and launch Harpoon MP with desktop
# clients. macOS and Debian/Ubuntu/Mint Linux.
#
#   ./build_and_run.sh               Get the latest version-2.7 and open the
#                                    start window to choose scenario and side.
#   ./build_and_run.sh --side=blue   Play the default scenario at once as blue,
#                                    red, neutral (watch) or all (one window for
#                                    each side and no computer opponent).
#   ./build_and_run.sh --tests       Build and run the regression tests too. They
#                                    take longer to compile than the game.
#   ./build_and_run.sh --clean       Delete build/ and compile everything again.
#                                    Without it only what changed is compiled.
#   ./build_and_run.sh --server-only  Get the latest version and build only the
#                                    server. Starts and stops nothing: restart
#                                    your server yourself afterwards.
#   ./build_and_run.sh --build-only  Build this folder exactly as it is: no
#                                    update, no launch.
#   ./build_and_run.sh --vnc-sound   Linux: play the game's sound on the computer
#                                    from which you look at this one with VNC.
#                                    Needs the preparation in docs/VNC_SOUND.md.
#
# Options can be combined.
#
# Works from a git checkout or from an unpacked GitHub ZIP. A ZIP cannot be
# updated, so the script then makes a checkout in ~/harpoon-mp (or HARPOON_DIR)
# and continues there.
#
# On a Mac with an Intel processor, Homebrew is used only if it has everything
# already. Otherwise the tools go into ~/.harpoon-tools (or HARPOON_TOOLS_DIR):
# no administrator password, and deleting that folder removes them again.
#
# Set HARPOON_NO_INSTALL=1 to be told what is missing instead of installing it.
# Set HARPOON_JOBS=N to compile N files at a time instead of what fits this computer.
# It exits before launch if the update, configure, build, or tests fail.

set -eu

BUILD_DIR="build"
SIM_SERVER_BIND="${SIM_SERVER_BIND:-0.0.0.0}"
SCENARIO="scenarios/default.json"
SERVER_HOST="127.0.0.1"

# Always operate from the repository root containing this script.
SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
cd "$SCRIPT_DIR"

echo "== Harpoon MP 2.7 update/build/run =="
echo "Repository: $SCRIPT_DIR"

BUILD_ONLY=0
SERVER_ONLY=0
TESTS=OFF
CLEAN=0
VNC_SOUND=0
SIDE=""
for argument in "$@"; do
    case "$argument" in
        --build-only) BUILD_ONLY=1 ;;
        --server-only) SERVER_ONLY=1 ;;
        --tests) TESTS=ON ;;
        --skip-tests) TESTS=OFF ;; # The default since December 2026; still accepted.
        --clean) CLEAN=1 ;;
        --vnc-sound) VNC_SOUND=1 ;;
        --side=blue|--side=red|--side=neutral|--side=all) SIDE="${argument#--side=}" ;;
        --side=*) echo "ERROR: Unknown side: ${argument#--side=} (blue, red, neutral or all)" >&2; exit 1 ;;
        -h|--help) sed -n '4,37p' "$SCRIPT_DIR/build_and_run.sh" | sed 's/^# \{0,1\}//'; exit 0 ;;
        *) echo "ERROR: Unknown option: $argument (try --help)" >&2; exit 1 ;;
    esac
done

if [ "$SERVER_ONLY" -eq 1 ] && { [ "$TESTS" = ON ] || [ -n "$SIDE" ]; }; then
    echo "ERROR: --server-only goes with neither --tests nor --side." >&2
    exit 1
fi

case "${HARPOON_JOBS:-1}" in
    *[!0-9]*|0*) echo "ERROR: HARPOON_JOBS must be a number from 1: $HARPOON_JOBS" >&2; exit 1 ;;
esac

OS=$(uname -s)

if [ "$VNC_SOUND" -eq 1 ]; then
    if [ "$OS" != Linux ]; then
        echo "ERROR: --vnc-sound is for the Linux computer that runs the game. See docs/VNC_SOUND.md." >&2
        exit 1
    fi
    # The game's sound goes through libpulse, which reads this. 4713 is the end of the SSH tunnel.
    PULSE_SERVER="${PULSE_SERVER:-tcp:127.0.0.1:4713}"
    export PULSE_SERVER
fi

# Only a warning: the game can be played without sound.
check_vnc_sound() {
    [ "$VNC_SOUND" -eq 1 ] || return 0
    if ! command -v pactl >/dev/null 2>&1; then
        echo "WARNING: Cannot check the sound connection: pactl is missing (package pulseaudio-utils or libpulse)." >&2
    elif timeout 5 pactl info >/dev/null 2>&1; then
        echo "Sound goes to $PULSE_SERVER."
    else
        echo "WARNING: No sound server answers at $PULSE_SERVER. $1 See docs/VNC_SOUND.md." >&2
    fi
}

# Without a side, the client's start window asks for scenario and side, and starts
# the server itself. The computer commands every side without a player.
DESKTOP=1
if [ "$OS" = Linux ] && [ -z "${DISPLAY:-}${WAYLAND_DISPLAY:-}" ]; then DESKTOP=0; fi

QT_PREFIX="${QT_PREFIX:-}"
TOOLS_ENV="" # Set when the tools of old Macs are used.

# Print what is about to be installed, or stop if the user manages packages.
announce_install() {
    if [ "${HARPOON_NO_INSTALL:-0}" = 1 ]; then
        echo "ERROR: Missing: $1" >&2
        echo "Install with: $2" >&2
        exit 1
    fi
    echo "Installing: $1"
    echo "  $2"
}

find_brew() {
    command -v brew >/dev/null 2>&1 && return 0
    # A new Homebrew is not on PATH until the next terminal session.
    for candidate in /opt/homebrew/bin/brew /usr/local/bin/brew; do
        if [ -x "$candidate" ]; then
            eval "$("$candidate" shellenv)"
            return 0
        fi
    done
    return 1
}

find_macos_qt() {
    for candidate in "$QT_PREFIX" "$(brew --prefix qtbase 2>/dev/null)" "$(brew --prefix qt 2>/dev/null)" "$(brew --prefix)"; do
        if [ -n "$candidate" ] && [ -f "$candidate/lib/cmake/Qt6Widgets/Qt6WidgetsConfig.cmake" ]; then
            QT_PREFIX="$candidate"
            return 0
        fi
    done
    return 1
}

setup_apple_tools() {
    # Apple's tools provide the compiler, make and git.
    if ! xcode-select -p >/dev/null 2>&1; then
        announce_install "Apple Command Line Tools" "xcode-select --install"
        xcode-select --install >/dev/null 2>&1 || true
        case "$MACOS_VERSION" in
            10.14*) TOOLS_FOR=11.3.1 ;; 10.15*) TOOLS_FOR=12.4 ;; 11.*) TOOLS_FOR=13.2 ;; 12.*) TOOLS_FOR=14.2 ;; *) TOOLS_FOR="" ;;
        esac
        if [ -n "$TOOLS_FOR" ]; then
            echo "If macOS says the software is not available, get \"Command Line Tools for Xcode $TOOLS_FOR\""
            echo "from https://developer.apple.com/download/all/ (free Apple account) and install it."
        fi
        echo "Click Install in the window that opened. Waiting for it to finish (Ctrl-C to cancel)..."
        until xcode-select -p >/dev/null 2>&1; do sleep 5; done
    fi
}

# Homebrew makes no packages for Intel Macs since September 2026, runs only on macOS 11
# and newer, and stops on Intel in September 2027: https://docs.brew.sh/Support-Tiers
intel_mac() {
    # A terminal under Rosetta says x86_64 on Apple silicon too.
    [ "$(uname -m)" = x86_64 ] && [ "$(sysctl -n hw.optional.arm64 2>/dev/null || echo 0)" != 1 ]
}

# Apple's compilers before Xcode 15 do not know all of the C++20 used here.
compiler_is_new_enough() {
    printf '%s\n' '#include <bit>' '#include <numbers>' '#include <utility>' \
        'int main() {' \
        '    const auto [a, b] = std::pair{1, 2.0};' \
        '    const auto f = [&] { return a + b * std::numbers::pi; };' \
        '    return std::bit_cast<long long>(f()) == 0;' \
        '}' | c++ -std=c++20 -fsyntax-only -x c++ - >/dev/null 2>&1
}

# Compiler, CMake and Qt from conda-forge, which still builds for Intel Macs and
# keeps the packages of older macOS versions. Its installer, micromamba, is one file. It
# chooses what runs on this macOS and checks each download.
setup_intel_mac() {
    if find_brew && command -v cmake >/dev/null 2>&1 && find_macos_qt &&
            compiler_is_new_enough; then
        return 0
    fi
    case "$MACOS_VERSION" in
        10.[0-9]|10.[0-9].*|10.1[0-3]|10.1[0-3].*)
            echo "ERROR: Harpoon MP needs macOS 10.14 or newer; this is $MACOS_VERSION." >&2
            exit 1 ;;
    esac
    TOOLS_DIR="${HARPOON_TOOLS_DIR:-$HOME/.harpoon-tools}"
    case "$TOOLS_DIR" in
        *[[:space:]]*) echo "ERROR: The tools folder cannot have a space in its name: $TOOLS_DIR. Set HARPOON_TOOLS_DIR." >&2; exit 1 ;;
        /*) ;;
        *) echo "ERROR: HARPOON_TOOLS_DIR must be a full path." >&2; exit 1 ;;
    esac
    TOOLS_ENV="$TOOLS_DIR/env"
    set -- "clangxx>=17,<20" cctools ld64 "cmake>=3.20" "qt6-main>=6.4"
    # Installed again when the list or macOS itself changes, or if it was interrupted.
    WANTED="$* on macOS ${MACOS_VERSION%%.*}"
    if [ "$(cat "$TOOLS_DIR/installed" 2>/dev/null || true)" != "$WANTED" ]; then
        announce_install "compiler, CMake and Qt for Intel Macs, in $TOOLS_DIR (200 MB download)" \
            "micromamba create --prefix $TOOLS_ENV --channel conda-forge $*"
        mkdir -p "$TOOLS_DIR/micromamba"
        rm -f -- "$TOOLS_DIR/installed"
        rm -rf -- "$TOOLS_ENV"
        # The last version for macOS 10.13 and newer.
        ARCHIVE="$TOOLS_DIR/micromamba.tar.bz2"
        curl -fL --retry 3 -o "$ARCHIVE" https://conda.anaconda.org/conda-forge/osx-64/micromamba-2.5.0-1.tar.bz2
        if ! echo "a3b4390290481d5ea22fe8014cb99c857117013beea05ad95fd9268239e04a26  $ARCHIVE" | shasum -a 256 -c - >/dev/null; then
            echo "ERROR: The downloaded micromamba is damaged. Run this again." >&2
            rm -f -- "$ARCHIVE"
            exit 1
        fi
        tar -xjf "$ARCHIVE" -C "$TOOLS_DIR/micromamba" bin/micromamba
        rm -f -- "$ARCHIVE"
        # No settings of another conda on this Mac.
        "$TOOLS_DIR/micromamba/bin/micromamba" create --yes --no-rc --no-env \
            --root-prefix "$TOOLS_DIR/micromamba" --prefix "$TOOLS_ENV" \
            --platform osx-64 --override-channels --channel conda-forge "$@"
        rm -rf -- "$TOOLS_DIR/micromamba/pkgs" # The downloads.
        echo "$WANTED" >"$TOOLS_DIR/installed"
    fi
    # Only these two go on PATH: the folder has many other programs.
    mkdir -p "$TOOLS_DIR/bin"
    ln -sf "$TOOLS_ENV/bin/cmake" "$TOOLS_ENV/bin/ctest" "$TOOLS_DIR/bin/"
    PATH="$TOOLS_DIR/bin:$PATH"
    export PATH
    QT_PREFIX="$TOOLS_ENV"
}

setup_macos() {
    MACOS_VERSION=$(sw_vers -productVersion)
    if intel_mac; then
        setup_apple_tools
        setup_intel_mac
        return 0
    fi
    if ! find_brew; then
        BREW_INSTALLER="https://raw.githubusercontent.com/Homebrew/install/HEAD/install.sh"
        announce_install "Homebrew, the macOS package manager (https://brew.sh)" \
            "/bin/bash -c \"\$(curl -fsSL $BREW_INSTALLER)\""
        if [ ! -t 0 ]; then
            echo "ERROR: Homebrew's installer needs a terminal. Install it from https://brew.sh and run this again." >&2
            exit 1
        fi
        echo "Homebrew explains its changes and asks for your Mac password."
        INSTALL_SCRIPT=$(curl -fsSL "$BREW_INSTALLER")
        /bin/bash -c "$INSTALL_SCRIPT"
        find_brew || { echo "ERROR: Homebrew was not installed." >&2; exit 1; }
    fi
    setup_apple_tools
    MISSING=""
    command -v cmake >/dev/null 2>&1 || MISSING="$MISSING cmake"
    # qtbase is all the client needs; the full qt package is far larger.
    find_macos_qt || MISSING="$MISSING qtbase"
    if [ -n "$MISSING" ]; then
        announce_install "${MISSING# }" "brew install$MISSING"
        # shellcheck disable=SC2086 # Separate package names.
        brew install $MISSING
    fi
    find_macos_qt || { echo "ERROR: Qt 6 was not found after installing it. Try: brew reinstall qtbase" >&2; exit 1; }
}

setup_linux() {
    if ! command -v apt-get >/dev/null 2>&1; then
        # Other distributions: check for the tools and say what to install.
        for tool in git cmake make c++ pkill; do
            if ! command -v "$tool" >/dev/null 2>&1; then
                echo "ERROR: $tool is missing. Automatic setup supports Debian, Ubuntu and Linux Mint only." >&2
                echo "  Fedora: sudo dnf install gcc-c++ make cmake git procps-ng qt6-qtbase-devel" >&2
                echo "  Arch:   sudo pacman -S --needed base-devel cmake git procps-ng qt6-base" >&2
                exit 1
            fi
        done
        return 0
    fi
    MISSING=""
    PACKAGES="build-essential ca-certificates cmake git libgl-dev procps qt6-base-dev"
    [ "$VNC_SOUND" -eq 0 ] || PACKAGES="$PACKAGES libpulse0 pulseaudio-utils"
    for package in $PACKAGES; do
        case "$(dpkg-query -W -f='${Status}' "$package" 2>/dev/null || true)" in
            *"ok installed") ;;
            *) MISSING="$MISSING $package" ;;
        esac
    done
    [ -n "$MISSING" ] || return 0
    SUDO=""
    [ "$(id -u)" -eq 0 ] || SUDO="sudo"
    announce_install "${MISSING# }" "${SUDO:+$SUDO }apt-get install$MISSING"
    if [ -n "$SUDO" ] && ! command -v sudo >/dev/null 2>&1; then
        echo "ERROR: sudo is not available. Run the command above as root, then run this again." >&2
        exit 1
    fi
    # shellcheck disable=SC2086 # Separate package names; SUDO may be empty.
    if ! $SUDO apt-get update || ! $SUDO env DEBIAN_FRONTEND=noninteractive apt-get install -y $MISSING; then
        echo "ERROR: apt-get could not install the packages above." >&2
        echo "Harpoon MP needs Debian 12, Ubuntu 22.04, Linux Mint 21 or newer for Qt 6." >&2
        exit 1
    fi
}

# Ninja and ccache only make building faster, so the game is built without them if need be.
setup_faster_build() {
    MISSING=""
    command -v ninja >/dev/null 2>&1 || MISSING="ninja"
    command -v ccache >/dev/null 2>&1 || MISSING="${MISSING:+$MISSING }ccache"
    [ -n "$MISSING" ] || return 0
    if [ "$OS" = Darwin ] && ! intel_mac; then
        set -- brew install
    elif [ "$OS" = Linux ] && command -v apt-get >/dev/null 2>&1; then
        MISSING=$(echo "$MISSING" | sed 's/ninja/ninja-build/')
        set -- apt-get install -y
        if [ "$(id -u)" -ne 0 ]; then
            command -v sudo >/dev/null 2>&1 || return 0
            set -- sudo "$@"
        fi
    else
        return 0
    fi
    if [ "${HARPOON_NO_INSTALL:-0}" = 1 ]; then
        echo "Building would be faster with: $* $MISSING"
        return 0
    fi
    announce_install "$MISSING, for faster building" "$* $MISSING"
    # shellcheck disable=SC2086 # Separate package names.
    "$@" $MISSING || echo "WARNING: $MISSING could not be installed. Building goes on without." >&2
}

echo
echo "== Checking required software =="
case "$OS" in
    Darwin) setup_macos ;;
    Linux) setup_linux ;;
    *) echo "ERROR: Unsupported OS: $OS. On Windows, see docs/WINDOWS.md." >&2; exit 1 ;;
esac
setup_faster_build
echo "All required software is installed."
check_vnc_sound "Open the SSH tunnel while the game is being built."

if [ "$BUILD_ONLY" -eq 0 ]; then

# An unpacked ZIP has no history to update. Continue in a real checkout.
if [ ! -e "$SCRIPT_DIR/.git" ]; then
    HARPOON_DIR="${HARPOON_DIR:-$HOME/harpoon-mp}"
    echo
    echo "This folder is not a git checkout, so it cannot be updated."
    if [ ! -e "$HARPOON_DIR" ]; then
        echo "Downloading Harpoon MP to $HARPOON_DIR"
        git clone --branch version-2.7 https://github.com/snigrott/harpoon-mp.git "$HARPOON_DIR"
    elif [ ! -f "$HARPOON_DIR/build_and_run.sh" ] || [ ! -e "$HARPOON_DIR/.git" ]; then
        echo "ERROR: $HARPOON_DIR exists but is not a Harpoon MP checkout. Set HARPOON_DIR to another folder." >&2
        exit 1
    fi
    echo "Continuing in $HARPOON_DIR. Use that folder from now on."
    exec sh "$HARPOON_DIR/build_and_run.sh" "$@"
fi

# Protect local work. The documented --ff-only update should never overwrite it.
if [ -n "$(git status --porcelain)" ]; then
    echo "ERROR: The checkout has local changes. Commit/stash/review them before updating:" >&2
    git status --short >&2
    exit 1
fi

echo
BRANCH=$(git branch --show-current)
if [ -z "$BRANCH" ]; then
    echo "ERROR: This checkout is in detached-HEAD state. Switch to a branch first." >&2
    exit 1
fi
if [ "$BRANCH" != "version-2.7" ]; then
    echo "ERROR: Harpoon MP 2.7 builds must run from version-2.7; current branch is $BRANCH." >&2
    echo "Switch with: git switch version-2.7 && git pull --ff-only origin version-2.7" >&2
    exit 1
fi
echo "== Updating current branch: $BRANCH =="
# A fast-forward pull may leave a locally ahead branch unchanged. Refuse
# to launch it as "latest" and never reset/discard local commits.
LAUNCHER_BEFORE=$(git hash-object "$SCRIPT_DIR/build_and_run.sh")
git fetch origin
git pull --ff-only origin "$BRANCH"
if [ "$(git rev-parse HEAD)" != "$(git rev-parse "origin/$BRANCH")" ]; then
    echo "ERROR: Local HEAD differs from origin/$BRANCH; review local commits before rebuilding." >&2
    exit 1
fi

# If pull updated this launcher, use the refreshed script for this run.
if [ "$LAUNCHER_BEFORE" != "$(git hash-object "$SCRIPT_DIR/build_and_run.sh")" ]; then
    echo "Launcher updated; restarting with latest version."
    exec sh "$SCRIPT_DIR/build_and_run.sh" "$@"
fi

echo
echo "Revision:"
git log -1 --oneline

if [ "$SERVER_ONLY" -eq 0 ]; then # A server that people play on goes on while the new one is built.
echo
echo "== Stopping previous Harpoon MP instances before build =="
# A previously attached sim_server owns the ANSI dashboard/status bar. Stop it
# before CMake starts so its cursor-control output cannot overwrite compiler or
# test diagnostics in this terminal.
pkill -x sim_server 2>/dev/null || true
pkill -x sim_client 2>/dev/null || true
sleep 1

# Clear the old server dashboard before CMake writes compiler/test output.
# Reset attributes as well as clearing the visible screen and returning home.
if [ -t 1 ]; then
    printf '\033[0m\033[2J\033[H'
fi
fi # SERVER_ONLY

fi # BUILD_ONLY

echo
# Everything that makes the files of an earlier build unusable when it changes.
build_setup() {
    echo "$SCRIPT_DIR | $GENERATOR | $QT_PREFIX | $TOOLS_ENV | ${CXX:-} ${CXXFLAGS:-}"
    cmake --version | head -n 1
    if [ -n "$TOOLS_ENV" ]; then "$TOOLS_ENV/bin/clang++" --version; else "${CXX:-c++}" --version; fi 2>/dev/null | head -n 1
    if [ "$OS" = Darwin ]; then xcrun --show-sdk-version 2>/dev/null || true; fi
    # The version of Qt, wherever this system keeps it.
    cat "$QT_PREFIX"/lib/cmake/Qt6/Qt6ConfigVersion*.cmake /usr/lib*/cmake/Qt6/Qt6ConfigVersion*.cmake \
        /usr/lib/*/cmake/Qt6/Qt6ConfigVersion*.cmake 2>/dev/null | cksum
}

# Delete only the fixed generated build directory, not the checkout,
# scenario files, database, configuration, or diagnostic logs.
remove_build() {
    if [ "$BUILD_DIR" != "build" ] || [ -z "$SCRIPT_DIR" ] || [ "$SCRIPT_DIR" = "/" ]; then
        echo "ERROR: Refusing to remove unexpected build directory: $SCRIPT_DIR/$BUILD_DIR" >&2
        exit 1
    fi
    rm -rf -- "${SCRIPT_DIR:?}/$BUILD_DIR"
}

GENERATOR="Unix Makefiles"
if command -v ninja >/dev/null 2>&1; then GENERATOR=Ninja; fi
# Qt needs an explicit location on macOS.
set -- -G "$GENERATOR" -DCMAKE_BUILD_TYPE=Release
if [ "$OS" = Darwin ]; then
    set -- "$@" "-DCMAKE_PREFIX_PATH=$QT_PREFIX"
fi
if [ -n "$TOOLS_ENV" ]; then
    # Everything uses the C++ library that Qt here was built with, not the older one of macOS.
    set -- "$@" "-DCMAKE_C_COMPILER=$TOOLS_ENV/bin/clang" "-DCMAKE_CXX_COMPILER=$TOOLS_ENV/bin/clang++" \
        "-DCMAKE_OSX_SYSROOT=$(xcrun --sdk macosx --show-sdk-path)" \
        "-DCMAKE_OSX_DEPLOYMENT_TARGET=$(echo "$MACOS_VERSION" | cut -d. -f1,2)" \
        "-DCMAKE_CXX_FLAGS=-D_LIBCPP_DISABLE_AVAILABILITY" \
        "-DCMAKE_EXE_LINKER_FLAGS=-L$TOOLS_ENV/lib -Wl,-rpath,$TOOLS_ENV/lib"
fi

# Keep what is already compiled, unless it was made with other tools.
SETUP=$(build_setup)
SETUP_FILE="$BUILD_DIR/harpoon-setup.txt"
KEPT=0
if [ ! -e "$BUILD_DIR" ]; then
    echo "== Configuring a new build (tests: $TESTS) =="
elif [ "$CLEAN" -eq 1 ] || [ "$(cat "$SETUP_FILE" 2>/dev/null || true)" != "$SETUP" ]; then
    echo "== Removing the old build and configuring a new one (tests: $TESTS) =="
    remove_build
else
    KEPT=1
    echo "== Updating the existing build (tests: $TESTS) =="
fi
if ! cmake -S . -B "$BUILD_DIR" "$@" "-DBUILD_TESTING=$TESTS"; then
    [ "$KEPT" -eq 1 ] || exit 1
    echo "That did not work with the existing build. Starting again with a new one."
    remove_build
    KEPT=0
    cmake -S . -B "$BUILD_DIR" "$@" "-DBUILD_TESTING=$TESTS"
fi
echo "$SETUP" >"$SETUP_FILE"

# Make's own default is an unlimited number of jobs, which can exhaust memory. nproc knows how many
# processors this program may use; a container can have fewer than the computer it is on.
JOBS=$(nproc 2>/dev/null || getconf _NPROCESSORS_ONLN 2>/dev/null || echo 2)
CGROUP="${HARPOON_CGROUP:-/sys/fs/cgroup}" # Another one only to test this.
CPU_LIMIT=$(awk '$1 != "max" && $2 > 0 { n = int($1 / $2); print n < 1 ? 1 : n }' "$CGROUP/cpu.max" 2>/dev/null || true)
[ -z "$CPU_LIMIT" ] || [ "$JOBS" -le "$CPU_LIMIT" ] || JOBS=$CPU_LIMIT
# One job for each processor can too, and Linux kills the compiler when memory runs out. Measured
# with GCC: up to 1.4 GB for a file of the game (MainWindow.cpp), 1.9 GB for one of the tests.
JOB_MB=1600
[ "$TESTS" = OFF ] || JOB_MB=2048
MEMORY_MB=$(awk '/^MemAvailable:/ { print int($2 / 1024) }' /proc/meminfo 2>/dev/null || true)
# In a container that can be the memory of the whole computer. Its own limit is here. What is used
# only to keep files at hand counts as free.
LIMIT=$(cat "$CGROUP/memory.max" 2>/dev/null || echo max)
if [ "$LIMIT" != max ]; then
    USED=$(cat "$CGROUP/memory.current" 2>/dev/null || echo 0)
    FILES=$(awk '$1 == "inactive_file" { print $2 }' "$CGROUP/memory.stat" 2>/dev/null || true)
    LIMIT_MB=$(((LIMIT - USED + ${FILES:-0}) / 1048576))
    [ "$LIMIT_MB" -ge 0 ] || LIMIT_MB=0
    if [ -z "$MEMORY_MB" ] || [ "$LIMIT_MB" -lt "$MEMORY_MB" ]; then MEMORY_MB=$LIMIT_MB; fi
fi
if [ -n "$MEMORY_MB" ]; then
    MEMORY_JOBS=$((MEMORY_MB / JOB_MB))
    [ "$MEMORY_JOBS" -ge 1 ] || MEMORY_JOBS=1
    [ "$JOBS" -le "$MEMORY_JOBS" ] || JOBS=$MEMORY_JOBS
fi
JOBS="${HARPOON_JOBS:-$JOBS}"

echo
echo "== Building =="
echo "Files compiled at a time: $JOBS${MEMORY_MB:+ ($MEMORY_MB MB of memory free)}"
if [ "${MEMORY_MB:-$JOB_MB}" -lt "$JOB_MB" ]; then
    echo "WARNING: Little memory is free. If the compiler is \"Killed\", close other programs and run this again." >&2
fi
set --
[ "$SERVER_ONLY" -eq 0 ] || set -- --target sim_server
if ! cmake --build "$BUILD_DIR" --parallel "$JOBS" "$@"; then
    echo "ERROR: The build failed." >&2
    [ "$KEPT" -eq 0 ] || echo "If the reason is not clear, compile everything again: ./build_and_run.sh --clean" >&2
    exit 1
fi

if [ "$TESTS" = ON ]; then
    echo
    echo "== Running regression tests =="
    ctest --test-dir "$BUILD_DIR" --output-on-failure
fi

if [ "$SERVER_ONLY" -eq 1 ]; then
    [ -x "$BUILD_DIR/sim_server" ] || { echo "ERROR: Expected build/sim_server was not produced." >&2; exit 1; }
    echo
    echo "The server is built: $BUILD_DIR/sim_server, version $(git log -1 --format=%h 2>/dev/null || echo unknown)."
    echo "One that is running is still the old one until you restart it. Players need the same version."
    exit 0
fi

if [ ! -x "$BUILD_DIR/sim_server" ] || [ ! -x "$BUILD_DIR/sim_client" ]; then
    echo "ERROR: Expected build/sim_server and build/sim_client were not produced." >&2
    exit 1
fi

if [ "$BUILD_ONLY" -eq 1 ]; then
    echo
    if [ "$TESTS" = ON ]; then echo "Build and tests succeeded."; else echo "Build succeeded. The tests were left out; --tests builds and runs them."; fi
    exit 0
fi

echo
check_vnc_sound "The game starts without sound on the other computer."
mkdir -p logs
if [ "$DESKTOP" -eq 1 ] && [ -z "$SIDE" ]; then
    echo "== Opening the start window =="
    echo "Choose a scenario and a side there. Closing the game ends this session."
    STATUS=0
    "./$BUILD_DIR/sim_client" --start || STATUS=$?
    [ "$STATUS" -eq 0 ] || echo "ERROR: The game ended with an error ($STATUS). See the newest logs/client-start-*.log" >&2
    exit "$STATUS"
fi

CLIENT_LOG_STAMP=$(date +%Y%m%d-%H%M%S)
CLIENT_PIDS=""
if [ "$DESKTOP" -eq 0 ]; then
    echo "No graphical desktop found: starting the server without desktop clients."
else
    CLIENT_SIDES="$SIDE"
    [ "$SIDE" != all ] || CLIENT_SIDES="blue red neutral"
    for side in $CLIENT_SIDES; do
        CLIENT_LOG="logs/client-$side-$CLIENT_LOG_STAMP.log"
        echo "== Starting $side client =="
        HARPOON_CLIENT_LOG="$CLIENT_LOG" "./$BUILD_DIR/sim_client" "$side" "$SERVER_HOST" >"$CLIENT_LOG" 2>&1 &
        CLIENT_PIDS="$CLIENT_PIDS $!"
    done
    # A client that cannot open a window stops at once. Say so before the
    # server dashboard takes over the terminal.
    sleep 2
    for pid in $CLIENT_PIDS; do
        if ! kill -0 "$pid" 2>/dev/null; then
            echo "ERROR: A desktop client stopped immediately. Its log:" >&2
            tail -n 15 "logs/client-${CLIENT_SIDES%% *}-$CLIENT_LOG_STAMP.log" >&2
            # shellcheck disable=SC2086 # Separate process IDs.
            kill $CLIENT_PIDS 2>/dev/null || true
            exit 1
        fi
    done
    echo
    echo "Harpoon MP clients started."
    echo "  Revision:    $(git rev-parse --short HEAD)"
    echo "  Client logs: logs/client-*-$CLIENT_LOG_STAMP.log"
    case "$SIDE" in
        all) echo "  All sides have a player: no computer opponent." ;;
        neutral) echo "  The computer commands BLUE and RED after 20 seconds." ;;
        *) echo "  You play $SIDE. The computer commands the other side after 20 seconds,"
           echo "  unless somebody joins it from another computer." ;;
    esac
fi
echo
echo
echo
echo "== Starting live server console =="
echo "The server remains attached to this terminal for the fixed dashboard,"
echo "live events, and ANSI status colors. Press Ctrl-C to stop the session."
echo
echo "Local diagnostic mode enabled: press Ctrl+Shift+G in a client to toggle server truth."

cleanup() {
    echo
    echo "Stopping desktop clients..."
    # shellcheck disable=SC2086 # Separate process IDs.
    kill $CLIENT_PIDS 2>/dev/null || true
    # shellcheck disable=SC2086
    wait $CLIENT_PIDS 2>/dev/null || true
}
trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' HUP TERM
"./$BUILD_DIR/sim_server" "--bind=$SIM_SERVER_BIND" --debug-view "$SCENARIO"
