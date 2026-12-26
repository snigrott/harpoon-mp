#!/bin/sh
#
# build_and_run.sh
# Install what is missing, update, clean-build, test, and launch Harpoon MP
# with desktop clients and browser gateway. macOS and Debian/Ubuntu Linux.
#
#   ./build_and_run.sh               Get the latest version-2.5 and play.
#   ./build_and_run.sh --side=blue   Play that side without being asked: blue,
#                                    red, neutral (watch) or all (one window for
#                                    each side and no computer opponent).
#   ./build_and_run.sh --build-only  Build and test this folder exactly as it
#                                    is: no update, no launch.
#
# Works from a git checkout or from an unpacked GitHub ZIP. A ZIP cannot be
# updated, so the script then makes a checkout in ~/harpoon-mp (or HARPOON_DIR)
# and continues there.
#
# Set HARPOON_NO_INSTALL=1 to be told what is missing instead of installing it.
# It exits before launch if the update, configure, build, or tests fail.

set -eu

BUILD_DIR="build"
WEB_BUILD_DIR="build-web-gateway"
WEB_GATEWAY_SERVER="${WEB_GATEWAY_SERVER:-127.0.0.1}"
WEB_GATEWAY_BIND="${WEB_GATEWAY_BIND:-127.0.0.1}"
WEB_GATEWAY_PORT="${WEB_GATEWAY_PORT:-8088}"
WEB_GATEWAY_UDP_PORT="${WEB_GATEWAY_UDP_PORT:-7777}"
WEB_GATEWAY_ALLOWED_HOSTS="${WEB_GATEWAY_ALLOWED_HOSTS:-}"
SIM_SERVER_BIND="${SIM_SERVER_BIND:-0.0.0.0}"
SCENARIO="scenarios/default.json"
SERVER_HOST="127.0.0.1"

# Always operate from the repository root containing this script.
SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
cd "$SCRIPT_DIR"

echo "== Harpoon MP 2.5 update/clean-build/run =="
echo "Repository: $SCRIPT_DIR"

BUILD_ONLY=0
SIDE=""
for argument in "$@"; do
    case "$argument" in
        --build-only) BUILD_ONLY=1 ;;
        --side=blue|--side=red|--side=neutral|--side=all) SIDE="${argument#--side=}" ;;
        --side=*) echo "ERROR: Unknown side: ${argument#--side=} (blue, red, neutral or all)" >&2; exit 1 ;;
        -h|--help) sed -n '3,19p' "$SCRIPT_DIR/build_and_run.sh" | sed 's/^# \{0,1\}//'; exit 0 ;;
        *) echo "ERROR: Unknown option: $argument (try --help)" >&2; exit 1 ;;
    esac
done

OS=$(uname -s)

# Ask before the build, so that it can run unattended. The computer commands
# every side without a player.
DESKTOP=1
if [ "$OS" = Linux ] && [ -z "${DISPLAY:-}${WAYLAND_DISPLAY:-}" ]; then DESKTOP=0; fi
if [ "$BUILD_ONLY" -eq 0 ] && [ -z "$SIDE" ] && [ "$DESKTOP" -eq 1 ]; then
    if [ -t 0 ]; then
        echo
        echo "Which side do you want to play?"
        echo "  1) BLUE     the computer commands RED"
        echo "  2) RED      the computer commands BLUE"
        echo "  3) NEUTRAL  watch the computer command both"
        echo "  4) All      one window for each side, no computer opponent"
        while [ -z "$SIDE" ]; do
            printf 'Choose 1-4 [1]: '
            read -r ANSWER || ANSWER=1
            case "$ANSWER" in
                ""|1|[Bb]|[Bb][Ll][Uu][Ee]) SIDE=blue ;;
                2|[Rr]|[Rr][Ee][Dd]) SIDE=red ;;
                3|[Nn]|[Nn][Ee][Uu][Tt][Rr][Aa][Ll]) SIDE=neutral ;;
                4|[Aa]|[Aa][Ll][Ll]) SIDE=all ;;
                *) echo "Please type 1, 2, 3 or 4." ;;
            esac
        done
    else
        SIDE=blue
        echo "No terminal to ask which side to play: using BLUE. Choose with --side=."
    fi
    # A restart after an update must not ask again.
    set -- "$@" "--side=$SIDE"
fi

QT_PREFIX="${QT_PREFIX:-}"
OPENSSL_PREFIX=""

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

setup_macos() {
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
    # Apple's tools provide the compiler, make and git.
    if ! xcode-select -p >/dev/null 2>&1; then
        announce_install "Apple Command Line Tools" "xcode-select --install"
        xcode-select --install >/dev/null 2>&1 || true
        echo "Click Install in the window that opened. Waiting for it to finish (Ctrl-C to cancel)..."
        until xcode-select -p >/dev/null 2>&1; do sleep 5; done
    fi
    MISSING=""
    command -v cmake >/dev/null 2>&1 || MISSING="$MISSING cmake"
    # qtbase is all the client needs; the full qt package is far larger.
    find_macos_qt || MISSING="$MISSING qtbase"
    brew list --versions openssl@3 >/dev/null 2>&1 || MISSING="$MISSING openssl@3"
    if [ -n "$MISSING" ]; then
        announce_install "${MISSING# }" "brew install$MISSING"
        # shellcheck disable=SC2086 # Separate package names.
        brew install $MISSING
    fi
    find_macos_qt || { echo "ERROR: Qt 6 was not found after installing it. Try: brew reinstall qtbase" >&2; exit 1; }
    OPENSSL_PREFIX=$(brew --prefix openssl@3)
}

setup_linux() {
    if ! command -v apt-get >/dev/null 2>&1; then
        # Other distributions: check for the tools and say what to install.
        for tool in git cmake make c++ curl pkill; do
            if ! command -v "$tool" >/dev/null 2>&1; then
                echo "ERROR: $tool is missing. Automatic setup supports Debian and Ubuntu only." >&2
                echo "  Fedora: sudo dnf install gcc-c++ make cmake git curl procps-ng qt6-qtbase-devel openssl-devel" >&2
                echo "  Arch:   sudo pacman -S --needed base-devel cmake git curl procps-ng qt6-base openssl" >&2
                exit 1
            fi
        done
        return 0
    fi
    MISSING=""
    for package in build-essential ca-certificates cmake curl git libgl-dev libssl-dev procps qt6-base-dev; do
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
        echo "Harpoon MP needs Debian 12, Ubuntu 22.04 or newer for Qt 6 and OpenSSL 3." >&2
        exit 1
    fi
}

echo
echo "== Checking required software =="
case "$OS" in
    Darwin) setup_macos ;;
    Linux) setup_linux ;;
    *) echo "ERROR: Unsupported OS: $OS. On Windows, see docs/WINDOWS.md." >&2; exit 1 ;;
esac
echo "All required software is installed."

if [ "$BUILD_ONLY" -eq 0 ]; then

# An unpacked ZIP has no history to update. Continue in a real checkout.
if [ ! -e "$SCRIPT_DIR/.git" ]; then
    HARPOON_DIR="${HARPOON_DIR:-$HOME/harpoon-mp}"
    echo
    echo "This folder is not a git checkout, so it cannot be updated."
    if [ ! -e "$HARPOON_DIR" ]; then
        echo "Downloading Harpoon MP to $HARPOON_DIR"
        git clone --branch version-2.5 https://github.com/snigrott/harpoon-mp.git "$HARPOON_DIR"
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
if [ "$BRANCH" != "version-2.5" ]; then
    echo "ERROR: Harpoon MP 2.5 builds must run from version-2.5; current branch is $BRANCH." >&2
    echo "Switch with: git switch version-2.5 && git pull --ff-only origin version-2.5" >&2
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

echo
echo "== Stopping previous Harpoon MP instances before build =="
# A previously attached sim_server owns the ANSI dashboard/status bar. Stop it
# before CMake starts so its cursor-control output cannot overwrite compiler or
# test diagnostics in this terminal.
pkill -x sim_server 2>/dev/null || true
pkill -x sim_client 2>/dev/null || true
pkill -x harpoon_web_gateway 2>/dev/null || true
sleep 1

# Clear the old server dashboard before CMake writes compiler/test output.
# Reset attributes as well as clearing the visible screen and returning home.
if [ -t 1 ]; then
    printf '\033[0m\033[2J\033[H'
fi

fi # BUILD_ONLY

echo
echo "== Removing existing local build =="
# Delete only the fixed generated build directory, not the checkout,
# scenario files, database, configuration, or diagnostic logs.
if [ "$BUILD_DIR" != "build" ] || [ -z "$SCRIPT_DIR" ] || [ "$SCRIPT_DIR" = "/" ]; then
    echo "ERROR: Refusing to remove unexpected build directory: $SCRIPT_DIR/$BUILD_DIR" >&2
    exit 1
fi
rm -rf -- "$SCRIPT_DIR/$BUILD_DIR" "$SCRIPT_DIR/$WEB_BUILD_DIR"

echo
echo "== Configuring fresh Release build with tests =="

# Homebrew's Qt and OpenSSL need explicit locations on macOS.
set -- -G "Unix Makefiles" -DCMAKE_BUILD_TYPE=Release
if [ "$OS" = Darwin ]; then
    set -- "$@" "-DCMAKE_PREFIX_PATH=$QT_PREFIX" "-DOPENSSL_ROOT_DIR=$OPENSSL_PREFIX"
fi
cmake -S . -B "$BUILD_DIR" "$@" -DBUILD_TESTING=ON

# Make's own default is an unlimited number of jobs, which can exhaust memory.
JOBS=$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 2)

echo
echo "== Building =="
cmake --build "$BUILD_DIR" --parallel "$JOBS"

echo
echo "== Running regression tests =="
ctest --test-dir "$BUILD_DIR" --output-on-failure

if [ ! -x "$BUILD_DIR/sim_server" ] || [ ! -x "$BUILD_DIR/sim_client" ]; then
    echo "ERROR: Expected build/sim_server and build/sim_client were not produced." >&2
    exit 1
fi

if [ ! -d web-gateway ] || [ ! -d web-ui ]; then
    echo "ERROR: web-gateway/ or web-ui/ is missing from version-2.5. Check the checkout before building." >&2
    exit 1
fi

echo
echo "== Configuring and building browser gateway =="
cmake -S web-gateway -B "$WEB_BUILD_DIR" "$@"
cmake --build "$WEB_BUILD_DIR" --parallel "$JOBS"

if [ ! -x "$WEB_BUILD_DIR/harpoon_web_gateway" ]; then
    echo "ERROR: Web gateway executable was not produced." >&2
    exit 1
fi

if [ "$BUILD_ONLY" -eq 1 ]; then
    echo
    echo "Build and tests succeeded."
    exit 0
fi

echo
mkdir -p logs
echo "== Starting browser gateway =="
WEB_LOG_STAMP=$(date +%Y%m%d-%H%M%S)
"./$WEB_BUILD_DIR/harpoon_web_gateway" \
    --server "$WEB_GATEWAY_SERVER" \
    --udp-port "$WEB_GATEWAY_UDP_PORT" \
    --bind "$WEB_GATEWAY_BIND" \
    --http-port "$WEB_GATEWAY_PORT" \
    --web-root "$SCRIPT_DIR/web-ui" \
    --allowed-host "$WEB_GATEWAY_ALLOWED_HOSTS" \
    >"logs/web-gateway-$WEB_LOG_STAMP.log" 2>&1 &
WEB_GATEWAY_PID=$!

case "$WEB_GATEWAY_BIND" in
    0.0.0.0|127.0.0.1) WEB_HEALTH_HOST=127.0.0.1 ;;
    *) WEB_HEALTH_HOST="$WEB_GATEWAY_BIND" ;;
esac
WEB_READY=0
WEB_ATTEMPT=0
while [ "$WEB_ATTEMPT" -lt 10 ]; do
    if curl -fsS "http://$WEB_HEALTH_HOST:$WEB_GATEWAY_PORT/health" >/dev/null 2>&1; then
        WEB_READY=1
        break
    fi
    if ! kill -0 "$WEB_GATEWAY_PID" 2>/dev/null; then
        break
    fi
    WEB_ATTEMPT=$((WEB_ATTEMPT + 1))
    sleep 1
done
if [ "$WEB_READY" -ne 1 ]; then
    echo "ERROR: Browser gateway did not become healthy. See logs/web-gateway-$WEB_LOG_STAMP.log" >&2
    kill "$WEB_GATEWAY_PID" 2>/dev/null || true
    exit 1
fi

echo
echo "Browser gateway started."
echo "  URL:       http://127.0.0.1:$WEB_GATEWAY_PORT/"
echo "  PID:       $WEB_GATEWAY_PID"
echo "  Log:       logs/web-gateway-$WEB_LOG_STAMP.log"
echo "  Sim host:  $WEB_GATEWAY_SERVER:$WEB_GATEWAY_UDP_PORT/udp"
echo "  Bind:      $WEB_GATEWAY_BIND"

CLIENT_LOG_STAMP=$(date +%Y%m%d-%H%M%S)
CLIENT_PIDS=""
if [ "$DESKTOP" -eq 0 ]; then
    echo "No graphical desktop found: starting the server and browser gateway without desktop clients."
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
            kill "$WEB_GATEWAY_PID" $CLIENT_PIDS 2>/dev/null || true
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
           echo "  unless somebody joins it from another computer or the browser." ;;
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
    echo "Stopping browser gateway and desktop clients..."
    # shellcheck disable=SC2086 # Separate process IDs.
    kill "$WEB_GATEWAY_PID" $CLIENT_PIDS 2>/dev/null || true
    # shellcheck disable=SC2086
    wait "$WEB_GATEWAY_PID" $CLIENT_PIDS 2>/dev/null || true
}
trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' HUP TERM
"./$BUILD_DIR/sim_server" "--bind=$SIM_SERVER_BIND" --debug-view "$SCENARIO"
