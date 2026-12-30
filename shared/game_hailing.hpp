#pragma once
#include "player_folder.hpp"
#include <nlohmann/json.hpp>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

// GR-102: one unit calls another by voice and asks who it is. The words, and what is needed for them.
// For any kind of unit. Whether it answers is decided in doctrine/hailing.hpp, the call itself is in sim/hailing.cpp.
namespace game_hailing {

// In the order of the choices of "answer_calls".
enum class Answer : uint8_t { Truth = 0, Silence = 1, Lie = 2 };

struct Settings { // config/hailing.json
    double farthest_nm = 0.0;
    double answer_low_sec = 0.0, answer_high_sec = 0.0;
    double gives_up_sec = 0.0;       // Silence and nobody there take the same time.
    double answers_in_a_fight = 0.0; // Chance.
    double iff_nm = 0.0, ais_nm = 0.0; // GR-103.
    int iff_since = 0, ais_since = 0;
    std::vector<std::string> civil, military, ships;
};

inline Settings read(const nlohmann::json& file) {
    const auto number = [](const nlohmann::json& value, const char* what, double least, double most) {
        const double v = value.get<double>();
        if (!std::isfinite(v) || v < least || v > most) throw std::runtime_error(std::string(what) + " is out of range");
        return v;
    };
    const auto words = [](const nlohmann::json& list, const char* what) {
        const auto all = list.get<std::vector<std::string>>();
        if (all.empty()) throw std::runtime_error(std::string(what) + " needs at least one word");
        for (const auto& word : all) if (word.empty() || word.size() > 18) throw std::runtime_error(std::string(what) + ": a word has 1 to 18 letters");
        return all;
    };
    Settings s;
    s.farthest_nm = number(file.at("farthest_nm"), "farthest_nm", 0.0, 1000.0);
    const auto& after = file.at("answer_after_sec");
    if (!after.is_array() || after.size() != 2) throw std::runtime_error("answer_after_sec is a pair");
    s.answer_low_sec = number(after[0], "answer_after_sec", 0.0, 600.0);
    s.answer_high_sec = number(after[1], "answer_after_sec", s.answer_low_sec, 600.0);
    s.gives_up_sec = number(file.at("gives_up_after_sec"), "gives_up_after_sec", s.answer_high_sec, 600.0);
    s.answers_in_a_fight = number(file.at("answers_in_a_fight"), "answers_in_a_fight", 0.0, 1.0);
    const auto& sets = file.at("transponders");
    s.iff_nm = number(sets.at("iff_farthest_nm"), "iff_farthest_nm", 0.0, 1000.0);
    s.ais_nm = number(sets.at("ais_farthest_nm"), "ais_farthest_nm", 0.0, 1000.0);
    s.iff_since = static_cast<int>(number(sets.at("iff_since"), "iff_since", 1900.0, 9999.0));
    s.ais_since = static_cast<int>(number(sets.at("ais_since"), "ais_since", 1900.0, 9999.0));
    s.ships = words(file.at("callsigns").at("ships"), "ships");
    s.civil = words(file.at("callsigns").at("civil"), "civil");
    s.military = words(file.at("callsigns").at("military"), "military");
    return s;
}

// A player's file that cannot be used is left out, and problem says why.
inline Settings load(const std::filesystem::path& root, std::string& problem) {
    problem.clear();
    const auto parse = [](const std::filesystem::path& file) {
        std::ifstream input(file);
        if (!input) throw std::runtime_error("cannot open " + file.string());
        return nlohmann::json::parse(input);
    };
    const auto supplied = parse(root / "config" / "hailing.json");
    const auto own = player_folder::of(root) / "hailing.json";
    std::error_code error;
    if (std::filesystem::exists(own, error)) {
        try { auto both = supplied; both.merge_patch(parse(own)); return read(both); }
        catch (const std::exception& e) { problem = e.what(); }
    }
    return read(supplied);
}

// The same for the same text on every computer, unlike std::hash.
inline uint32_t mix(const std::string& text) {
    uint32_t h = 2166136261u;
    for (const unsigned char c : text) h = (h ^ c) * 16777619u;
    h ^= h >> 15; h *= 2246822519u; h ^= h >> 13;
    return h;
}

// "Flight 283" is called "Windrose 283".
inline std::string callsign(const std::vector<std::string>& words, const std::string& name) {
    if (words.empty()) return name;
    const uint32_t h = mix(name);
    std::string digits;
    for (const char c : name) if (c >= '0' && c <= '9' && digits.size() < 4) digits += c;
    if (digits.empty()) digits = std::to_string(11 + h / 97 % 88);
    return words[h % words.size()] + " " + digits;
}
// For a civil aircraft that is on no numbered flight.
inline std::string tail_number(const std::string& name) {
    const uint32_t h = mix(name);
    char text[8];
    std::snprintf(text, sizeof(text), "N%03u%c%c", 100 + h % 900, static_cast<char>('A' + h / 900 % 8), static_cast<char>('J' + h / 7200 % 5));
    return text;
}
inline std::string civil_name(const Settings& s, const std::string& name) {
    return name.find_first_of("0123456789") == std::string::npos ? tail_number(name) : callsign(s.civil, name);
}

inline std::string civil_words(const std::string& who, const std::string& from, const std::string& to) {
    if (!from.empty() && !to.empty()) return who + ", " + from + " to " + to;
    return to.empty() ? who : who + ", to " + to;
}
inline std::string military_words(const std::string& who, const std::string& country, bool ship = false) {
    return std::string(ship ? "Warship" : "Military aircraft") + (country.empty() ? std::string{} : " of " + country) + ", callsign " + who;
}

// What somebody says of himself, by voice or by transponder. Nobody has checked it.
struct Claim {
    std::string words; // Empty: nothing.
    double sec = -1.0;
    bool civil = false;
};

} // namespace game_hailing
