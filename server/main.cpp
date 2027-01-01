#include "chat.hpp"
#include "startup.hpp"
#include "lifecycle.hpp"
#include "console.hpp"
#include "network_settings.hpp"
#include "picture_packing.hpp"
#include "unit_command.hpp"
#include "scenario_hunt.hpp"
#include "sim_core.hpp"
#include "computer_players.hpp"
#include "decision_windows.hpp"
#include "player_name.hpp"
#include "turn_report.hpp"
#include "scenario_files.hpp"
#include "game_clock.hpp"
#include "game_journal.hpp"
#include "snapshot_diagnostics.hpp"
#include "database_maintenance.hpp"
#include "range_presentation.hpp"
#include "rate_limiter.hpp"

#include "version_info.hpp"
#include "harpoon_version.hpp"
#include "enet_library.hpp"
#include "public_address.hpp"
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <chrono>
#include <thread>
#include <unordered_map>
#include <filesystem>
#include <string>
#include <algorithm>
#include <atomic>
#include <charconv>
#include <optional>
#include <cstddef>
#include <deque>
#include <initializer_list>
#include <iterator>
#include <map>
#include <memory>
#include <vector>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <ctime>
#include <csignal>
#ifdef _WIN32
#include "windows_support.hpp"
#include <process.h>
#else
#include <unistd.h>
#include <sys/ioctl.h>
#include <arpa/inet.h>
#include <execinfo.h>
#include <fcntl.h>
#endif

static bool terminal_dashboard = false;
static std::atomic<bool> input_closed{false}; // whoever started the server is gone.

enum class CrashCheckpoint : sig_atomic_t {
    Startup = 0,
    NetworkEvents,
    SimulationTick,
    EventLog,
    SideEvents,
    SnapshotBuild,
    SnapshotEncode,
    NetworkSend,
    NetworkFlush,
    Dashboard
};

// Only a small signal-safe integer is changed during normal execution. The
// handler maps it to a static string and never inspects Simulation or STL state.
static volatile sig_atomic_t crash_checkpoint =
    static_cast<sig_atomic_t>(CrashCheckpoint::Startup);

static const char* crash_checkpoint_name(sig_atomic_t value) {
    switch (static_cast<CrashCheckpoint>(value)) {
        case CrashCheckpoint::NetworkEvents: return "network event processing";
        case CrashCheckpoint::SimulationTick: return "simulation.tick (in progress)";
        case CrashCheckpoint::EventLog: return "simulation event-log drain";
        case CrashCheckpoint::SideEvents: return "side-event transmission";
        case CrashCheckpoint::SnapshotBuild: return "snapshot construction";
        case CrashCheckpoint::SnapshotEncode: return "snapshot encoding";
        case CrashCheckpoint::NetworkSend: return "ENet packet creation/send";
        case CrashCheckpoint::NetworkFlush: return "ENet host flush";
        case CrashCheckpoint::Dashboard: return "terminal dashboard update";
        case CrashCheckpoint::Startup: return "startup or unclassified";
    }
    return "unknown";
}

static void set_crash_checkpoint(CrashCheckpoint checkpoint) {
    crash_checkpoint = static_cast<sig_atomic_t>(checkpoint);
}

#ifdef _WIN32
static void install_crash_handlers(const std::filesystem::path& path) {
    windows_support::install_crash_handlers([] { return crash_checkpoint_name(crash_checkpoint); }, path);
}
#else
static std::string crash_log_storage;
static const char* crash_log_path = nullptr;
static void crash_signal_handler(int signal_number) {
    // open/write/close/_exit are async-signal-safe. backtrace() is best-effort
    // diagnostic support supplied by execinfo on macOS and Linux; it is not
    // used to resume execution.
    const int fd = ::open(crash_log_path, O_WRONLY | O_CREAT | O_APPEND, 0644);
    if (fd >= 0) {
        const char prefix[] = "\n=== HARPOON SERVER FATAL SIGNAL ===\nSignal: ";
        (void)::write(fd, prefix, sizeof(prefix) - 1);
        char number[16];
        size_t count = 0;
        unsigned int value = signal_number < 0
            ? static_cast<unsigned int>(-signal_number)
            : static_cast<unsigned int>(signal_number);
        do {
            number[count++] = static_cast<char>('0' + (value % 10));
            value /= 10;
        } while (value != 0 && count < sizeof(number));
        if (signal_number < 0) (void)::write(fd, "-", 1);
        while (count > 0) (void)::write(fd, &number[--count], 1);
        static constexpr char checkpoint_prefix[] = "\nLast server checkpoint: ";
        (void)::write(fd, checkpoint_prefix, sizeof(checkpoint_prefix) - 1);
        const char* checkpoint = crash_checkpoint_name(crash_checkpoint);
        size_t length = 0;
        while (checkpoint[length] != '\0') ++length;
        (void)::write(fd, checkpoint, length);
        static constexpr char backtrace_prefix[] = "\nNative backtrace (best effort):\n";
        (void)::write(fd, backtrace_prefix, sizeof(backtrace_prefix) - 1);
        void* frames[64];
        const int frame_count = ::backtrace(frames, 64);
        if (frame_count > 0) ::backtrace_symbols_fd(frames, frame_count, fd);
        static constexpr char suffix[] = "=== END FATAL SIGNAL ===\n";
        (void)::write(fd, suffix, sizeof(suffix) - 1);
        (void)::close(fd);
    }
    _exit(128 + signal_number);
}

static void install_crash_handlers(const std::filesystem::path& path) {
    crash_log_storage = path.native();
    crash_log_path = crash_log_storage.c_str();
    struct sigaction action{};
    action.sa_handler = crash_signal_handler;
    sigemptyset(&action.sa_mask);
    action.sa_flags = SA_RESETHAND;
    for (const int signal_number : {SIGSEGV, SIGABRT, SIGBUS, SIGILL})
        (void)sigaction(signal_number, &action, nullptr);
}
#endif

struct ClientConnection {
    Side side = Side::Neutral;
    bool joined = false;
    std::string name, wanted_name; // GR-067.
    std::chrono::steady_clock::time_point last_named{}; // Everybody hears of a new name, so not too often.
    std::string endpoint;
    uint64_t last_side_event_sequence = 0;
    uint64_t last_effect = 0; // GR-073.
    uint64_t orders_sent = 0; // GR-066: order_log revision.
    uint64_t event_base = 0; // Numbers sent to a client go on counting when another scenario starts.
    bool local = false;      // Connected from this computer.
    bool ready = false;      // GR-101: in the lobby.
    uint64_t arrived = 0;    // Who came first.
    uint64_t units_sent = 0; // UnitCommand revision.
    RateLimiter chat{1.0, 6.0};
    SnapshotDiagnosticSampler picture_diagnostics;
    bool debug_truth = false;
    bool debug_allowed = false;
    std::chrono::steady_clock::time_point connected_at = std::chrono::steady_clock::now();
    std::chrono::steady_clock::time_point last_limit_log{};
    RateLimiter messages{30.0, 60.0}; // Far above interactive use.
};

// Connections that never join must not hold the server's limited slots.
static constexpr auto JOIN_DEADLINE = std::chrono::seconds(20);
static constexpr size_t MAX_ROLLING_LOG_LINES = 20000;
static uint16_t listening_port = 0;

static bool peer_is_loopback(const ENetPeer* peer) {
    return (ntohl(peer->address.host) >> 24) == 127;
}

static std::string peer_endpoint(const ENetPeer* peer) {
    char ip[64] = "unknown";
    if (enet_address_get_host_ip(&peer->address, ip, sizeof(ip)) != 0)
        std::snprintf(ip, sizeof(ip), "unknown");

    // Numeric only: a reverse lookup would block the simulation loop on a DNS
    // server that the connecting party may control.
    return std::string(ip) + ":" + std::to_string(peer->address.port);
}

static void send_text(ENetPeer* peer, PacketType type, const nlohmann::json& content) {
    const auto bytes = encode_text(type, scenario_files::dump(content));
    ENetPacket* packet = bytes.empty() ? nullptr : enet_packet_create(bytes.data(), bytes.size(), ENET_PACKET_FLAG_RELIABLE);
    if (packet && enet_peer_send(peer, 1, packet) != 0) enet_packet_destroy(packet);
}

// What a player is told about the game: never the other side's orders.
static void send_game_info(ENetPeer* peer, const ClientConnection& client, const Simulation& sim, bool host,
                           uint16_t game, const std::string& file, uint64_t read_up_to) {
    const auto briefing = sim.briefings.find(client.side);
    nlohmann::json objectives = nlohmann::json::array();
    for (const auto& o : sim.victory.objectives)
        if (o.side == client.side) objectives.push_back({{"text", game_victory::describe(o, sim.roster_names())}, {"points", o.points}, {"decides", o.decides}});
    send_text(peer, PacketType::GameInfo, {{"game", game}, {"file", file}, {"title", sim.scenario_title},
        {"description", sim.scenario_description}, {"briefing", briefing == sim.briefings.end() ? std::string{} : briefing->second},
        {"styles", {{"BLUE", sim.play_styles.count(Side::Blue) ? sim.play_styles.at(Side::Blue) : ""}, {"RED", sim.play_styles.count(Side::Red) ? sim.play_styles.at(Side::Red) : ""}}}, // GR-104: everybody may know.
        {"objectives", objectives}, {"limit_min", sim.victory.limit_sec / 60.0}, // GR-112: its own side's only.
        {"host", host}, {"read", client.event_base + read_up_to}}); // GR-065.
}

// GR-104: loads a scenario, with another way to play for BLUE or RED if somebody has chosen one.
static bool load_styled(Simulation& sim, const std::filesystem::path& path, const std::filesystem::path& root, const std::array<std::string, 2>& styles, double limit_min, nlohmann::json& content) {
    try {
        std::ifstream input(path);
        if (!input) throw std::runtime_error("cannot open scenario JSON: " + path.string());
        content = nlohmann::json::parse(input);
        const auto catalog = game_strategy::Catalog::load(root);
        catalog.choose_style(content, "BLUE", styles[0]);
        catalog.choose_style(content, "RED", styles[1]);
        if (limit_min > 0.0) content["time"]["duration_min"] = limit_min; // GR-112.
    } catch (const std::exception& error) { sim.load_error = error.what(); return false; }
    return sim.load_scenario_json(content, root);
}

static std::string client_label(const ClientConnection& client) {
    return std::string(client.joined ? player_side_name(client.side) : "UNASSIGNED") +
           (client.name.empty() ? "" : " " + client.name) + " " + client.endpoint;
}

static constexpr double LIVE_LOG_WINDOW_SEC = 600.0; // 10 minutes
static std::ofstream diagnostic_log;
static std::filesystem::path diagnostic_log_path;
static std::deque<std::pair<double, std::string>> rolling_log;
static server_config::Settings output_settings{};
static FILE* console_stream = stdout;
static server_config::ConsoleMode actual_console_mode = server_config::ConsoleMode::Status;
static void log_line(const std::string& line, double sim_time = 0.0);

enum class ColorMode { Auto, Always, Never };
static ColorMode color_mode = ColorMode::Auto;
static bool terminal_ansi_supported = true;

static bool console_is_terminal() {
#ifdef _WIN32
    return windows_support::is_terminal(console_stream);
#else
    return isatty(fileno(console_stream));
#endif
}

static bool terminal_color_enabled() {
    return color_mode == ColorMode::Always ||
           (color_mode == ColorMode::Auto && terminal_ansi_supported && console_is_terminal());
}

// Every style sets both text and background, so the console is readable on
// light and dark terminal themes alike. 256-colour codes only: some terminals,
// macOS Terminal among them, misread 24-bit colour codes.
#define CONSOLE_STYLE(text) "\033[0;48;5;234;38;5;" text "m"
static constexpr const char* STYLE_NORMAL = CONSOLE_STYLE("252");
static constexpr const char* STYLE_HEADING = "\033[0;1;48;5;24;38;5;231m";
static constexpr const char* STYLE_ALERT = CONSOLE_STYLE("210");
static constexpr const char* STYLE_WARNING = CONSOLE_STYLE("215");
static constexpr const char* STYLE_WEAPON = CONSOLE_STYLE("219");
static constexpr const char* STYLE_KNOWLEDGE = CONSOLE_STYLE("123");
static constexpr const char* STYLE_NETWORK = CONSOLE_STYLE("157");
static constexpr const char* STYLE_SENSOR = CONSOLE_STYLE("153");
#undef CONSOLE_STYLE

// The affiliation colours of the tactical plot, on the console background.
static const char* affiliation_style(ContactAffiliation affiliation) {
    switch (affiliation) {
        case ContactAffiliation::Friendly: return "\033[0;48;5;234;38;5;117m";
        case ContactAffiliation::Neutral: return "\033[0;48;5;234;38;5;120m";
        case ContactAffiliation::Hostile: return "\033[0;48;5;234;38;5;210m";
        case ContactAffiliation::Unknown: break;
    }
    return "\033[0;48;5;234;38;5;228m";
}

static const char* terminal_style_for(const std::string& line) {
    if (!terminal_color_enabled()) return "";
    const auto has = [&](std::initializer_list<const char*> words) {
        return std::any_of(words.begin(), words.end(), [&](const char* word) {
            return line.find(word) != std::string::npos;
        });
    };
    if (has({"[DAMAGE]", "IMPACT:", "SUNK", "DESTROYED", "[ERROR]", "ERROR:"})) return STYLE_ALERT;
    if (has({"[WARN]", "WARNING", "REJECTED"})) return STYLE_WARNING;
    if (has({"[WEAPON]", "LAUNCH", "GUNFIRE:", "MISSILE SPLASH"})) return STYLE_WEAPON;
    if (has({"CLASSIFIED", "IDENTIFIED", "AFFILIATION", "[PROGRESS"})) return STYLE_KNOWLEDGE;
    if (has({"[NET]", "CONNECTED", "JOINED", "DISCONNECTED"})) return STYLE_NETWORK;
    if (has({"EMCON:", "SENSOR", "ACQUIRED", "SIGHTED", "TRACK"})) return STYLE_SENSOR;
    return "";
}

static int terminal_rows() {
#ifdef _WIN32
    int rows = 0, columns = 0;
    if (windows_support::terminal_size(console_stream, rows, columns)) return rows;
#else
    struct winsize ws{};
    if (ioctl(fileno(console_stream), TIOCGWINSZ, &ws) == 0 && ws.ws_row > 0) return ws.ws_row;
#endif
    return 24;
}

static int terminal_columns() {
#ifdef _WIN32
    int rows = 0, columns = 0;
    if (windows_support::terminal_size(console_stream, rows, columns)) return columns;
#else
    struct winsize ws{};
    if (ioctl(fileno(console_stream), TIOCGWINSZ, &ws) == 0 && ws.ws_col > 0) return ws.ws_col;
#endif
    return 100;
}

static std::string fit_terminal_text(const std::string& value, size_t width) {
    if (value.size() <= width) return value;
    if (width < 4) return value.substr(0, width);
    return value.substr(0, width - 3) + "...";
}

static std::string dashboard_border(size_t width, size_t split) {
    std::string line(width, '-');
    if (width >= 3 && split > 1 && split < width - 1) {
        line.front() = '+';
        line[split] = '+';
        line.back() = '+';
    }
    return line;
}

static std::string dashboard_panel_row(size_t width, size_t split,
                                       const std::string& left, const std::string& right) {
    if (width < 5 || split < 3 || split >= width - 1) return fit_terminal_text(left + " | " + right, width);
    const size_t left_width = split - 1;
    const size_t right_width = width - split - 2;
    return "|" + fit_terminal_text(left, left_width) +
           std::string(left_width - std::min(left_width, left.size()), ' ') +
           "|" + fit_terminal_text(right, right_width) +
           std::string(right_width - std::min(right_width, right.size()), ' ') + "|";
}

static void setup_dashboard() {
    terminal_dashboard = actual_console_mode == server_config::ConsoleMode::Dashboard &&
        terminal_ansi_supported && console_is_terminal() && terminal_rows() >= 14 && terminal_columns() >= 80;
    if (actual_console_mode == server_config::ConsoleMode::Dashboard && !terminal_dashboard)
        actual_console_mode = server_config::ConsoleMode::Events;
    if (!terminal_dashboard) return;
    std::fprintf(console_stream, "\033[2J\033[H");
    std::fflush(console_stream);
}

static void update_status(const Simulation& sim, const std::unordered_map<ENetPeer*, ClientConnection>& peers,
                          const ComputerPlayers* computer = nullptr) {
    if (actual_console_mode == server_config::ConsoleMode::Events) return;

    static auto last_render = std::chrono::steady_clock::time_point{};
    const auto now = std::chrono::steady_clock::now();
    if (last_render.time_since_epoch().count() != 0 &&
        now - last_render < std::chrono::duration<double>(output_settings.status_interval_sec)) return;
    last_render = now;

    const size_t width = terminal_dashboard ? static_cast<size_t>(terminal_columns()) : 0;
    const int height = terminal_dashboard ? terminal_rows() : 0;
    if (terminal_dashboard && (width < 80 || height < 14)) {
        terminal_dashboard = false;
        actual_console_mode = server_config::ConsoleMode::Events;
        std::fprintf(console_stream, "\033[2J\033[H");
        log_line("[WARN] Terminal too small for dashboard; continuing with plain event output.", sim.sim_time);
        return;
    }

    size_t units[3] = {0, 0, 0};
    size_t missiles[3] = {0, 0, 0};
    size_t destroyed = 0;
    for (const auto& entity : sim.entities) {
        const size_t side = entity.side == Side::Blue ? 0 :
                            entity.side == Side::Red ? 1 : 2;
        if (!entity.alive) {
            if (!entity.is_missile) ++destroyed;
            continue;
        }
        if (entity.is_missile) ++missiles[side];
        else ++units[side];
    }

    int blue_clients = 0, red_clients = 0, neutral_clients = 0, unassigned = 0;
    for (const auto& [peer, client] : peers) {
        (void)peer;
        if (!client.joined) ++unassigned;
        else if (client.side == Side::Blue) ++blue_clients;
        else if (client.side == Side::Red) ++red_clients;
        else ++neutral_clients;
    }

    if (!terminal_dashboard) {
        std::ostringstream status;
        status << "STATUS UDP " << listening_port << " | T+" << std::fixed << std::setprecision(1) << sim.sim_time
               << "s | clients " << peers.size() << " (BLUE " << blue_clients << ", RED " << red_clients
               << ", NEUTRAL " << neutral_clients << ", pending " << unassigned << ") | units "
               << (units[0] + units[1] + units[2]) << " | missiles " << (missiles[0] + missiles[1] + missiles[2])
               << " | destroyed " << destroyed;
        log_line(status.str(), sim.sim_time);
        return;
    }
    const size_t split = width / 2;
    std::vector<std::string> screen(static_cast<size_t>(height), std::string(width, ' '));
    auto put = [&](size_t row, const std::string& value) {
        if (row < screen.size())
            screen[row].replace(0, std::min(width, value.size()), value.substr(0, width));
    };

    std::ostringstream title;
    title << " HARPOON MP " << HARPOON_MP_VERSION << " | " << HARPOON_GIT_COMMIT
          << " | SERVER: RUNNING | UDP " << listening_port << " | T+" << std::fixed << std::setprecision(1)
          << sim.sim_time << "s";
    put(0, fit_terminal_text(title.str(), width));
    std::ostringstream summary;
    summary << " UNITS " << (units[0] + units[1] + units[2])
            << "  MISSILES " << (missiles[0] + missiles[1] + missiles[2])
            << "  DESTROYED " << destroyed
            << "  CLIENTS " << peers.size()
            << "  [BLUE " << (computer && computer->commands(Side::Blue) ? "computer" : std::to_string(blue_clients))
            << " / RED " << (computer && computer->commands(Side::Red) ? "computer" : std::to_string(red_clients))
            << " / NEUTRAL " << neutral_clients << " / UNASSIGNED " << unassigned << "]";
    put(1, fit_terminal_text(summary.str(), width));

    put(2, dashboard_border(width, split));
    put(3, dashboard_panel_row(width, split, " FORCES", " CONNECTED CLIENTS"));
    std::ostringstream blue_force, red_force, neutral_force;
    blue_force << " BLUE     Units " << units[0] << " | Missiles " << missiles[0];
    red_force << " RED      Units " << units[1] << " | Missiles " << missiles[1];
    neutral_force << " NEUTRAL  Units " << units[2] << " | Missiles " << missiles[2];
    put(7, dashboard_border(width, split));

    // One line per contact: how far it has progressed. The full evidence
    // lineage goes to the log file. Keep at least two event rows visible.
    const auto contacts = sim.contact_progress();
    std::vector<std::string> contact_rows;
    size_t text_width = 0;
    for (const auto& contact : contacts) text_width = std::max(text_width, contact.text.size());
    for (const auto& contact : contacts) {
        std::string row = std::string("  ") + player_side_name(contact.side);
        row.resize(11, ' ');
        row += contact.text + std::string(text_width - contact.text.size(), ' ');
        if (!contact.evidence.empty()) row += "   [" + contact.evidence + "]";
        contact_rows.push_back(fit_terminal_text(row, width));
    }
    const size_t contact_capacity = std::min(
        static_cast<size_t>(height - 13),
        std::max<size_t>(1, static_cast<size_t>(height - 10) / 2));
    const size_t contact_count = std::min(contact_capacity,
        std::max<size_t>(1, contact_rows.size()));
    const bool contacts_cut = contact_rows.size() > contact_count;
    put(8, fit_terminal_text(" CONTACTS " + std::to_string(contacts.size()) +
        " | seen by, detected > classified > identified (affiliation) [evidence held]", width));
    for (size_t i = 0; i < contact_count; ++i) {
        if (contact_rows.empty())
            put(9 + i, "  No contacts");
        else if (i + 1 == contact_count && contacts_cut)
            put(9 + i, fit_terminal_text("  ... " + std::to_string(contact_rows.size() - i) +
                " more contacts; enlarge the terminal", width));
        else
            put(9 + i, contact_rows[i]);
    }

    const size_t event_top = 9 + contact_count;
    put(event_top, "+" + std::string(width - 2, '-') + "+");
    put(event_top + 1, "| RECENT EVENTS" + std::string(width > 16 ? width - 16 : 0, ' ') + "|");

    std::vector<std::string> client_lines;
    client_lines.reserve(peers.size());
    for (const auto& [peer, client] : peers) {
        (void)peer;
        client_lines.push_back(" " + client_label(client));
    }
    const size_t panel_content_rows = 3;
    for (size_t i = 0; i < panel_content_rows; ++i) {
        const std::string client = i < client_lines.size() ? client_lines[i] : "";
        put(4 + i, dashboard_panel_row(width, split,
            i == 0 ? blue_force.str() : i == 1 ? red_force.str() : neutral_force.str(), client));
    }

    const size_t event_rows = height > event_top + 3 ? static_cast<size_t>(height) - event_top - 3 : 0;
    const size_t available = std::min(event_rows, rolling_log.size());
    auto it = rolling_log.end();
    std::advance(it, -static_cast<std::ptrdiff_t>(available));
    size_t row = event_top + 2;
    for (; it != rolling_log.end() && row < static_cast<size_t>(height - 1); ++it, ++row) {
        std::ostringstream event_line;
        event_line << " T+" << std::fixed << std::setprecision(1) << it->first << "  " << it->second;
        put(row, fit_terminal_text(event_line.str(), width));
    }
    put(static_cast<size_t>(height - 1), "+" + std::string(width - 2, '-') + "+");

    for (size_t i = 0; i < screen.size(); ++i) {
        const std::string& line = screen[i];
        if (!terminal_color_enabled()) {
            std::fprintf(console_stream, "\033[%zu;1H%s\033[K", i + 1, line.c_str());
            continue;
        }
        const char* style = STYLE_NORMAL;
        if (i == 0 || i == 3 || i == 8 || i == event_top + 1) style = STYLE_HEADING;
        else if (i >= event_top + 2 && i + 1 < static_cast<size_t>(height)) {
            const char* event_style = terminal_style_for(line);
            if (event_style[0] != '\0') style = event_style;
        } else if (i >= 9 && i - 9 < contacts.size() && i < event_top &&
                   !(contacts_cut && i + 1 == event_top))
            style = affiliation_style(contacts[i - 9].affiliation);
        // Clear with the style active, so the background fills the row.
        std::fprintf(console_stream, "\033[%zu;1H%s%s\033[K\033[0m", i + 1, style, line.c_str());
    }
    std::fflush(console_stream);
}
static std::string time_stamp() {
    const auto now = std::chrono::system_clock::now();
    const std::time_t stamp = std::chrono::system_clock::to_time_t(now);
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &stamp);
#else
    localtime_r(&stamp, &tm);
#endif
    std::ostringstream text;
    text << std::put_time(&tm, "%Y%m%d-%H%M%S");
    return text.str();
}

static std::string utc_stamp() {
    const auto stamp = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
    std::tm tm{};
#ifdef _WIN32
    gmtime_s(&tm, &stamp);
#else
    gmtime_r(&stamp, &tm);
#endif
    std::ostringstream text;
    text << std::put_time(&tm, "%Y-%m-%dT%H:%M:%SZ");
    return text.str();
}
static void init_diagnostic_log(const std::filesystem::path& folder) {
    std::filesystem::create_directories(folder); // Crash reports remain available even if regular logging is disabled.
    if (!output_settings.logging_enabled) return;
    const auto extension = output_settings.log_format == server_config::LogFormat::JsonLines ? ".jsonl" : ".log";
    const auto name = "harpoon-server-" + time_stamp();
    diagnostic_log_path = folder / (name + extension);
    for (int copy = 2; std::filesystem::exists(diagnostic_log_path); ++copy)
        diagnostic_log_path = folder / (name + "-" + std::to_string(copy) + extension);
    diagnostic_log.open(diagnostic_log_path, std::ios::out | std::ios::app);
    if (!diagnostic_log) throw std::runtime_error("cannot open " + diagnostic_log_path.string());
}

static void log_to_file(const std::string& line, double sim_time = 0.0) {
    if (diagnostic_log.is_open() && server_console::file_visible(line, output_settings)) {
        diagnostic_log << server_console::record(server_console::one_line(line), sim_time,
            output_settings.log_format == server_config::LogFormat::JsonLines ? utc_stamp() : "",
            output_settings.log_format) << '\n';
        diagnostic_log.flush();
        if (!diagnostic_log) {
            diagnostic_log.close();
            server_console::write(console_stream, "[WARN] Diagnostic log can no longer be written; game journal is separate.");
        }
    }
}

static void log_line(const std::string& line, double sim_time) {
    log_to_file(line, sim_time);
    if (!server_console::console_visible(line, output_settings, actual_console_mode)) return;
    if (terminal_dashboard && !server_console::startup_message(line)) {
        rolling_log.emplace_back(sim_time, server_console::one_line(line));
        while (!rolling_log.empty() && (sim_time - rolling_log.front().first > LIVE_LOG_WINDOW_SEC ||
                                       rolling_log.size() > MAX_ROLLING_LOG_LINES)) rolling_log.pop_front();
    } else {
        server_console::write(console_stream, line, terminal_style_for(line), terminal_dashboard);
    }
}

// Resolve before taking parents: absolute("./sim_server") alone leaves a
// trailing "." in the executable directory when launched from build/.
namespace fs = std::filesystem;

static fs::path absolute_path(const fs::path& path) {
    std::error_code error;
    const auto absolute = fs::absolute(path);
    auto canonical = fs::weakly_canonical(absolute, error);
    return error ? absolute.lexically_normal() : canonical;
}

static fs::path executable_path(const char* own_path) {
    const fs::path name(own_path);
    // A bare argv[0] may have come from PATH rather than the working folder.
    if (!name.has_parent_path()) {
#ifdef _WIN32
        constexpr char separator = ';';
#else
        constexpr char separator = ':';
#endif
        if (const char* path = std::getenv("PATH")) {
            std::istringstream entries(path);
            for (std::string entry; std::getline(entries, entry, separator);) {
                auto candidate = fs::path(entry) / name;
#ifdef _WIN32
                if (!candidate.has_extension()) candidate += ".exe";
#endif
                std::error_code error;
                if (fs::is_regular_file(candidate, error)
#ifndef _WIN32
                    && ::access(candidate.c_str(), X_OK) == 0
#endif
                ) return absolute_path(candidate);
            }
        }
    }
    return absolute_path(name);
}

static bool is_data_root(const fs::path& folder) {
    std::error_code error;
    return fs::is_directory(folder / "database", error) &&
           fs::is_directory(folder / "config", error);
}

static fs::path data_root_above(fs::path folder) {
    while (!folder.empty()) {
        if (is_data_root(folder)) return folder;
        const auto parent = folder.parent_path();
        if (parent == folder) break;
        folder = parent;
    }
    return {};
}

static fs::path default_data_root(const fs::path& executable) {
    auto root = data_root_above(executable.parent_path());
#ifdef HARPOON_SOURCE_DIR
    // Out-of-tree builds can live anywhere. Installed builds use "." instead.
    const fs::path source(HARPOON_SOURCE_DIR);
    if (root.empty() && source.is_absolute() && is_data_root(source))
        root = absolute_path(source);
#endif
    return root;
}

// Existing command-line paths remain relative to the caller. If an explicitly
// relative path is not there, also look under the chosen game data directory.
static fs::path input_path(const fs::path& path, const fs::path& root) {
    const auto caller_path = absolute_path(path);
    std::error_code error;
    if (path.is_absolute() || fs::exists(caller_path, error)) return caller_path;
    return absolute_path(root / path);
}

static void relocated_file(fs::path& file, const fs::path& folder) {
    std::error_code error;
    if (!file.empty() && !fs::exists(file, error) &&
        fs::is_regular_file(folder / file.filename(), error))
        file = absolute_path(folder / file.filename());
}

// The start window belongs to the desktop client; the server itself needs no display.
static int open_start_window(const fs::path& executable) {
#ifdef _WIN32
    const auto client = executable.parent_path() / "sim_client.exe";
#else
    const auto client = executable.parent_path() / "sim_client";
#endif
    const std::string path = client.string();
    if (!fs::exists(client)) {
        std::fprintf(stderr, "The start window needs the desktop client, which is not here: %s\n", path.c_str());
        return 1;
    }
#ifdef _WIN32
    const int result = windows_support::run_and_wait(path.c_str(), "sim_client", "--start");
    if (result != -1) return result;
#else
    execl(path.c_str(), path.c_str(), "--start", static_cast<char*>(nullptr));
#endif
    std::fprintf(stderr, "The desktop client could not be started: %s\n", path.c_str());
    return 1;
}

int main(int argc, char** argv) {
    server_startup::Options options;
    try { options = server_startup::parse(std::vector<std::string>(argv + 1, argv + argc)); }
    catch (const std::exception& error) {
        std::fprintf(stderr, "%s.\n", error.what());
        std::fprintf(stderr, server_startup::USAGE, argv[0], argv[0], argv[0], argv[0]);
        return 2;
    }
    if (options.help) {
        std::printf(server_startup::USAGE, argv[0], argv[0], argv[0], argv[0]);
        return 0;
    }
    if (options.version) { std::printf("Harpoon MP %s (%s)\n", HARPOON_MP_VERSION, HARPOON_GIT_COMMIT); return 0; }
    if (options.start_window) return open_start_window(executable_path(argv[0]));
    server_lifecycle::install();
    server_lifecycle::Control control;
    try { if (!options.check) control.open(options.control_dir); }
    catch (const std::exception& e) { std::fprintf(stderr, "%s\n", e.what()); return 2; }
    server_config::Settings settings{};
    const auto& stop_with_input = settings.stop_with_input;
    auto& seed = settings.seed;
    auto& scenario_arg = settings.scenario;
    auto& resume_arg = settings.resume;
    auto& hunt = settings.hunt;
    auto& time_limit = settings.time_limit_min;
    auto& computer = settings.computer;
    auto& turns = settings.turns;
    auto& fixed_rate = settings.time_rate;
    std::array<std::string, 2> styles;
    bool allow_debug_view = false, allow_remote_debug_view = false;
    std::string bind_address = options.bind;
    const auto port_arg = options.port;
    const auto lobby_arg = options.lobby;
    NetworkSettings network;
    std::string network_problem;
    std::vector<std::string> saved_overrides;
    fs::path config_file;

    // One root for every startup mode. An explicit root wins; otherwise an
    // explicitly named scenario may belong to a different complete data tree.
    // Default, hunt and resume all use the program's own data tree.
    fs::path project_root;
    fs::path scenario_json_path;
    int moved = 0;
    try {
        if (!options.data_root.empty()) project_root = absolute_path(options.data_root);
        else {
            if (!options.scenario.empty())
                project_root = data_root_above(absolute_path(options.scenario).parent_path());
            if (project_root.empty()) project_root = default_data_root(executable_path(argv[0]));
        }
        if (project_root.empty() || !is_data_root(project_root)) {
            std::fprintf(stderr, "Cannot locate game data (database/ and config/). Use --data-root=PATH.\n");
            return 2;
        }

        // Capture caller-relative paths before anchoring the process. In
        // particular an external player folder must keep its original meaning.
        if (!player_folder::elsewhere().empty())
            player_folder::elsewhere() = absolute_path(player_folder::elsewhere());
        const auto loaded = server_config::load(project_root, options.config);
        config_file = loaded.file;
        settings = server_startup::apply(project_root, loaded.effective, options);
        network = NetworkSettings::load(project_root, network_problem);
        styles = {settings.style_blue, settings.style_red};
        allow_debug_view = settings.debug_view != server_config::DebugView::Off;
        allow_remote_debug_view = settings.debug_view == server_config::DebugView::Remote;
        switch (settings.color) {
            case server_config::Color::Auto: color_mode = ColorMode::Auto; break;
            case server_config::Color::Always: color_mode = ColorMode::Always; break;
            case server_config::Color::Never: color_mode = ColorMode::Never; break;
        }
        if (options.check) {
            if (!network_problem.empty()) throw std::runtime_error(network_problem);
            if (settings.resume.empty()) {
                const auto catalog = game_strategy::Catalog::load(project_root);
                for (const auto& style : styles)
                    if (!catalog.style(style)) throw std::runtime_error("unknown play style '" + style + "'");
            }
            const auto address_text = bind_address.empty() ? (network.open_to_others ? network.listen_on : "127.0.0.1") : bind_address;
            if (enet_initialize() != 0) throw std::runtime_error("ENet initialization failed");
            ENetAddress check_address{};
            const bool valid_address = enet_address_set_host_ip(&check_address, address_text.c_str()) == 0;
            enet_deinitialize();
            if (!valid_address) throw std::runtime_error("The address to listen on must be an IPv4 address: " + address_text);
            std::printf("Configuration valid: %s (data root %s)\n", config_file.string().c_str(), project_root.string().c_str());
            return 0;
        }
        if (stop_with_input)
            std::thread([] { while (std::fgetc(stdin) != EOF) {} input_closed = true; }).detach();
        if (!scenario_arg.empty()) scenario_json_path = input_path(scenario_arg, project_root);
        else scenario_json_path = project_root / "scenarios" / "default.json";
        if (!resume_arg.empty()) resume_arg = input_path(resume_arg, project_root);

        // Move older files first so a command to resume from their old path
        // still works, even if the file has just moved to player/games/.
        const bool legacy_resume = !resume_arg.empty() && resume_arg.parent_path() == project_root / "games";
        if (legacy_resume && fs::exists(resume_arg) &&
            fs::exists(player_folder::games(project_root) / resume_arg.filename())) {
            // gather() would rename one of the two; do not resume the other
            // game by mistake. Let the administrator choose the intended file.
            std::fprintf(stderr, "Cannot resume %s: both the old and player game folders have this file; choose or rename it first.\n",
                         resume_arg.string().c_str());
            return 2;
        }
        moved = player_folder::gather(project_root);
        if (!scenario_arg.empty()) relocated_file(scenario_json_path, player_folder::scenarios(project_root));
        if (legacy_resume) relocated_file(resume_arg, player_folder::games(project_root));

        if (hunt) {
            try { scenario_json_path = absolute_path(scenario_hunt::write(project_root, *hunt, seed)); }
            catch (const std::exception& error) {
                std::fprintf(stderr, "No scenario could be made: %s\n", error.what());
                return 2;
            }
        }
        // The legacy fatal-signal handlers on both platforms use logs/ with
        // no filesystem operations to find it while handling a crash.
        fs::current_path(project_root);
    } catch (const std::exception& error) {
        std::fprintf(stderr, "Cannot prepare server paths: %s\n", error.what());
        return 2;
    }

    GameJournal::Start start; // GR-063.
    if (!resume_arg.empty()) {
        std::string problem;
        if (GameJournal::read_start(resume_arg, start, problem)) {
            try {
                saved_overrides = server_startup::apply_saved(settings, start.scenario, start.seed, start.computer, start.turns, start.time_rate);
                styles = {settings.style_blue, settings.style_red};
            } catch (const std::exception& error) { problem = std::string("its first line is damaged: ") + error.what(); }
        }
        if (!problem.empty()) {
            std::fprintf(stderr, "Cannot resume %s: %s.\n", resume_arg.string().c_str(), problem.c_str());
            return 2;
        }
        scenario_json_path = project_root / "scenarios" / start.scenario_file; // For its name; the file has the scenario.
    }

    output_settings = settings;
    actual_console_mode = settings.console_mode;
    console_stream = settings.console_destination == server_config::Destination::Stderr ? stderr : stdout;
#ifdef _WIN32
    terminal_ansi_supported = windows_support::prepare_console(console_stream);
#endif
    try {
        init_diagnostic_log(settings.logs);
    }
    catch (const std::exception& error) {
        std::fprintf(stderr, "Cannot prepare server logs: %s\n", error.what());
        return 2;
    }
    install_crash_handlers(settings.logs / "harpoon-crash.log");
    set_crash_checkpoint(CrashCheckpoint::Startup);
    setup_dashboard();
    log_line(std::string("Harpoon MP Release ") + HARPOON_MP_VERSION +
                 " | Commit " + HARPOON_GIT_COMMIT);
#ifdef _WIN32
    const int process_id = _getpid();
#else
    const int process_id = static_cast<int>(getpid());
#endif
    log_line("Server process PID " + std::to_string(process_id) +
             " | normal simulation rate 1.0x real time");
    if (diagnostic_log.is_open()) log_line("Authoritative diagnostic log: " + diagnostic_log_path.string() +
             " | live window: " + std::to_string(static_cast<int>(LIVE_LOG_WINDOW_SEC / 60.0)) + " minutes");
    else log_line("Diagnostic logging disabled");
    log_line("Data root: " + project_root.string());
    log_line("Server settings: " + config_file.string());
    for (const auto& key : saved_overrides) log_line("[WARN] Saved game overrides setting " + key);
    if (!network_problem.empty()) log_line("[WARN] " + network_problem);
    if (moved) log_line("Moved " + std::to_string(moved) + " files to " + player_folder::of(project_root).string());

    if (enet_initialize() != 0) {
        std::fprintf(stderr, "ENet initialization failed.\n");
        return 1;
    }
    if (bind_address.empty()) bind_address = network.open_to_others ? network.listen_on : "127.0.0.1";
    listening_port = static_cast<uint16_t>(port_arg ? port_arg : network.port);
    ENetAddress address{ENET_HOST_ANY, listening_port};
    if (enet_address_set_host_ip(&address, bind_address.c_str()) != 0) {
        std::fprintf(stderr, "The address to listen on must be an IPv4 address: %s\n", bind_address.c_str());
        enet_deinitialize();
        return 2;
    }
    ENetHost* server = enet_host_create(&address, MAX_CONNECTIONS, 2, 0, 0);
    if (!server) {
        log_line("Failed to create ENet server on UDP port " + std::to_string(listening_port) + ". The port may already be in use or unavailable.");
        enet_deinitialize();
        return 1;
    }

    // ENet's 32 MiB defaults let each unauthenticated peer pin large buffers.
    // The packet limit also covers sending, so it must fit the largest snapshot.
    server->maximumPacketSize = sizeof(SnapshotWireHeader) + MAX_SNAPSHOT_TRACKS * sizeof(TrackState);
    server->maximumWaitingData = 64 * 1024;

    std::unordered_map<ENetPeer*, ClientConnection> clients;
    log_line("Harpoon server listening on UDP " + bind_address + ":" + std::to_string(listening_port) + "; loading scenario...");

    nlohmann::json played_scenario; // With the styles chosen. It goes into the saved game.
    Simulation sim;
    sim.trace_contact_pipeline = settings.logging_enabled && settings.trace_contacts && settings.log_severity == server_config::Severity::Debug;
    if (seed) sim.use_seed(*seed);
    if (!resume_arg.empty()) sim.use_seed(start.seed);
    if (!(resume_arg.empty() ? load_styled(sim, scenario_json_path, project_root, styles, time_limit, played_scenario) : sim.load_scenario_json(start.scenario, project_root))) {
        log_line("Failed to load scenario JSON: " + sim.load_error);
        enet_host_destroy(server);
        enet_deinitialize();
        return 1;
    }

    if (!resume_arg.empty()) played_scenario = start.scenario;

    for (const auto& line : sim.event_log) {
        log_line(line, sim.sim_time);
    }
    sim.event_log.clear();
    // Authoritative startup diagnostics only: report display-data coverage
    // without interpreting an absent field as proof of a platform defect.
    const auto report_styles = [&sim] { log_line("Play styles: BLUE " + sim.play_styles[Side::Blue] + ", RED " + sim.play_styles[Side::Red]); };
    report_styles();
    const auto report_missing_ranges = [&sim] {
        for (const auto side : {Side::Blue, Side::Red, Side::Neutral}) {
            const auto snapshot = sim.build_snapshot(side);
            for (size_t i = 0; i < snapshot.track_count; ++i) {
                const auto& t = snapshot.tracks[i];
                const auto missing = unavailable_range_categories(t);
                if (!missing.empty())
                    log_line(std::string("[WARN] Range overlay data unavailable for ") +
                        t.label + ": " + missing + " (missing or not modeled)");
            }
        }
    };
    report_missing_ranges();
    const auto report_ashore = [&sim] {
        for (const auto& entity : sim.entities)
            if (sim.ashore(entity)) log_line(std::string("[WARN] ") + entity.name + " starts on land");
    };
    {
        const auto& root = project_root;
        auto coastline = std::make_shared<Coastline>();
        std::string problem;
        if (coastline->load(root / "maps" / "regional" / "ne_10m_land.geojson", problem)) {
            log_line("Coastline ready: Natural Earth 1:10m, " + std::to_string(coastline->polygon_count()) + " land areas");
            sim.coastline = std::move(coastline);
        } else log_line("[WARN] Coastline unavailable: " + problem);
        auto depths = std::make_shared<SeaDepths>();
        if (depths->load(root / SeaDepths::MAP_FILE, problem)) {
            log_line("Sea depths ready: NOAA ETOPO 2022, " + std::to_string(depths->band_count()) + " depth bands");
            sim.use_sea_depths(std::move(depths));
        } else log_line("[WARN] Sea depths unavailable: " + problem);
        auto heights = std::make_shared<LandHeights>();
        if (heights->load(root / LandHeights::MAP_FILE, problem)) {
            log_line("Land heights ready: NOAA ETOPO 2022, " + std::to_string(heights->band_count()) + " height bands");
            sim.use_land_heights(std::move(heights));
        } else log_line("[WARN] Land heights unavailable: " + problem);
        auto routes = std::make_shared<AirUse>();
        if (routes->load(root / AirUse::MAP_FILE, problem)) {
            log_line("Air routes ready: " + std::to_string(routes->airports.size()) + " airports, " + std::to_string(routes->routes.size()) + " routes");
            sim.air_routes = std::move(routes);
        } else log_line("[WARN] Air routes unavailable: " + problem);
        auto use = std::make_shared<SeaUse>(); // GR-097.
        if (use->load(root / SeaUse::MAP_FILE, problem)) {
            log_line("Shipping lanes ready: " + std::to_string(use->lanes.size()) + " lanes, " + std::to_string(use->areas.size()) + " military areas");
            sim.sea_use = std::move(use);
        } else log_line("[WARN] Shipping lanes unavailable: " + problem);
        report_ashore();
    }
    const auto report_own_records = [&sim] {
        if (sim.own_records) log_line("Database: " + std::to_string(sim.own_records) + " records are this computer's own (player/database)");
    };
    report_own_records();
    log_line("Random seed: " + std::to_string(sim.seed()));
    if (allow_debug_view) log_line("[DEBUG] Server-truth view enabled for joined clients" +
        std::string(allow_remote_debug_view ? " on ANY address" : " on this computer only") + "; not for competitive play");
    update_status(sim, clients);

    // Normal simulation speed is real time. Use the monotonic clock rather
    // than assuming a fixed loop duration; cap a single step so a debugger,
    // sleep/wake, or temporary stall cannot fast-forward the scenario.
    auto last_tick_time = std::chrono::steady_clock::now();
    double next_contact_lineage_report_sec = 15.0;
    ComputerPlayers computer_players(computer);
    // Turns run at full speed unless somebody present wants to look more closely.
    const auto new_clock = [&] {
        return fixed_rate ? GameClock(GameClock::Kind::Fixed, fixed_rate)
            : turns.on() ? GameClock(GameClock::Kind::Turns, GameClock::RATES.back()) : GameClock();
    };
    const auto new_windows = [&] {
        DecisionWindows::Sides needed{};
        if (!computer) for (const auto& e : sim.entities) if (e.alive && !e.is_missile) needed[static_cast<size_t>(e.side)] = true;
        return DecisionWindows(turns, needed);
    };
    GameClock game_clock = new_clock();
    DecisionWindows windows = new_windows();
    std::array<uint64_t, 3> read_up_to{}; // GR-065: per side, in the simulation's own numbers.
    std::array<int, 3> last_seats{};
    nlohmann::json saved_turn = windows.state();
    if (turns.on()) log_line("Turns of " + std::to_string(static_cast<int>(turns.game_min)) + " min; to plan: " +
        (turns.deadline_min > 0.0 ? std::to_string(static_cast<int>(std::ceil(turns.deadline_min))) + " min, then " + DecisionWindows::name(turns.missed) : std::string("no limit")));
    int shown_rate = 1;
    std::map<std::pair<Side, uint32_t>, std::string> reported_progress;

    // Scenarios can be changed while the server runs. The game in progress goes on
    // if the new one cannot be loaded.
    uint16_t game = 1;
    std::string scenario_file = scenario_files::utf8(scenario_json_path.filename());
    std::error_code no_folder;
    if (std::filesystem::equivalent(scenario_json_path.parent_path(), player_folder::scenarios(project_root), no_folder)) scenario_file = "user/" + scenario_file;
    if (!resume_arg.empty()) scenario_file = start.scenario_file;

    GameJournal journal;
    fs::path journal_path;
    TurnReports turn_reports; // GR-068. Beside the game file.
    const auto save_game = [&] {
        GameJournal::Start now{scenario_file, std::string(HARPOON_MP_VERSION) + " " + HARPOON_GIT_COMMIT, {}, sim.seed(), computer,
            turns.on() ? DecisionWindows::save(turns) : nlohmann::json(), fixed_rate};
        std::error_code failed;
        const auto& games = settings.games;
        std::filesystem::create_directories(games, failed);
        const std::string name = "harpoon-game-" + time_stamp();
        auto path = games / (name + ".hgame");
        for (int copy = 2; std::filesystem::exists(path, failed); ++copy) path = games / (name + "-" + std::to_string(copy) + ".hgame");
        journal_path = path;
        now.scenario = played_scenario;
        turn_reports = TurnReports{};
        if (turns.on()) turn_reports.open(TurnReports::beside(path));
        if (journal.create(path, now)) log_line("Game file: " + path.string());
        else log_line("[WARN] This game cannot be saved: cannot write " + path.string());
    };
    if (resume_arg.empty()) save_game();
    else {
        journal_path = resume_arg;
        if (start.program != std::string(HARPOON_MP_VERSION) + " " + HARPOON_GIT_COMMIT)
            log_line("[WARN] The game was saved by another build: " + start.program);
        log_line("Resuming " + resume_arg.string() + " ...");
        std::string problem;
        double told = 0.0;
        if (!journal.resume(resume_arg, sim, computer_players, problem, [&](const Simulation& at) {
                if (at.sim_time - told >= 1800.0) { told = at.sim_time; log_line("Resuming: game time " + std::to_string(static_cast<int>(told / 60.0)) + " min", told); }
            }, [&] { return server_lifecycle::requested || input_closed || control.stop(); })) {
            if (problem == "resume cancelled") {
                log_line("Server stopped: resume cancelled");
                enet_host_destroy(server);
                enet_deinitialize();
                control.finish(0, "resume cancelled");
                return 0;
            }
            log_line("[WARN] Cannot resume: " + problem);
            log_line("Cannot resume " + resume_arg.string() + ": " + problem + ".");
            enet_host_destroy(server);
            enet_deinitialize();
            return 1;
        }
        try { windows.restore(journal.last_turn); }
        catch (const std::exception& error) { log_line(std::string("[WARN] The turn could not be restored: ") + error.what()); }
        saved_turn = windows.state();
        read_up_to = journal.last_read;
        if (turns.on()) turn_reports.open(TurnReports::beside(resume_arg));
        next_contact_lineage_report_sec = sim.sim_time + 15.0;
        last_tick_time = std::chrono::steady_clock::now();
        log_line("Game resumed at T+" + std::to_string(static_cast<int>(sim.sim_time)) + " s", sim.sim_time);
    }
    if (resume_arg.empty()) log_line(std::string("Scenario ready: ") + scenario_json_path.string());
    bool journal_lost = !journal.good();
    // GR-101. Before the start and in a pause nobody's time runs.
    bool waiting = lobby_arg.value_or(network.wait_in_lobby) && resume_arg.empty();
    std::string paused_by;
    bool end_told = sim.outcome && sim.outcome->at_sec < sim.sim_time - 1.0; // GR-112: resumed after they had gone on.
    uint64_t arrivals = 0;
    UnitCommand unit_command(network.takeover_seconds);
    try { if (!resume_arg.empty()) unit_command.restore(journal.last_units); }
    catch (const std::exception& error) { log_line(std::string("[WARN] Who commanded which unit could not be restored: ") + error.what()); }
    uint64_t units_saved = unit_command.revision();
    nlohmann::json units_written = unit_command.save();
    const auto here = [&](Side side, const std::string& name) {
        return std::any_of(clients.begin(), clients.end(), [&](const auto& c) { return c.second.joined && c.second.side == side && c.second.name == name; });
    };
    // Who may start, choose the scenario and remove players: named in the settings, on this computer, or here longest.
    const auto host_peer = [&]() -> const ENetPeer* {
        const ENetPeer* best = nullptr;
        std::pair<int, uint64_t> rank{};
        for (const auto& [peer, client] : clients) {
            if (!client.joined) continue;
            const bool named = !network.host.empty() && player_name::lower(player_name::tidy(network.host)) == player_name::lower(client.name);
            const std::pair<int, uint64_t> mine{named ? 0 : client.local ? 1 : 2, client.arrived};
            if (!best || mine < rank) { best = peer; rank = mine; }
        }
        return best;
    };
    if (waiting) log_line("LOBBY: time stands still until the host starts the game");
    const auto change_scenario = [&](const std::string& file, const std::array<std::string, 2>& wanted) -> std::string {
        const auto path = scenario_files::find(project_root, file);
        if (!path) return "There is no scenario '" + file + "' on the server.";
        auto next = std::make_unique<Simulation>();
        next->trace_contact_pipeline = settings.logging_enabled && settings.trace_contacts && settings.log_severity == server_config::Severity::Debug;
        if (seed) next->use_seed(*seed);
        nlohmann::json content;
        if (!load_styled(*next, *path, project_root, wanted, time_limit, content)) return next->load_error;
        played_scenario = std::move(content);
        next->coastline = sim.coastline; // The maps outlive the scenario.
        next->sea_use = sim.sea_use;
        next->use_sea_depths(sim.sea_depths);
        next->use_land_heights(sim.land_heights);
        next->air_routes = sim.air_routes;
        sim = std::move(*next);
        scenario_file = file;
        ++game;
        computer_players = ComputerPlayers(computer);
        game_clock = new_clock();
        windows = new_windows();
        for (const auto& [peer, client] : clients) if (client.joined) windows.join(client.side);
        saved_turn = nlohmann::json();
        read_up_to = {};
        last_seats = {};
        shown_rate = 1;
        reported_progress.clear();
        paused_by.clear();
        waiting = lobby_arg.value_or(network.wait_in_lobby);
        end_told = false;
        unit_command.clear();
        next_contact_lineage_report_sec = 15.0;
        last_tick_time = std::chrono::steady_clock::now();
        report_missing_ranges();
        report_ashore();
        log_line("Random seed: " + std::to_string(sim.seed()));
        report_styles();
        log_line("Scenario ready: " + path->string());
        save_game();
        journal_lost = !journal.good();
        for (auto& [peer, client] : clients) {
            client.event_base += client.last_side_event_sequence;
            client.last_side_event_sequence = client.orders_sent = client.last_effect = 0;
            client.ready = false;
            if (client.joined) send_game_info(peer, client, sim, peer == host_peer(), game, scenario_file, 0);
        }
        return {};
    };

    // GR-067. Everybody may know who plays, also those who read it later.
    const auto tell_all = [&](const std::string& text) {
        for (const Side side : {Side::Neutral, Side::Blue, Side::Red}) { journal.notice(side, text); sim.queue_side_event(side, text); }
    };
    public_address::Finder finder;
    nlohmann::json addresses = nlohmann::json::array(); // GR-101: where players can join, for the host.
    if (bind_address.rfind("127.", 0) != 0) finder.start(network.public_address, network.public_address_server);
    const auto show_addresses = [&] {
        const auto port = ":" + std::to_string(listening_port);
        const auto internet = finder.internet(), local = bind_address == "0.0.0.0" ? finder.local() : bind_address;
        if (!local.empty() && local != internet) {
            addresses.push_back({{"address", local + port}, {"from", "this network"}});
            log_line("PLAYERS JOIN AT " + local + port + " from this network");
        }
        if (!internet.empty()) {
            addresses.push_back({{"address", internet + port}, {"from", "the internet"}});
            log_line("PLAYERS JOIN AT " + internet + port + " from the internet. " + (local == internet ? "The firewall must let UDP port " : "The router must forward UDP port ") +
                std::to_string(listening_port) + (local == internet ? " through" : " to " + (local.empty() ? "this computer" : local)));
        } else if (network.public_address == public_address::AUTO)
            log_line("[WARN] The address on the internet was not found: no answer from " + network.public_address_server + ". It can be written into public_address in player/network.json. Players can join all the same.");
    };
    const auto send_players = [&] {
        const ENetPeer* host = host_peer();
        nlohmann::json list = nlohmann::json::array();
        for (const auto& [peer, client] : clients) if (client.joined) list.push_back({{"name", client.name}, {"side", player_side_name(client.side)}, {"ready", client.ready}, {"host", peer == host}});
        for (const auto& [peer, client] : clients) if (client.joined)
            send_text(peer, PacketType::PlayerList, {{"you", client.name}, {"players", list}, {"host", peer == host}, {"lobby", waiting}, {"paused", paused_by}, {"turns", windows.on()},
                // Only whoever invites the others needs them.
                {"addresses", peer == host || client.local ? addresses : nlohmann::json::array()}});
    };
    const auto name_player = [&](ENetPeer* peer) {
        auto& client = clients.at(peer);
        const auto address = [](const std::string& endpoint) { return endpoint.substr(0, endpoint.rfind(':')); };
        const std::string before = client.name;
        client.name = player_name::assign(client.wanted_name, [&](const std::string& name) {
            for (const auto& [other_peer, other] : clients) {
                if (other_peer == peer || !other.joined || player_name::lower(other.name) != player_name::lower(name)) continue;
                // Back after a lost connection that has not timed out yet.
                if (!client.wanted_name.empty() && other.side == client.side && address(other.endpoint) == address(client.endpoint) && other_peer->lastReceiveTime + 3000 < server->serviceTime) continue;
                return true;
            }
            return false;
        });
        if (before.empty()) tell_all("PLAYERS: " + client.name + " has joined " + player_side_name(client.side));
        else if (before != client.name) { unit_command.rename(client.side, before, client.name); tell_all("PLAYERS: " + before + " is now called " + client.name); }
        send_players();
    };

    const auto seconds_now = [] { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); };
    // GR-101. An order for a teammate's unit is not carried out: the teammate is asked first.
    const auto may_order = [&](const ClientConnection& client, uint32_t unit) {
        return !unit || !sim.own_unit(client.side, unit) || unit_command.order(client.side, client.name, unit, seconds_now(), here);
    };
    // Players of one side see the same picture, so it is made and packed once for all of them.
    struct Prepared { SnapshotPacket picture; std::vector<uint8_t> bytes; bool scoped = false; };
    picture_packing::Packer packer;
    double next_picture = 0.0;

    server_lifecycle::Policy lifecycle;
    const char* reason = nullptr;
    double next_status = 0;
    while (!reason) {
        if (server_lifecycle::requested) { reason = "stop signal"; break; }
        if (input_closed) { reason = "the program that started it has ended"; break; }
        if (control.stop()) { reason = "local manager requested stop"; break; }
        set_crash_checkpoint(CrashCheckpoint::NetworkEvents);
        if (finder.arrived()) { show_addresses(); send_players(); }
        ENetEvent event;
        for (size_t processed = 0; processed < MAX_NETWORK_EVENTS_PER_TICK &&
             enet_host_service(server, &event, processed == 0 ? 10 : 0) > 0; ++processed) {
            if (event.type == ENET_EVENT_TYPE_CONNECT) {
                auto& client = clients[event.peer] = ClientConnection{};
                client.endpoint = peer_endpoint(event.peer);
                client.debug_allowed = allow_debug_view &&
                    (allow_remote_debug_view || peer_is_loopback(event.peer));
                client.local = peer_is_loopback(event.peer);
                log_line("[NET] UNASSIGNED " + clients[event.peer].endpoint + " CONNECTED");
            } else if (event.type == ENET_EVENT_TYPE_RECEIVE) {
                const auto sender = clients.find(event.peer);
                const bool within_limit = sender != clients.end() && sender->second.messages.allow();
                if (sender != clients.end() && !within_limit) {
                    const auto limited_at = std::chrono::steady_clock::now();
                    if (limited_at - sender->second.last_limit_log > std::chrono::seconds(10)) {
                        sender->second.last_limit_log = limited_at;
                        log_line("[NET] Message rate limit reached; dropping input from " +
                                 client_label(sender->second), sim.sim_time);
                    }
                }
                if (within_limit && event.packet->dataLength >= 1) {
                    auto type = static_cast<PacketType>(event.packet->data[0]);
                    if (type == PacketType::PlayerName && event.packet->dataLength == sizeof(PlayerNamePacket)) {
                        PlayerNamePacket request{};
                        std::memcpy(&request, event.packet->data, sizeof(request));
                        request.name[sizeof(request.name) - 1] = '\0';
                        const auto it = clients.find(event.peer);
                        if (it != clients.end() && request.protocol_version == NETWORK_PROTOCOL_VERSION) {
                            it->second.wanted_name = request.name;
                            if (const auto at = std::chrono::steady_clock::now(); it->second.joined && at - it->second.last_named > std::chrono::seconds(5)) {
                                it->second.last_named = at;
                                name_player(event.peer);
                            }
                        }
                    } else if (type == PacketType::JoinSide && event.packet->dataLength == sizeof(JoinPacket)) {
                        JoinPacket request{};
                        std::memcpy(&request, event.packet->data, sizeof(request));
                        const auto it = clients.find(event.peer);
                        if (it != clients.end()) {
                            JoinResultPacket result{};
                            result.side = request.side;
                            result.result = evaluate_join(request, it->second.joined);
                            if (result.result == JoinResultCode::Accepted) {
                                const auto playing = static_cast<size_t>(std::count_if(clients.begin(), clients.end(), [](const auto& c) { return c.second.joined; }));
                                if (playing >= network.max_players) result.result = JoinResultCode::Full;
                                else if (network.observers_see_everything && request.side == Side::Neutral) it->second.debug_allowed = true;
                            }
                            result.debug_view_available = it->second.debug_allowed ? 1 : 0;
                            const auto version = make_version_packet({HARPOON_MP_VERSION, HARPOON_GIT_COMMIT});
                            ENetPacket* info = enet_packet_create(&version, sizeof(version), ENET_PACKET_FLAG_RELIABLE);
                            if (info && enet_peer_send(event.peer, 1, info) != 0) enet_packet_destroy(info);
                            ENetPacket* reply = enet_packet_create(&result, sizeof(result), ENET_PACKET_FLAG_RELIABLE);
                            if (reply) {
                                if (enet_peer_send(event.peer, 1, reply) != 0) enet_packet_destroy(reply);
                                else if (result.result == JoinResultCode::Accepted) {
                                    it->second.side = request.side;
                                    it->second.joined = true;
                                    lifecycle.had_players = true;
                                    it->second.arrived = ++arrivals;
                                    if (const auto seen = sim.map_effects.find(it->second.side); seen != sim.map_effects.end()) it->second.last_effect = seen->second.last(); // Not what happened before.
                                    name_player(event.peer);
                                    log_line("[NET] " + client_label(it->second) + " JOINED");
                                    windows.join(request.side);
                                    send_game_info(event.peer, it->second, sim, event.peer == host_peer(), game, scenario_file, read_up_to[static_cast<size_t>(request.side)]);
                                    if (sim.outcome && end_told) send_text(event.peer, PacketType::GameOver, game_victory::to_json(*sim.outcome, sim.roster_names()));
                                }
                            }
                        }
                    } else if (type == PacketType::DebugViewRequest &&
                               event.packet->dataLength == sizeof(DebugViewRequestPacket)) {
                        DebugViewRequestPacket request{};
                        std::memcpy(&request, event.packet->data, sizeof(request));
                        const auto it = clients.find(event.peer);
                        if (it != clients.end() &&
                            debug_view_request_allowed(request, it->second.debug_allowed, it->second.joined)) {
                            it->second.debug_truth = request.enabled != 0;
                            log_line("[DEBUG] " + client_label(it->second) +
                                     (it->second.debug_truth ? " TRUTH VIEW ON" : " TRUTH VIEW OFF"));
                        }
                    } else if (type == PacketType::TimeRate && event.packet->dataLength == sizeof(TimeRatePacket)) {
                        TimeRatePacket request{};
                        std::memcpy(&request, event.packet->data, sizeof(request));
                        const auto it = clients.find(event.peer);
                        if (it != clients.end() && it->second.joined && request.protocol_version == NETWORK_PROTOCOL_VERSION)
                            game_clock.request(it->second.side, request.rate);
                    } else if (type == PacketType::TurnReady && event.packet->dataLength == sizeof(TurnReadyPacket)) {
                        TurnReadyPacket request{};
                        std::memcpy(&request, event.packet->data, sizeof(request));
                        const auto it = clients.find(event.peer);
                        if (it != clients.end() && it->second.joined && !it->second.debug_truth && request.protocol_version == NETWORK_PROTOCOL_VERSION)
                            windows.ready(it->second.side, request.ready != 0);
                    } else if (type == PacketType::MessagesRead && event.packet->dataLength == sizeof(MessagesReadPacket)) {
                        MessagesReadPacket request{};
                        std::memcpy(&request, event.packet->data, sizeof(request));
                        const auto it = clients.find(event.peer);
                        if (it != clients.end() && it->second.joined && request.protocol_version == NETWORK_PROTOCOL_VERSION &&
                            request.sequence > it->second.event_base) {
                            const uint64_t number = std::min(request.sequence - it->second.event_base, it->second.last_side_event_sequence);
                            uint64_t& cursor = read_up_to[static_cast<size_t>(it->second.side)];
                            if (number > cursor) { cursor = number; journal.read(it->second.side, number); }
                        }
                    } else if (type == PacketType::Chat && event.packet->dataLength == sizeof(ChatPacket)) {
                        ChatPacket said{};
                        std::memcpy(&said, event.packet->data, sizeof(said));
                        said.text[sizeof(said.text) - 1] = '\0';
                        const auto text = chat::tidy(said.text);
                        const auto it = clients.find(event.peer);
                        if (it != clients.end() && it->second.joined && said.protocol_version == NETWORK_PROTOCOL_VERSION && !text.empty()) {
                            if (!it->second.chat.allow()) log_line("[NET] " + client_label(it->second) + " writes too fast; message dropped", sim.sim_time);
                            else {
                                const auto line = chat::message(it->second.name, it->second.side, said.to_all != 0, text);
                                if (said.to_all) tell_all(line);
                                else { journal.notice(it->second.side, line); sim.queue_side_event(it->second.side, line); }
                            }
                        }
                    } else if (type == PacketType::Lobby && event.packet->dataLength == sizeof(LobbyPacket)) {
                        LobbyPacket request{};
                        std::memcpy(&request, event.packet->data, sizeof(request));
                        request.name[sizeof(request.name) - 1] = '\0';
                        const auto it = clients.find(event.peer);
                        if (it != clients.end() && it->second.joined && request.protocol_version == NETWORK_PROTOCOL_VERSION) {
                            const bool host = event.peer == host_peer();
                            const std::string name = it->second.name;
                            if (request.action == LobbyAction::Ready || request.action == LobbyAction::NotReady) it->second.ready = request.action == LobbyAction::Ready;
                            else if (request.action == LobbyAction::Start && host && waiting) {
                                waiting = false;
                                for (auto& [peer, client] : clients) client.ready = false;
                                tell_all("GAME: " + name + " has started the game");
                            } else if (request.action == LobbyAction::Pause && !waiting && paused_by.empty() && !windows.on()) {
                                paused_by = name;
                                tell_all("GAME: " + name + " has paused the game");
                            } else if (request.action == LobbyAction::Resume && !paused_by.empty()) {
                                paused_by.clear();
                                tell_all("GAME: " + name + " has let the game go on");
                            } else if (request.action == LobbyAction::Remove && host) {
                                for (const auto& [peer, client] : clients)
                                    if (peer != event.peer && client.joined && client.name == request.name) {
                                        log_line("[NET] " + name + " removes " + client_label(client));
                                        enet_peer_disconnect_later(peer, REMOVED_BY_HOST);
                                    }
                            }
                            send_players();
                        }
                    } else if (type == PacketType::UnitRequest && event.packet->dataLength == sizeof(UnitRequestPacket)) {
                        UnitRequestPacket request{};
                        std::memcpy(&request, event.packet->data, sizeof(request));
                        request.to[sizeof(request.to) - 1] = '\0';
                        const auto it = clients.find(event.peer);
                        if (it != clients.end() && it->second.joined && !it->second.debug_truth && request.protocol_version == NETWORK_PROTOCOL_VERSION) {
                            const auto& [side, name] = std::tie(it->second.side, it->second.name);
                            if (request.action == UnitAction::Yes || request.action == UnitAction::No) unit_command.answer(side, name, request.id, request.action == UnitAction::Yes, seconds_now());
                            else if (!sim.own_unit(side, request.id)) {} // Not one of theirs, or sunk.
                            else if (request.action == UnitAction::Ask) unit_command.ask(side, name, request.id, seconds_now(), here);
                            else if (request.action == UnitAction::Release) unit_command.release(side, name, request.id);
                            else if (request.action == UnitAction::Give) unit_command.give(side, name, request.id, request.to, here);
                        }
                    } else if (type == PacketType::Route && event.packet->dataLength == sizeof(RoutePacket)) {
                        RoutePacket route{};
                        std::memcpy(&route, event.packet->data, sizeof(route));
                        const auto it = clients.find(event.peer);
                        if (it != clients.end() && it->second.joined && !it->second.debug_truth && may_order(it->second, UnitCommand::unit_of(route))) {
                            journal.order(it->second.side, route, it->second.name);
                            sim.player_orders.speaker = it->second.name;
                            sim.give_route(it->second.side, route);
                        }
                    } else if (type == PacketType::Strategy && event.packet->dataLength == sizeof(StrategyPacket)) {
                        StrategyPacket order{};
                        std::memcpy(&order, event.packet->data, sizeof(order));
                        const auto it = clients.find(event.peer);
                        if (it != clients.end() && it->second.joined && !it->second.debug_truth && may_order(it->second, UnitCommand::unit_of(order))) {
                            journal.order(it->second.side, order, it->second.name);
                            sim.player_orders.speaker = it->second.name;
                            sim.give_strategy(it->second.side, order);
                        }
                    } else if (type == PacketType::ScenarioRequest && event.packet->dataLength == sizeof(ScenarioRequestPacket)) {
                        ScenarioRequestPacket request{};
                        std::memcpy(&request, event.packet->data, sizeof(request));
                        request.file[sizeof(request.file) - 1] = '\0';
                        const auto it = clients.find(event.peer);
                        if (it != clients.end() && it->second.joined && request.protocol_version == NETWORK_PROTOCOL_VERSION) {
                            nlohmann::json answer{{"current", scenario_file}, {"scenarios", nlohmann::json::array()}};
                            std::string problem;
                            const bool may = it->second.local || event.peer == host_peer();
                            if (!may) problem = "Only the host can choose the scenario.";
                            else if (request.action == ScenarioAction::Load) {
                                log_line("[NET] " + client_label(it->second) + " starts scenario " + request.file);
                                for (auto& style : request.styles) style[sizeof(style) - 1] = '\0';
                                problem = change_scenario(request.file, {request.styles[0], request.styles[1]});
                                if (!problem.empty()) log_line("[WARN] Scenario not loaded: " + problem, sim.sim_time);
                            }
                            if (!problem.empty()) answer["error"] = problem;
                            answer["loaded"] = request.action == ScenarioAction::Load && problem.empty();
                            answer["host"] = may;
                            answer["current"] = scenario_file;
                            if (may) { answer["scenarios"] = scenario_files::list(project_root); answer["play_styles"] = sim.doctrines.style_list();
                                answer["playing_styles"] = {{"BLUE", game_strategy::Catalog::style_of(played_scenario, "BLUE")}, {"RED", game_strategy::Catalog::style_of(played_scenario, "RED")}}; }
                            send_text(event.peer, PacketType::ScenarioList, answer);
                        }
                    } else if (type == PacketType::CommandOrder && event.packet->dataLength == sizeof(CommandPacket)) {
                        CommandPacket command{};
                        std::memcpy(&command, event.packet->data, sizeof(command));
                        const auto it = clients.find(event.peer);
                        if (it != clients.end() && it->second.joined && !it->second.debug_truth && may_order(it->second, UnitCommand::unit_of(command))) {
                            if (sim.pending_order_count() >= Simulation::MAX_PENDING_ORDERS)
                                log_line("[NET] Command queue full; order rejected for " + client_label(it->second));
                            else {
                                journal.order(it->second.side, command, it->second.name);
                                sim.player_orders.speaker = it->second.name;
                            sim.give_order(it->second.side, command);
                            }
                        }
                    }
                }
                enet_packet_destroy(event.packet);
            } else if (event.type == ENET_EVENT_TYPE_DISCONNECT) {
                const auto it = clients.find(event.peer);
                if (it != clients.end()) log_line("[NET] " + client_label(it->second) + " DISCONNECTED");
                const std::string left = it != clients.end() && it->second.joined ? it->second.name + " has left " + player_side_name(it->second.side) : std::string{};
                clients.erase(event.peer);
                if (!left.empty()) { tell_all("PLAYERS: " + left); send_players(); }
            }
        }

        const auto now = std::chrono::steady_clock::now();
        for (auto& [peer, client] : clients)
            if (!client.joined && now - client.connected_at > JOIN_DEADLINE) {
                log_line("[NET] " + client_label(client) + " did not join in time; disconnecting", sim.sim_time);
                client.connected_at = now; // The disconnect event removes the entry.
                enet_peer_disconnect(peer, 0);
            }
        double dt_sec = std::chrono::duration<double>(now - last_tick_time).count();
        last_tick_time = now;
        dt_sec = std::clamp(dt_sec, 0.0, 0.25);
        set_crash_checkpoint(CrashCheckpoint::SimulationTick);
        std::array<int, 3> players{};
        for (const auto& [peer, client] : clients)
            if (client.joined) ++players[static_cast<size_t>(client.side)];
        const double real_sec = std::chrono::duration<double>(now.time_since_epoch()).count();
        const auto notify = [&](Side side, const std::string& text) {
            journal.notice(side, text);
            sim.queue_side_event(side, text);
        };
        const auto turn_messages = [&](const DecisionWindows::Messages& messages) {
            for (const auto& [side, text] : messages) notify(side, text);
            if (!messages.empty()) log_line(messages.back().text, sim.sim_time);
        };
        const bool was_planning = windows.planning();
        const bool stopped = waiting || !paused_by.empty(); // GR-101.
        if (!waiting) turn_messages(windows.update(real_sec, sim.sim_time)); // GR-065.
        unit_command.update(real_sec, here);
        for (const auto& news : unit_command.take_news()) {
            std::string names;
            for (const uint32_t id : news.units) if (const Entity* unit = sim.own_unit(news.side, id)) names += std::string(names.empty() ? "" : ", ") + unit->name;
            if (names.empty()) continue;
            if (names.size() > 200) names = std::to_string(news.units.size()) + " units";
            notify(news.side, "UNITS: " + (news.what == UnitCommand::What::Taken ? news.by + " now commands " + names + " (was " + news.from + ")"
                : news.what == UnitCommand::What::Given ? (news.from == news.by ? news.by + " now commands " + names : news.from + " has given " + names + " to " + news.by)
                : news.what == UnitCommand::What::Refused ? news.from + " keeps " + names + "; " + news.by + " had asked"
                : news.from + " has let go of " + names));
        }
        if (unit_command.revision() != units_saved) { // Questions change it too, and are not saved.
            units_saved = unit_command.revision();
            if (auto now = unit_command.save(); now != units_written) { journal.units(now); units_written = std::move(now); }
        }
        if (windows.planning() && !was_planning && !turn_reports.pause(sim, windows, players))
            log_line("[WARN] The summary of this turn could not be written", sim.sim_time);
        // GR-034: faster time means more steps of the usual size, not larger ones.
        const int time_rate = game_clock.rate(players);
        if (time_rate != shown_rate) {
            shown_rate = time_rate;
            log_line("TIME: now " + std::to_string(time_rate) + "x", sim.sim_time);
        }
        const double game_sec = stopped ? 0.0 : windows.allowed(dt_sec * time_rate, sim.sim_time);
        const auto seats = windows.seats(players);
        if (game_sec > 0.0) {
            const int steps = std::max(1, static_cast<int>(std::ceil(game_sec / GameClock::STEP_SEC - 1e-9)));
            for (int step = 0; step < steps; ++step) {
                computer_players.update(sim, seats);
                sim.tick(game_sec / steps);
                journal.step(sim, game_sec / steps, seats);
                if (sim.outcome && !end_told) break;
                // Too much for this computer: time runs slower, but players are still answered.
                if (std::chrono::duration<double>(std::chrono::steady_clock::now() - now).count() > GameClock::WORK_SEC) break;
            }
        } else if ((stopped || windows.planning()) && seats != last_seats) {
            // The computer hands a side over before its player gives any orders.
            computer_players.update(sim, seats);
            sim.take_orders();
            journal.step(sim, 0.0, seats);
        }
        last_seats = seats;
        if (sim.outcome && !end_told) { // The players may go on, with no more result.
            end_told = true;
            paused_by = "the end of the game";
            tell_all("GAME OVER: " + game_victory::headline(*sim.outcome) + ": " + sim.outcome->reason);
            const auto result = game_victory::to_json(*sim.outcome, sim.roster_names());
            for (const auto& [peer, client] : clients) if (client.joined) send_text(peer, PacketType::GameOver, result);
            send_players();
        }
        if (!journal_lost && !journal.good()) {
            journal_lost = true;
            log_line("[WARN] The game file can no longer be written; this game cannot be resumed", sim.sim_time);
        }
        for (const Side side : {Side::Neutral, Side::Blue, Side::Red}) {
            if (seats[static_cast<size_t>(side)] == 0 || windows.planning()) continue;
            if (const auto reason = game_clock.watch(side, sim.build_snapshot(side))) {
                if (windows.on()) turn_messages(windows.attention(side, *reason, sim.sim_time));
                else notify(side, "TIME: back to real time: " + *reason);
            }
        }
        if (windows.on())
            if (auto state = windows.state(); state != saved_turn) { journal.turn(state); saved_turn = std::move(state); }

        if (sim.trace_contact_pipeline && sim.sim_time + 1e-9 >= next_contact_lineage_report_sec) {
            for (const auto& lineage : sim.contact_lineage_diagnostics())
                log_to_file(lineage, sim.sim_time);
            next_contact_lineage_report_sec = sim.sim_time + 15.0;
        }

        set_crash_checkpoint(CrashCheckpoint::EventLog);
        for (const auto& line : sim.event_log) {
            log_line(line, sim.sim_time);
        }
        sim.event_log.clear();
        for (const auto& contact : sim.contact_progress()) {
            auto& last = reported_progress[{contact.side, contact.track_number}];
            if (last == contact.text) continue;
            last = contact.text;
            log_line(std::string("[PROGRESS ") + player_side_name(contact.side) + "] " + contact.text,
                sim.sim_time);
        }

        // The loop itself comes round about ten times a second.
        const bool picture_due = network.pictures_per_second > 9.0 || real_sec >= next_picture;
        if (picture_due) next_picture = std::max(next_picture + 1.0 / network.pictures_per_second, real_sec);
        std::array<std::optional<Prepared>, 3> prepared;
        for (auto& [peer, client] : clients) {
            if (!client.joined) continue;
            set_crash_checkpoint(CrashCheckpoint::SideEvents);

            // Events use ENet's reliable ordered channel 1. Snapshots on
            // channel 0 are intentionally lossy, so they cannot deliver an
            // event stream without skipping messages during busy combat.
            for (const auto& entry : sim.events_for_side(client.side)) {
                if (entry.sequence <= client.last_side_event_sequence) continue;
                if (entry.routine) { client.last_side_event_sequence = entry.sequence; continue; } // GR-070.
                SideEventPacket event_packet{};
                event_packet.sequence = client.event_base + entry.sequence;
                std::snprintf(event_packet.text, sizeof(event_packet.text), "%s", entry.text.c_str());
                ENetPacket* reliable = enet_packet_create(
                    &event_packet, sizeof(event_packet), ENET_PACKET_FLAG_RELIABLE);
                if (!reliable) break;
                if (enet_peer_send(peer, 1, reliable) != 0) {
                    enet_packet_destroy(reliable);
                    break;
                }
                client.last_side_event_sequence = entry.sequence;
            }

            if (const auto seen = sim.map_effects.find(client.side); seen != sim.map_effects.end()) { // GR-073.
                const auto fresh = seen->second.since(client.last_effect);
                for (size_t i = 0; i < fresh.size(); i += map_effect::PER_PACKET) {
                    const auto effects = encode_effects(fresh.data() + i, fresh.size() - i, game);
                    ENetPacket* packet = enet_packet_create(effects.data(), effects.size(), ENET_PACKET_FLAG_UNRELIABLE_FRAGMENT);
                    if (packet && enet_peer_send(peer, 0, packet) != 0) enet_packet_destroy(packet);
                }
                client.last_effect = seen->second.last();
            }

            if (const auto changed = sim.player_orders.since(client.side, client.orders_sent); !changed.empty()) {
                nlohmann::json list = nlohmann::json::array();
                for (const auto& o : changed)
                    list.push_back({{"id", o.id}, {"time", o.given_sec}, {"unit", o.unit}, {"order", o.order}, {"status", static_cast<int>(o.status)}, {"result", o.result}, {"by", o.by}});
                send_text(peer, PacketType::OrderList, {{"game", game}, {"orders", std::move(list)}});
                client.orders_sent = sim.player_orders.revision(client.side);
            }

            if (client.units_sent != unit_command.revision()) {
                client.units_sent = unit_command.revision();
                send_text(peer, PacketType::UnitCommand, unit_command.picture(client.side, real_sec));
            }

            if (!picture_due) continue;
            set_crash_checkpoint(CrashCheckpoint::SnapshotBuild);
            auto& ready = prepared[static_cast<size_t>(client.side)];
            if (!ready) {
                ready.emplace();
                SnapshotPacket& snap = ready->picture;
                snap = sim.build_snapshot(client.side);
                snap.game = game;
                snap.time_rate = static_cast<uint8_t>(shown_rate);
                snap.time_rate_wanted = static_cast<uint8_t>(game_clock.wanted(client.side));
                windows.show(snap, client.side, real_sec);
                ready->scoped = snapshot_matches_viewer(snap, client.side);
                set_crash_checkpoint(CrashCheckpoint::SnapshotEncode);
                if (ready->scoped) ready->bytes = encode_snapshot(snap);
                if (auto packed = packer.pack(ready->bytes); !packed.empty()) ready->bytes = std::move(packed);
            }
            if (!ready->scoped) {
                log_line("[NET] Suppressed wrongly scoped snapshot for " + client_label(client));
                continue;
            }
            const auto& bytes = ready->bytes;
            if (bytes.empty()) continue;
            set_crash_checkpoint(CrashCheckpoint::NetworkSend);
            ENetPacket* pkt = enet_packet_create(bytes.data(), bytes.size(), ENET_PACKET_FLAG_UNRELIABLE_FRAGMENT);
            if (pkt) {
                if (enet_peer_send(peer, 0, pkt) != 0) enet_packet_destroy(pkt);
                else if (settings.logging_enabled && settings.trace_network && settings.log_severity == server_config::Severity::Debug) {
                    if (const auto line = client.picture_diagnostics.sample(ready->picture); !line.empty())
                        log_line("[PICTURE TX " + client_label(client) + "] " + line, sim.sim_time);
                }
            }
            if (client.debug_allowed && client.debug_truth) {
                SnapshotPacket truth_picture = sim.build_debug_truth_snapshot();
                truth_picture.game = game;
                auto truth_bytes = encode_snapshot(truth_picture, PacketType::DebugTruthSnapshot);
                if (auto packed = packer.pack(truth_bytes); !packed.empty()) truth_bytes = std::move(packed);
                if (!truth_bytes.empty()) {
                    ENetPacket* truth = enet_packet_create(truth_bytes.data(), truth_bytes.size(),
                                                          ENET_PACKET_FLAG_UNRELIABLE_FRAGMENT);
                    if (truth && enet_peer_send(peer, 0, truth) != 0) enet_packet_destroy(truth);
                }
            }
        }
        set_crash_checkpoint(CrashCheckpoint::NetworkFlush);
        enet_host_flush(server);
        set_crash_checkpoint(CrashCheckpoint::Dashboard);
        update_status(sim, clients, &computer_players);
        const int joined = players[0] + players[1] + players[2];
        if (control.active() && real_sec >= next_status) {
            next_status = real_sec + 1;
            nlohmann::json names = nlohmann::json::array();
            for (const auto& [peer, client] : clients)
                if (client.joined) names.push_back({{"name",client.name},{"side",player_side_name(client.side)}});
            control.publish({{"state","running"},{"pid",process_id},{"port",listening_port},
                {"players",names},{"game_seconds",sim.sim_time},{"log",scenario_files::utf8(diagnostic_log_path)},
                {"journal",scenario_files::utf8(journal_path)}});
        }
        reason = lifecycle.update(settings, joined, sim.outcome.has_value(), real_sec);
        std::this_thread::sleep_for(std::chrono::milliseconds(90));
    }

    if (terminal_dashboard) {
        terminal_dashboard = false;
        std::fprintf(console_stream, "\033[%d;1H\n", terminal_rows());
    }
    const bool saved = !journal_lost && journal.finish();
    if (!saved) log_line("[WARN] Game journal could not be finished", sim.sim_time);
    log_line(std::string("Server stopped: ") + reason, sim.sim_time);
    // Allow reliable game-over and disconnect messages to be delivered.
    for (const auto& [peer, client] : clients) enet_peer_disconnect_later(peer, 0);
    enet_host_flush(server);
    const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(500);
    ENetEvent remaining;
    while (std::chrono::steady_clock::now() < until && server->connectedPeers > 0) {
        if (enet_host_service(server, &remaining, 10) > 0 && remaining.type == ENET_EVENT_TYPE_RECEIVE)
            enet_packet_destroy(remaining.packet);
    }
    enet_host_destroy(server);
    enet_deinitialize();
    control.finish(saved ? 0 : 1, reason);
    return saved ? 0 : 1;
}
