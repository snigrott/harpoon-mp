#include "sim_core.hpp"
#include "snapshot_diagnostics.hpp"
#include "database_maintenance.hpp"
#include "range_presentation.hpp"

#ifndef HARPOON_MP_VERSION
#define HARPOON_MP_VERSION "2.2"
#endif
#ifndef HARPOON_GIT_COMMIT
#define HARPOON_GIT_COMMIT "unknown"
#endif
#include <enet/enet.h>
#include <cstdio>
#include <cstring>
#include <chrono>
#include <thread>
#include <unordered_map>
#include <filesystem>
#include <string>
#include <algorithm>
#include <deque>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <ctime>
#include <unistd.h>
#include <sys/ioctl.h>
#include <netdb.h>
#include <arpa/inet.h>
#include <csignal>
#include <execinfo.h>
#include <fcntl.h>

static bool terminal_dashboard = false;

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

static void crash_signal_handler(int signal_number) {
    // open/write/close/_exit are async-signal-safe. backtrace() is best-effort
    // diagnostic support supplied by execinfo on macOS and Linux; it is not
    // used to resume execution.
    const int fd = ::open("logs/harpoon-crash.log", O_WRONLY | O_CREAT | O_APPEND, 0644);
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

static void install_crash_handlers() {
    struct sigaction action{};
    action.sa_handler = crash_signal_handler;
    sigemptyset(&action.sa_mask);
    action.sa_flags = SA_RESETHAND;
    for (const int signal_number : {SIGSEGV, SIGABRT, SIGBUS, SIGILL})
        (void)sigaction(signal_number, &action, nullptr);
}

static constexpr int DASHBOARD_ROWS = 5;
static constexpr double LIVE_LOG_WINDOW_SEC = 600.0; // 10 minutes
static std::ofstream diagnostic_log;
static std::filesystem::path diagnostic_log_path;
static std::deque<std::pair<double, std::string>> rolling_log;

enum class ColorMode { Auto, Always, Never };
static ColorMode color_mode = ColorMode::Auto;

static bool terminal_color_enabled() {
    return color_mode == ColorMode::Always ||
           (color_mode == ColorMode::Auto && isatty(STDOUT_FILENO));
}

static const char* terminal_style_for(const std::string& line) {
    if (!terminal_color_enabled()) return "";
    if (line.find("[DAMAGE]") != std::string::npos ||
        line.find("IMPACT:") != std::string::npos ||
        line.find("SUNK") != std::string::npos ||
        line.find("DESTROYED") != std::string::npos ||
        line.find("[ERROR]") != std::string::npos ||
        line.find("ERROR:") != std::string::npos)
        return "\033[1;31m"; // bold red
    if (line.find("[WARN]") != std::string::npos ||
        line.find("WARNING") != std::string::npos ||
        line.find("REJECTED") != std::string::npos)
        return "\033[1;33m"; // bold yellow
    if (line.find("[WEAPON]") != std::string::npos ||
        line.find("LAUNCH") != std::string::npos ||
        line.find("GUNFIRE:") != std::string::npos ||
        line.find("MISSILE SPLASH") != std::string::npos)
        return "\033[1;35m"; // bold magenta
    if (line.find("CLASSIFIED") != std::string::npos ||
        line.find("AFFILIATION") != std::string::npos)
        return "\033[1;36m"; // bold cyan
    if (line.find("[NET]") != std::string::npos ||
        line.find("CONNECTED") != std::string::npos ||
        line.find("JOINED") != std::string::npos ||
        line.find("DISCONNECTED") != std::string::npos)
        return "\033[1;32m"; // bold green
    if (line.find("EMCON:") != std::string::npos ||
        line.find("SENSOR") != std::string::npos ||
        line.find("ACQUIRED") != std::string::npos ||
        line.find("TRACK") != std::string::npos)
        return "\033[36m"; // cyan
    return "";
}

static int terminal_rows() {
    struct winsize ws{};
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == 0 && ws.ws_row >= 7) return ws.ws_row;
    return 24;
}

static const char* side_name(Side side) {
    if (side == Side::Blue) return "BLUE";
    if (side == Side::Red) return "RED";
    return "NEUTRAL";
}

struct ClientConnection {
    Side side = Side::Neutral;
    bool joined = false;
    std::string endpoint;
    uint64_t last_side_event_sequence = 0;
    SnapshotDiagnosticSampler picture_diagnostics;
    bool debug_truth = false;
};

static std::string peer_endpoint(const ENetPeer* peer) {
    char ip[64] = "unknown";
    if (enet_address_get_host_ip(&peer->address, ip, sizeof(ip)) != 0)
        std::snprintf(ip, sizeof(ip), "unknown");

    char host[NI_MAXHOST] = {};
    sockaddr_in sa{};
    sa.sin_family = AF_INET;
    sa.sin_port = htons(peer->address.port);
    sa.sin_addr.s_addr = peer->address.host;
    const int rc = getnameinfo(reinterpret_cast<const sockaddr*>(&sa), sizeof(sa),
                               host, sizeof(host), nullptr, 0, NI_NAMEREQD);
    std::ostringstream out;
    if (rc == 0 && host[0] != '\0' && std::string(host) != ip)
        out << host << " (" << ip << ")";
    else
        out << ip;
    out << ":" << peer->address.port;
    return out.str();
}

static std::string client_label(const ClientConnection& client) {
    return std::string(client.joined ? side_name(client.side) : "UNASSIGNED") +
           " " + client.endpoint;
}

static void setup_dashboard() {
    // Keep a fixed operator/status area at the top of an interactive terminal
    // and reserve the remainder for normal scrolling event output.
    terminal_dashboard = isatty(STDOUT_FILENO) && terminal_rows() > DASHBOARD_ROWS + 2;
    if (!terminal_dashboard) return;
    const int rows = terminal_rows();
    std::printf("\033[2J\033[H");
    std::printf("\033[1;1HHarpoon MP Release %s | Commit %s | SERVER: STARTING | UDP 7777\033[K",
                HARPOON_MP_VERSION, HARPOON_GIT_COMMIT);
    std::printf("\033[2;1HPlayers: 0\033[K");
    std::printf("\033[3;1HSimulation: initializing\033[K");
    std::printf("\033[4;1HEvents: scrolling below | Log: initializing\033[K");
    std::printf("\033[5;1H--------------------------------------------------------------------------------\033[K");
    std::printf("\033[6;%dr", rows);
    std::printf("\033[%d;1H", rows);
    std::fflush(stdout);
}

static void update_status(const Simulation& sim, const std::unordered_map<ENetPeer*, ClientConnection>& peers) {
    if (!terminal_dashboard) return;
    int blue = 0, red = 0, neutral = 0, unassigned = 0;
    std::string clients = "Players: " + std::to_string(peers.size());
    for (const auto& [peer, client] : peers) {
        (void)peer;
        if (!client.joined) ++unassigned;
        else if (client.side == Side::Blue) ++blue;
        else if (client.side == Side::Red) ++red;
        else ++neutral;
        clients += " | " + client_label(client);
    }

    size_t alive_units = 0, missiles = 0;
    for (const auto& entity : sim.entities) {
        if (!entity.alive) continue;
        if (entity.is_missile) ++missiles;
        else ++alive_units;
    }

    std::printf("\0337");
    std::printf("\033[1;1HHarpoon MP Release %s | Commit %s | SERVER: RUNNING | UDP 7777 | T+%06.1fs\033[K",
                HARPOON_MP_VERSION, HARPOON_GIT_COMMIT, sim.sim_time);
    std::printf("\033[2;1H%s\033[K", clients.c_str());
    std::printf("\033[3;1HSimulation: Units %zu | Missiles %zu | Players B:%d R:%d N:%d U:%d\033[K",
                alive_units, missiles, blue, red, neutral, unassigned);
    std::printf("\033[4;1HEvents: scrolling below | Log: %s\033[K",
                diagnostic_log_path.empty() ? "initializing" : diagnostic_log_path.string().c_str());
    std::printf("\0338");
    std::fflush(stdout);
}

static void init_diagnostic_log() {
    std::filesystem::create_directories("logs");
    const auto now = std::chrono::system_clock::now();
    const std::time_t stamp = std::chrono::system_clock::to_time_t(now);
    std::tm tm{};
    localtime_r(&stamp, &tm);
    std::ostringstream name;
    name << "harpoon-server-" << std::put_time(&tm, "%Y%m%d-%H%M%S") << ".log";
    diagnostic_log_path = std::filesystem::path("logs") / name.str();
    diagnostic_log.open(diagnostic_log_path, std::ios::out | std::ios::app);
}

static void log_line(const std::string& line, double sim_time = 0.0) {
    if (diagnostic_log.is_open()) {
        diagnostic_log << line << '\n';
        diagnostic_log.flush();
    }
    rolling_log.emplace_back(sim_time, line);
    while (!rolling_log.empty() && sim_time - rolling_log.front().first > LIVE_LOG_WINDOW_SEC)
        rolling_log.pop_front();

    const char* style = terminal_style_for(line);
    if (style[0] != '\0')
        std::printf("%s%s\033[0m\n", style, line.c_str());
    else
        std::printf("%s\n", line.c_str());
    std::fflush(stdout);
}

int main(int argc, char** argv) {
    std::filesystem::path scenario_arg, data_root_arg;
    bool allow_debug_view = false;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--color=auto") color_mode = ColorMode::Auto;
        else if (arg == "--color=always") color_mode = ColorMode::Always;
        else if (arg == "--color=never") color_mode = ColorMode::Never;
        else if (arg == "--debug-view") allow_debug_view = true;
        else if (arg.rfind("--data-root=", 0) == 0 && arg.size() > 12) data_root_arg = arg.substr(12);
        else if (!arg.empty() && arg[0] == '-') {
            std::fprintf(stderr, "Unknown option: %s\nUsage: %s [--color=auto|always|never] [--data-root=PATH] [--debug-view] [scenario.json]\n",
                         arg.c_str(), argv[0]);
            return 2;
        } else if (scenario_arg.empty()) scenario_arg = arg;
        else {
            std::fprintf(stderr, "Usage: %s [--color=auto|always|never] [--data-root=PATH] [--debug-view] [scenario.json]\n", argv[0]);
            return 2;
        }
    }

    init_diagnostic_log();
    install_crash_handlers();
    set_crash_checkpoint(CrashCheckpoint::Startup);
    setup_dashboard();
    if (!terminal_dashboard)
        log_line(std::string("Harpoon MP Release ") + HARPOON_MP_VERSION +
                 " | Commit " + HARPOON_GIT_COMMIT);
    log_line("Server process PID " + std::to_string(static_cast<int>(getpid())) +
             " | normal simulation rate 1.0x real time");
    log_line("Authoritative diagnostic log: " + diagnostic_log_path.string() +
             " | live window: " + std::to_string(static_cast<int>(LIVE_LOG_WINDOW_SEC / 60.0)) + " minutes");
    std::filesystem::path scenario_json_path;
    if (!scenario_arg.empty()) {
        scenario_json_path = scenario_arg;
    } else {
        const auto executable_dir = std::filesystem::absolute(argv[0]).parent_path();
        const auto beside_executable = executable_dir / "scenarios" / "default.json";
        const auto beside_build_dir = executable_dir.parent_path() / "scenarios" / "default.json";
        if (std::filesystem::exists(beside_executable)) {
            scenario_json_path = beside_executable;
        } else if (std::filesystem::exists(beside_build_dir)) {
            scenario_json_path = beside_build_dir;
        } else {
            std::fprintf(stderr,
                         "Cannot locate default scenario. Checked:\n  %s\n  %s\n",
                         beside_executable.string().c_str(),
                         beside_build_dir.string().c_str());
            return 2;
        }
    }

    if (enet_initialize() != 0) {
        std::fprintf(stderr, "ENet initialization failed.\n");
        return 1;
    }
    ENetAddress address{ENET_HOST_ANY, 7777};
    ENetHost* server = enet_host_create(&address, MAX_CONNECTIONS, 2, 0, 0);
    if (!server) {
        std::fprintf(stderr, "Failed to create ENet server on UDP port 7777. The port may already be in use or unavailable.\n");
        enet_deinitialize();
        return 1;
    }

    std::unordered_map<ENetPeer*, ClientConnection> clients;
    log_line("Harpoon Server listening on UDP 7777; loading scenario...");

    Simulation sim;
    sim.trace_contact_pipeline = true;
    if (!sim.load_scenario(scenario_json_path.string().c_str(), data_root_arg)) {
        std::fprintf(stderr, "Failed to load scenario JSON: %s\n", sim.load_error.c_str());
        enet_host_destroy(server);
        enet_deinitialize();
        return 1;
    }

    for (const auto& line : sim.event_log) {
        log_line(line, sim.sim_time);
    }
    sim.event_log.clear();
    // Authoritative startup diagnostics only: report display-data coverage
    // without interpreting an absent field as proof of a platform defect.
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
    log_line(std::string("Scenario ready: ") + scenario_json_path.string());
    if (allow_debug_view) log_line("[DEBUG] Server-truth view enabled for joined clients; not for competitive play");
    update_status(sim, clients);

    // Normal simulation speed is real time. Use the monotonic clock rather
    // than assuming a fixed loop duration; cap a single step so a debugger,
    // sleep/wake, or temporary stall cannot fast-forward the scenario.
    auto last_tick_time = std::chrono::steady_clock::now();

    while (true) {
        set_crash_checkpoint(CrashCheckpoint::NetworkEvents);
        ENetEvent event;
        for (size_t processed = 0; processed < MAX_NETWORK_EVENTS_PER_TICK &&
             enet_host_service(server, &event, processed == 0 ? 10 : 0) > 0; ++processed) {
            if (event.type == ENET_EVENT_TYPE_CONNECT) {
                clients[event.peer] = ClientConnection{Side::Neutral, false, peer_endpoint(event.peer)};
                log_line("[NET] UNASSIGNED " + clients[event.peer].endpoint + " CONNECTED");
            } else if (event.type == ENET_EVENT_TYPE_RECEIVE) {
                if (event.packet->dataLength >= 1) {
                    auto type = static_cast<PacketType>(event.packet->data[0]);
                    if (type == PacketType::JoinSide && event.packet->dataLength == sizeof(JoinPacket)) {
                        JoinPacket request{};
                        std::memcpy(&request, event.packet->data, sizeof(request));
                        const auto it = clients.find(event.peer);
                        if (it != clients.end()) {
                            JoinResultPacket result{};
                            result.side = request.side;
                            result.result = evaluate_join(request, it->second.joined);
                            result.debug_view_available = allow_debug_view ? 1 : 0;
                            ENetPacket* reply = enet_packet_create(&result, sizeof(result), ENET_PACKET_FLAG_RELIABLE);
                            if (reply) {
                                if (enet_peer_send(event.peer, 1, reply) != 0) enet_packet_destroy(reply);
                                else if (result.result == JoinResultCode::Accepted) {
                                    it->second.side = request.side;
                                    it->second.joined = true;
                                    log_line("[NET] " + client_label(it->second) + " JOINED");
                                }
                            }
                        }
                    } else if (type == PacketType::DebugViewRequest &&
                               event.packet->dataLength == sizeof(DebugViewRequestPacket)) {
                        DebugViewRequestPacket request{};
                        std::memcpy(&request, event.packet->data, sizeof(request));
                        const auto it = clients.find(event.peer);
                        if (it != clients.end() &&
                            debug_view_request_allowed(request, allow_debug_view, it->second.joined)) {
                            it->second.debug_truth = request.enabled != 0;
                            log_line("[DEBUG] " + client_label(it->second) +
                                     (it->second.debug_truth ? " TRUTH VIEW ON" : " TRUTH VIEW OFF"));
                        }
                    } else if (type == PacketType::CommandOrder && event.packet->dataLength == sizeof(CommandPacket)) {
                        CommandPacket command{};
                        std::memcpy(&command, event.packet->data, sizeof(command));
                        const auto it = clients.find(event.peer);
                        if (it != clients.end() && it->second.joined && !it->second.debug_truth &&
                            !sim.queue_command(it->second.side, command))
                            log_line("[NET] Command queue full; order rejected for " + client_label(it->second));
                    }
                }
                enet_packet_destroy(event.packet);
            } else if (event.type == ENET_EVENT_TYPE_DISCONNECT) {
                const auto it = clients.find(event.peer);
                if (it != clients.end()) log_line("[NET] " + client_label(it->second) + " DISCONNECTED");
                clients.erase(event.peer);
            }
        }

        const auto now = std::chrono::steady_clock::now();
        double dt_sec = std::chrono::duration<double>(now - last_tick_time).count();
        last_tick_time = now;
        dt_sec = std::clamp(dt_sec, 0.0, 0.25);
        set_crash_checkpoint(CrashCheckpoint::SimulationTick);
        sim.tick(dt_sec);

        set_crash_checkpoint(CrashCheckpoint::EventLog);
        for (const auto& line : sim.event_log) {
            log_line(line, sim.sim_time);
        }
        sim.event_log.clear();

        for (auto& [peer, client] : clients) {
            if (!client.joined) continue;
            set_crash_checkpoint(CrashCheckpoint::SideEvents);

            // Events use ENet's reliable ordered channel 1. Snapshots on
            // channel 0 are intentionally lossy, so they cannot deliver an
            // event stream without skipping messages during busy combat.
            for (const auto& entry : sim.events_for_side(client.side)) {
                if (entry.sequence <= client.last_side_event_sequence) continue;
                SideEventPacket event_packet{};
                event_packet.sequence = entry.sequence;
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

            set_crash_checkpoint(CrashCheckpoint::SnapshotBuild);
            SnapshotPacket snap = sim.build_snapshot(client.side);
            if (!snapshot_matches_viewer(snap, client.side)) {
                log_line("[NET] Suppressed wrongly scoped snapshot for " + client_label(client));
                continue;
            }
            if (const auto line = client.picture_diagnostics.sample(snap); !line.empty())
                log_line("[PICTURE TX " + client_label(client) + "] " + line, sim.sim_time);
            set_crash_checkpoint(CrashCheckpoint::SnapshotEncode);
            const auto bytes = encode_snapshot(snap);
            if (bytes.empty()) continue;
            set_crash_checkpoint(CrashCheckpoint::NetworkSend);
            ENetPacket* pkt = enet_packet_create(bytes.data(), bytes.size(), ENET_PACKET_FLAG_UNRELIABLE_FRAGMENT);
            if (pkt && enet_peer_send(peer, 0, pkt) != 0) enet_packet_destroy(pkt);
            if (allow_debug_view && client.debug_truth) {
                const auto truth_bytes = encode_snapshot(sim.build_debug_truth_snapshot(), PacketType::DebugTruthSnapshot);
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
        update_status(sim, clients);
        std::this_thread::sleep_for(std::chrono::milliseconds(90));
    }

    enet_host_destroy(server);
    enet_deinitialize();
    return 0;
}
