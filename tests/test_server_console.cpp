#include "../server/console.hpp"
#include <cstdlib>
#include <iostream>

using namespace server_console;
#define CHECK(x) do { if (!(x)) { std::cerr << "CHECK " << __LINE__ << ": " << #x << '\n'; std::abort(); } } while (false)

static std::string captured(FILE* stream) {
    std::rewind(stream);
    std::string output; char buffer[512];
    while (const size_t n = std::fread(buffer, 1, sizeof(buffer), stream)) output.append(buffer, n);
    return output;
}

int main() {
    auto s = server_config::read(HARPOON_SOURCE_DIR, server_config::parse(std::filesystem::path(HARPOON_SOURCE_DIR) / "config/server.json"));
    CHECK(s.console_mode == ConsoleMode::Status);
    CHECK(console_visible("STATUS UDP 28150 | T+1s", s, ConsoleMode::Status));
    CHECK(!console_visible("SENSOR: acquired contact", s, ConsoleMode::Status));
    CHECK(console_visible("SENSOR: acquired contact", s, ConsoleMode::Events));
    CHECK(console_visible("SENSOR: acquired contact", s, ConsoleMode::Dashboard));
    CHECK(console_visible("[WARN] no data", s, ConsoleMode::Status));
    CHECK(!console_visible("[DEBUG] diagnostic", s, ConsoleMode::Events));
    CHECK(file_visible("CONTACT TRACE [BLUE]", s));
    CHECK(!file_visible("[PICTURE TX BLUE] snapshot", s));
    s.trace_contacts = false;
    s.trace_network = true;
    CHECK(!file_visible("[LINEAGE BLUE] contact", s));
    CHECK(!file_visible("RADAR OBSERVATION — observer #1", s));
    CHECK(file_visible("[PICTURE TX BLUE] snapshot", s));
    CHECK(!console_visible("[PICTURE TX BLUE] snapshot", s, ConsoleMode::Events));
    s.log_severity = Severity::Error;
    CHECK(!file_visible("[WARN] no data", s));
    CHECK(file_visible("Failed to load scenario JSON: missing", s));
    s.logging_enabled = false;
    CHECK(!file_visible("Failed to load scenario JSON: missing", s));
    s.console_severity = Severity::Error;
    for (const auto mode : {ConsoleMode::Status, ConsoleMode::Dashboard, ConsoleMode::Events}) {
        CHECK(!console_visible("STATUS UDP 28150", s, mode));
        for (const auto* line : {"Scenario ready: default.json", "Game resumed at T+60 s", "Resuming: game time 30 min",
                                  "Cannot resume game.hgame: bad", "Failed to create ENet server on UDP port 28150",
                                  "Failed to load scenario JSON: missing"}) {
            CHECK(console_visible(line, s, mode));
            FILE* out = std::tmpfile(); CHECK(out);
            write(out, line, "\033[31m", mode == ConsoleMode::Dashboard);
            const auto result = captured(out); std::fclose(out);
            CHECK(result.find('\033') == std::string::npos);
            if (std::string_view(line).starts_with(start_game::READY)) CHECK(start_game::is_ready(result));
            else if (std::string_view(line).starts_with(start_game::RESUMED)) CHECK(start_game::is_ready(result, start_game::RESUMED));
            else if (std::string_view(line).starts_with(start_game::RESUMING)) CHECK(start_game::resumed_to(result) == "30 min");
            else CHECK(start_game::failure(result).find("The server stopped before") == std::string::npos);
        }
    }
    const auto json = nlohmann::json::parse(record("[WARN] a \"quoted\" message", 12.5, "2027-01-01T12:00:00Z", LogFormat::JsonLines));
    CHECK(json.at("severity") == "warning" && json.at("game_time_sec") == 12.5);
    CHECK(json.at("message") == "[WARN] a \"quoted\" message");
    CHECK(json.at("time_utc") == "2027-01-01T12:00:00Z");
    CHECK(record("plain", 5, "", LogFormat::Text) == "plain");
    CHECK(one_line("a\nb\033c") == "a b c");
    std::cout << "server console tests passed\n";
}
