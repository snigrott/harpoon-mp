#pragma once
#include "game_comms.hpp"
#include "player_folder.hpp"
#include <nlohmann/json.hpp>
#include <cmath>
#include <fstream>

// Reads config/communications.json, with what player/communications.json changes in it (GR-082).
namespace game_comms {

inline Settings read_settings(const nlohmann::json& file) {
    const auto number = [](const nlohmann::json& from, const char* key) {
        if (!from.is_object() || !from.contains(key) || !from.at(key).is_number()) throw std::runtime_error(std::string("needs the number \"") + key + "\"");
        const double value = from.at(key).get<double>();
        if (!std::isfinite(value) || value < 0.0) throw std::runtime_error(std::string("\"") + key + "\" cannot be negative");
        return value;
    };
    const auto part = [](const nlohmann::json& from, const char* key) -> const nlohmann::json& {
        if (!from.is_object() || !from.contains(key)) throw std::runtime_error(std::string("needs \"") + key + "\"");
        return from.at(key);
    };
    Settings s;
    for (const Link link : {Link::Voice, Link::Slow, Link::NearRealTime, Link::RealTime}) {
        const auto& entry = part(part(file, "links"), name(link));
        s.links[static_cast<size_t>(link)] = {number(entry, "active_report_sec"), number(entry, "added_doubt_nm")};
    }
    s.report_covers_sec = number(file, "report_covers_sec");
    s.bearings_cross_sec = number(file, "bearings_cross_sec");
    s.link_cue_sec = number(file, "link_cue_sec");
    s.attack_reports_sec = number(file, "attack_reports_sec");
    s.wire_stream_sec = number(file, "wire_antenna_stream_sec");
    { // GR-124.
        const auto& heard = part(file, "heard_by_others");
        s.on_air_sec = number(heard, "on_air_sec");
        for (const Link link : {Link::Voice, Link::Slow, Link::NearRealTime, Link::RealTime}) {
            const auto& gives = part(heard, name(link));
            if (!gives.is_boolean()) throw std::runtime_error(std::string("heard_by_others: ") + name(link) + " must be true or false");
            s.gives_away[static_cast<size_t>(link)] = gives.get<bool>();
        }
    }
    for (auto [key, table] : {std::pair{"day", &s.lamp_day}, std::pair{"night", &s.lamp_night}}) {
        const auto& rows = part(part(file, "lamp_range_kyd"), key);
        if (!rows.is_array() || rows.empty()) throw std::runtime_error(std::string("needs a list of lamp ranges by ") + key);
        for (const auto& row : rows) {
            if (!row.is_array() || row.size() != 2 || !row[0].is_number() || !row[1].is_number() || row[1].get<double>() < 0.0)
                throw std::runtime_error("a lamp range is a pair: [visibility in per cent, thousands of yards]");
            if (!table->empty() && row[0].get<double>() >= table->back().first) throw std::runtime_error("lamp ranges start with the best visibility");
            table->emplace_back(row[0].get<double>(), row[1].get<double>());
        }
    }
    return s;
}

// A player's file that cannot be used is left out, and problem says why.
inline Settings load_settings(const std::filesystem::path& root, std::string& problem) {
    const auto read = [](const std::filesystem::path& file) {
        std::ifstream input(file);
        if (!input) throw std::runtime_error("cannot open " + file.string());
        return nlohmann::json::parse(input);
    };
    problem.clear();
    const auto supplied = read(root / "config" / "communications.json");
    const auto own = player_folder::of(root) / "communications.json";
    std::error_code error;
    if (std::filesystem::exists(own, error)) {
        try {
            auto both = supplied;
            both.merge_patch(read(own));
            return read_settings(both);
        } catch (const std::exception& e) { problem = e.what(); }
    }
    return read_settings(supplied);
}

} // namespace game_comms
