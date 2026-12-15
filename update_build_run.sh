#!/bin/sh
#
# update_build_run.sh
# Update, build, test, and launch a complete local Harpoon MP 2.2 session.
#
# Run from anywhere inside the checkout:
#   ./update_build_run.sh
#
# This follows docs/BUILDING.md and docs/RUNNING.md. It intentionally exits
# before launch if the source update, configure, build, or regression tests fail.

set -eu

BRANCH="version-2.2"
BUILD_DIR="build"
SCENARIO="scenarios/default.json"
SERVER_HOST="127.0.0.1"
SERVER_LOG="server.log"

# Always operate from the repository root containing this script.
SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
cd "$SCRIPT_DIR"

echo "== Harpoon MP 2.2 update/build/run =="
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
git fetch origin
git switch "$BRANCH"
git pull --ff-only origin "$BRANCH"

echo
echo "Revision:"
git log -1 --oneline

echo
echo "== Configuring Release build with tests =="

# Match docs/BUILDING.md. Homebrew Qt needs an explicit prefix on macOS.
case "$(uname -s)" in
    Darwin)
        if ! command -v brew >/dev/null 2>&1; then
            echo "ERROR: Homebrew is required by the documented macOS build. See docs/BUILDING.md." >&2
            exit 1
        fi
        QT_PREFIX=$(brew --prefix qt)
        cmake -S . -B "$BUILD_DIR" \
            -DCMAKE_PREFIX_PATH="$QT_PREFIX" \
            -DCMAKE_BUILD_TYPE=Release \
            -DBUILD_TESTING=ON
        ;;
    Linux)
        cmake -S . -B "$BUILD_DIR" \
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
echo "== Stopping previous Harpoon MP instances =="
pkill -x sim_server 2>/dev/null || true
pkill -x sim_client 2>/dev/null || true

# Give the old server a moment to release UDP 7777.
sleep 1

echo
echo "== Starting server =="
: > "$SERVER_LOG"
"./$BUILD_DIR/sim_server" "$SCENARIO" >"$SERVER_LOG" 2>&1 &
SERVER_PID=$!

# Catch immediate scenario/bind/startup failures before opening clients.
sleep 1
if ! kill -0 "$SERVER_PID" 2>/dev/null; then
    echo "ERROR: sim_server exited during startup. Last server log lines:" >&2
    tail -n 40 "$SERVER_LOG" >&2 || true
    exit 1
fi

echo "== Starting BLUE client =="
"./$BUILD_DIR/sim_client" blue "$SERVER_HOST" >/dev/null 2>&1 &
BLUE_PID=$!

echo "== Starting RED client =="
"./$BUILD_DIR/sim_client" red "$SERVER_HOST" >/dev/null 2>&1 &
RED_PID=$!

echo
echo "Harpoon MP is running."
echo "  Revision:    $(git rev-parse --short HEAD)"
echo "  Server PID:  $SERVER_PID"
echo "  Blue PID:    $BLUE_PID"
echo "  Red PID:     $RED_PID"
echo "  Server log:  $SCRIPT_DIR/$SERVER_LOG"
echo
echo "Watch server output with:"
echo "  tail -f $SERVER_LOG"
echo
echo "Stop the local session with:"
echo "  pkill -x sim_server; pkill -x sim_client"
