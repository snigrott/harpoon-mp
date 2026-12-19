#!/bin/sh
#
# build_and_run.sh
# Update, clean-build, test, and launch a complete local Harpoon MP 2.4 session.
#
# Run from anywhere inside the checkout:
#   ./build_and_run.sh
#
# This follows docs/BUILDING.md and docs/RUNNING.md. It intentionally exits
# before launch if the source update, configure, build, or regression tests fail.

set -eu

BRANCH="version-2.4"
BUILD_DIR="build"
SCENARIO="scenarios/default.json"
SERVER_HOST="127.0.0.1"
SERVER_LOG="server.log"

# Always operate from the repository root containing this script.
SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
cd "$SCRIPT_DIR"

echo "== Harpoon MP 2.4 update/clean-build/run =="
echo "Repository: $SCRIPT_DIR"

if ! command -v git >/dev/null 2>&1; then
    echo "ERROR: git is not installed or not in PATH." >&2
    exit 1
fi
if ! command -v cmake >/dev/null 2>&1; then
    echo "ERROR: cmake is not installed or not in PATH. See docs/BUILDING.md." >&2
    exit 1
fi

# Protect local work. The documented --ff-only update should never overwrite it.
if [ -n "$(git status --porcelain)" ]; then
    echo "ERROR: The checkout has local changes. Commit/stash/review them before updating:" >&2
    git status --short >&2
    exit 1
fi

echo
echo "== Updating $BRANCH =="
if [ "$(git branch --show-current)" != "$BRANCH" ]; then
    echo "ERROR: Expected $BRANCH. Switch explicitly before running this launcher." >&2
    exit 1
fi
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
sleep 1

# Clear the old server dashboard before CMake writes compiler/test output.
# Reset attributes as well as clearing the visible screen and returning home.
if [ -t 1 ]; then
    printf '\033[0m\033[2J\033[H'
fi

echo
echo "== Removing existing local build =="
# Delete only the fixed generated build directory, not the checkout,
# scenario files, database, configuration, or diagnostic logs.
if [ "$BUILD_DIR" != "build" ] || [ -z "$SCRIPT_DIR" ] || [ "$SCRIPT_DIR" = "/" ]; then
    echo "ERROR: Refusing to remove unexpected build directory: $SCRIPT_DIR/$BUILD_DIR" >&2
    exit 1
fi
rm -rf -- "$SCRIPT_DIR/$BUILD_DIR"

echo
echo "== Configuring fresh Release build with tests =="

# Match docs/BUILDING.md. Homebrew Qt needs an explicit prefix on macOS.
case "$(uname -s)" in
    Darwin)
        if ! command -v brew >/dev/null 2>&1; then
            echo "ERROR: Homebrew is required by the documented macOS build. See docs/BUILDING.md." >&2
            exit 1
        fi
        QT_PREFIX=$(brew --prefix qt)
        cmake -S . -B "$BUILD_DIR" \
            -G "Unix Makefiles" \
            -DCMAKE_PREFIX_PATH="$QT_PREFIX" \
            -DCMAKE_BUILD_TYPE=Release \
            -DBUILD_TESTING=ON
        ;;
    Linux)
        cmake -S . -B "$BUILD_DIR" \
            -G "Unix Makefiles" \
            -DCMAKE_BUILD_TYPE=Release \
            -DBUILD_TESTING=ON
        ;;
    *)
        echo "ERROR: Unsupported OS: $(uname -s). See docs/BUILDING.md." >&2
        exit 1
        ;;
esac

echo
echo "== Building =="
cmake --build "$BUILD_DIR" --parallel

echo
echo "== Running regression tests =="
ctest --test-dir "$BUILD_DIR" --output-on-failure

if [ ! -x "$BUILD_DIR/sim_server" ] || [ ! -x "$BUILD_DIR/sim_client" ]; then
    echo "ERROR: Expected build/sim_server and build/sim_client were not produced." >&2
    exit 1
fi

echo
mkdir -p logs
CLIENT_LOG_STAMP=$(date +%Y%m%d-%H%M%S)
echo "== Starting BLUE client =="
"./$BUILD_DIR/sim_client" blue "$SERVER_HOST" >"logs/client-blue-$CLIENT_LOG_STAMP.log" 2>&1 &
BLUE_PID=$!

echo "== Starting RED client =="
"./$BUILD_DIR/sim_client" red "$SERVER_HOST" >"logs/client-red-$CLIENT_LOG_STAMP.log" 2>&1 &
RED_PID=$!

echo "== Starting NEUTRAL client =="
"./$BUILD_DIR/sim_client" neutral "$SERVER_HOST" >"logs/client-neutral-$CLIENT_LOG_STAMP.log" 2>&1 &
NEUTRAL_PID=$!

echo
echo "Harpoon MP clients started."
echo "  Revision:    $(git rev-parse --short HEAD)"
echo "  Blue PID:    $BLUE_PID"
echo "  Red PID:     $RED_PID"
echo "  Neutral PID: $NEUTRAL_PID"
echo "  Client logs: logs/client-{blue,red,neutral}-$CLIENT_LOG_STAMP.log"
echo
echo "== Starting live server console =="
echo "The server remains attached to this terminal for the fixed dashboard,"
echo "live events, and ANSI status colors. Press Ctrl-C to stop the server."
echo

# Keep sim_server in the foreground. The server writes its authoritative
# diagnostic logfile itself; redirecting stdout here would make it non-TTY
# and disable the interactive dashboard and automatic terminal colors.
echo "Local diagnostic mode enabled: press G in a client to toggle server truth."
exec "./$BUILD_DIR/sim_server" --debug-view "$SCENARIO"
