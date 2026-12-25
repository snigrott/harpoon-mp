#!/bin/sh
#
# build_and_run.sh
# Update, clean-build, test, and launch Harpoon MP with desktop clients and browser gateway.
#
# Run from anywhere inside the checkout:
#   ./build_and_run.sh
#
# This follows docs/BUILDING.md and docs/RUNNING.md. It intentionally exits
# before launch if the source update, configure, build, or regression tests fail.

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
SERVER_LOG="server.log"

# Always operate from the repository root containing this script.
SCRIPT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
cd "$SCRIPT_DIR"

echo "== Harpoon MP 2.5 update/clean-build/run =="
echo "Repository: $SCRIPT_DIR"

if ! command -v git >/dev/null 2>&1; then
    echo "ERROR: git is not installed or not in PATH." >&2
    exit 1
fi
if ! command -v cmake >/dev/null 2>&1; then
    echo "ERROR: cmake is not installed or not in PATH. See docs/BUILDING.md." >&2
    exit 1
fi
if ! command -v curl >/dev/null 2>&1; then
    echo "ERROR: curl is required to check the browser gateway health endpoint." >&2
    exit 1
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

# Match docs/BUILDING.md. Homebrew Qt needs an explicit prefix on macOS.
case "$(uname -s)" in
    Darwin)
        if ! command -v brew >/dev/null 2>&1; then
            echo "ERROR: Homebrew is required by the documented macOS build. See docs/BUILDING.md." >&2
            exit 1
        fi
        QT_PREFIX=$(brew --prefix qt)
        if ! brew list --versions openssl@3 >/dev/null 2>&1; then
            echo "ERROR: OpenSSL 3 is required for the web gateway. Install it with: brew install openssl@3" >&2
            exit 1
        fi
        OPENSSL_PREFIX=$(brew --prefix openssl@3)
        cmake -S . -B "$BUILD_DIR" \
            -G "Unix Makefiles" \
            -DCMAKE_PREFIX_PATH="$QT_PREFIX" \
            -DOPENSSL_ROOT_DIR="$OPENSSL_PREFIX" \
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

if [ ! -d web-gateway ] || [ ! -d web-ui ]; then
    echo "ERROR: web-gateway/ or web-ui/ is missing from version-2.5. Check the checkout before building." >&2
    exit 1
fi

echo
echo "== Configuring and building browser gateway =="
case "$(uname -s)" in
    Darwin)
        cmake -S web-gateway -B "$WEB_BUILD_DIR" \
            -DCMAKE_BUILD_TYPE=Release \
            -DOPENSSL_ROOT_DIR="$OPENSSL_PREFIX"
        ;;
    Linux)
        cmake -S web-gateway -B "$WEB_BUILD_DIR" \
            -DCMAKE_BUILD_TYPE=Release
        ;;
esac
cmake --build "$WEB_BUILD_DIR" --parallel

if [ ! -x "$WEB_BUILD_DIR/harpoon_web_gateway" ]; then
    echo "ERROR: Web gateway executable was not produced." >&2
    exit 1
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
echo "== Starting BLUE client =="
HARPOON_CLIENT_LOG="logs/client-blue-$CLIENT_LOG_STAMP.log" "./$BUILD_DIR/sim_client" blue "$SERVER_HOST" >"logs/client-blue-$CLIENT_LOG_STAMP.log" 2>&1 &
BLUE_PID=$!

echo "== Starting RED client =="
HARPOON_CLIENT_LOG="logs/client-red-$CLIENT_LOG_STAMP.log" "./$BUILD_DIR/sim_client" red "$SERVER_HOST" >"logs/client-red-$CLIENT_LOG_STAMP.log" 2>&1 &
RED_PID=$!

echo "== Starting NEUTRAL client =="
HARPOON_CLIENT_LOG="logs/client-neutral-$CLIENT_LOG_STAMP.log" "./$BUILD_DIR/sim_client" neutral "$SERVER_HOST" >"logs/client-neutral-$CLIENT_LOG_STAMP.log" 2>&1 &
NEUTRAL_PID=$!

echo
echo "Harpoon MP clients started."
echo "  Revision:    $(git rev-parse --short HEAD)"
echo "  Blue PID:    $BLUE_PID"
echo "  Red PID:     $RED_PID"
echo "  Neutral PID: $NEUTRAL_PID"
echo "  Client logs: logs/client-{blue,red,neutral}-$CLIENT_LOG_STAMP.log"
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
    kill "$WEB_GATEWAY_PID" "$BLUE_PID" "$RED_PID" "$NEUTRAL_PID" 2>/dev/null || true
    wait "$WEB_GATEWAY_PID" "$BLUE_PID" "$RED_PID" "$NEUTRAL_PID" 2>/dev/null || true
}
trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' HUP TERM
"./$BUILD_DIR/sim_server" "--bind=$SIM_SERVER_BIND" --debug-view "$SCENARIO"
