#pragma once
// GR-111: suggested names for units, groups (GR-098), missions and tactical callsigns, in the way of the
// side. Words are in config/names.json, who is called what in config/callsigns.json. Players may write anything else.
// Knows nothing of entities or windows, so that server, client and Scenario Editor can use it alike.
#include "player_folder.hpp"
#include "protocol.hpp"
#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <map>
#include <nlohmann/json.hpp>
#include <random>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace naming {

inline constexpr size_t MAX_BYTES = 23; // Fits char[24].

enum class Tradition : uint8_t { Nato = 0, Soviet = 1, Chinese = 2, Other = 3 };
enum class Kind : uint8_t { Surface = 0, Submarine = 1, Aircraft = 2, Mixed = 3 };
enum class Task : uint8_t { Any = 0, Strike = 1, AntiSubmarine = 2, Patrol = 3 };
inline constexpr std::array<const char*, 4> TRADITIONS{"nato", "soviet", "chinese", "other"};
inline constexpr std::array<const char*, 4> KINDS{"surface", "submarine", "aircraft", "mixed"};
inline constexpr std::array<const char*, 4> TASKS{"", "strike", "anti_submarine", "patrol"};

struct Style {
    std::vector<std::string> countries, words, callsigns, mission_first, mission_second;
    std::map<std::string, std::vector<std::string>> patterns; // By "surface.strike", "surface" or "any".
};
struct Catalog {
    std::array<Style, 4> styles; // In the order of Tradition.
    std::vector<std::string> other_countries, nobody;
    int other_until = 0;
    std::map<std::string, std::map<std::string, std::vector<std::string>>> unit_names; // Country, then unit type.
};
struct Request {
    Tradition tradition = Tradition::Other;
    Kind kind = Kind::Mixed;
    Task task = Task::Any;
    std::string lead;              // The leading ship's name, or empty.
    std::vector<std::string> used; // Names of the side's other groups.
    uint64_t seed = 0;             // The same seed and request give the same name.
};

// Numbers and patterns that a player wrote are checked here, so that suggest() cannot fail later.
inline Catalog read(const nlohmann::json& j) {
    const auto plain = [](const std::string& text) {
        return !text.empty() && std::all_of(text.begin(), text.end(), [](unsigned char c) { return c >= 32 && c < 127; });
    };
    Catalog all;
    for (size_t i = 0; i < TRADITIONS.size(); ++i) {
        const auto& from = j.at("traditions").at(TRADITIONS[i]);
        Style& style = all.styles[i];
        style.countries = from.at("countries").get<std::vector<std::string>>();
        style.words = from.at("words").get<std::vector<std::string>>();
        style.patterns = from.at("patterns").get<std::map<std::string, std::vector<std::string>>>();
        style.callsigns = from.at("callsigns").get<std::vector<std::string>>();
        style.mission_first = from.at("missions").at("first").get<std::vector<std::string>>();
        style.mission_second = from.at("missions").at("second").get<std::vector<std::string>>();
        for (const auto* list : {&style.callsigns, &style.mission_first, &style.mission_second})
            if ((list->empty() && list != &style.mission_second) || !std::all_of(list->begin(), list->end(), plain)) throw std::runtime_error(std::string(TRADITIONS[i]) + ": callsigns and missions must be plain Latin letters");
        if (style.words.empty() || !std::all_of(style.words.begin(), style.words.end(), plain)) throw std::runtime_error(std::string(TRADITIONS[i]) + ": words must be plain Latin letters");
        if (!style.patterns.contains("any") || style.patterns.at("any").empty()) throw std::runtime_error(std::string(TRADITIONS[i]) + ": patterns need one for \"any\"");
        for (const auto& [kind, list] : style.patterns)
            if (!std::all_of(list.begin(), list.end(), plain)) throw std::runtime_error(std::string(TRADITIONS[i]) + ": pattern of " + kind + " is not plain text");
    }
    all.other_until = j.at("other_until").at("year").get<int>();
    all.other_countries = j.at("other_until").at("countries").get<std::vector<std::string>>();
    all.nobody = j.at("nobody").get<std::vector<std::string>>();
    if (j.contains("unit_names")) {
        all.unit_names = j.at("unit_names").get<decltype(all.unit_names)>();
        for (const auto& [country, types] : all.unit_names) for (const auto& [type, list] : types)
            if (!std::all_of(list.begin(), list.end(), [&](const auto& name) { return plain(name) && name.size() <= 31; }))
                throw std::runtime_error(country + ": " + type + " unit names must be 1 to 31 plain letters");
    }
    return all;
}

// The player's own file counts first. One that cannot be used is left out, and problem says why.
inline Catalog load(const std::filesystem::path& root, std::string& problem) {
    problem.clear();
    const auto parse = [](const std::filesystem::path& file) {
        std::ifstream input(file);
        if (!input) throw std::runtime_error("cannot open " + file.string());
        return nlohmann::json::parse(input);
    };
    const auto supplied = parse(root / "config" / "names.json");
    const auto own = player_folder::of(root) / "names.json";
    std::error_code error;
    if (std::filesystem::exists(own, error)) {
        try { auto both = supplied; both.merge_patch(parse(own)); return read(both); }
        catch (const std::exception& e) { problem = e.what(); }
    }
    return read(supplied);
}

inline Tradition of_side(Side side) { return side == Side::Blue ? Tradition::Nato : side == Side::Red ? Tradition::Soviet : Tradition::Other; }

// How most of these units' countries name their groups: one entry for each unit, from its nationality or its record's
// operator_country. "Soviet Union / Russia" counts as the first country known. Nobody known: by the side.
inline Tradition tradition_of(const Catalog& all, const std::vector<std::string>& countries, Side side, int year = 9999) {
    std::array<int, 4> votes{};
    const auto in = [](const std::vector<std::string>& list, const std::string& name) { return std::find(list.begin(), list.end(), name) != list.end(); };
    for (const auto& entry : countries) {
        if (entry.empty() || in(all.nobody, entry)) continue;
        size_t style = static_cast<size_t>(Tradition::Other);
        for (size_t from = 0; from <= entry.size() && style == static_cast<size_t>(Tradition::Other);) {
            const size_t to = std::min(entry.find(" / ", from), entry.size());
            const std::string name = entry.substr(from, to - from);
            from = to == entry.size() ? entry.size() + 1 : to + 3;
            if (year < all.other_until && in(all.other_countries, name)) break;
            for (size_t i = 0; i < all.styles.size(); ++i) if (in(all.styles[i].countries, name)) { style = i; break; }
        }
        ++votes[style];
    }
    const auto most = std::max_element(votes.begin(), votes.end());
    const auto usual = static_cast<size_t>(of_side(side));
    return *most == 0 || votes[usual] == *most ? of_side(side) : static_cast<Tradition>(most - votes.begin());
}

inline std::string lower(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}

// Optional, country-specific scenario unit names. Do not offer a name already used by another unit of its side.
inline std::vector<std::string> available_unit_names(const Catalog& all, const std::string& country, const std::string& type, const std::vector<std::string>& used) {
    std::vector<std::string> names;
    for (const auto& [nation, types] : all.unit_names) if (lower(nation) == lower(country)) {
        const auto found = types.find(type);
        if (found == types.end()) continue;
        for (const auto& name : found->second) {
            const auto taken = [&](const auto& other) { return lower(other) == lower(name); };
            if (std::none_of(used.begin(), used.end(), taken) && std::none_of(names.begin(), names.end(), taken)) names.push_back(name);
        }
    }
    return names;
}

// A name that no other group of the side has. Two groups do not share a word either, while words are left.
inline std::string suggest(const Catalog& all, const Request& request) {
    const Style& style = all.styles[static_cast<size_t>(request.tradition)];
    const std::string kind = KINDS[static_cast<size_t>(request.kind)];
    const std::vector<std::string>* patterns = &style.patterns.at("any");
    for (const auto& key : {kind + "." + TASKS[static_cast<size_t>(request.task)], kind})
        if (const auto found = style.patterns.find(key); found != style.patterns.end() && !found->second.empty()) { patterns = &found->second; break; }
    std::vector<std::string> used;
    for (const auto& name : request.used) used.push_back(lower(name));
    const auto taken = [&](const std::string& name) { return std::find(used.begin(), used.end(), lower(name)) != used.end(); };
    const auto shared = [&](const std::string& word) { return !word.empty() && std::any_of(used.begin(), used.end(), [&](const auto& name) { return name.find(lower(word)) != std::string::npos; }); };
    std::mt19937_64 dice(request.seed ^ 0x9E3779B97F4A7C15ull);
    const auto pick = [&](uint64_t low, uint64_t high) { return low + dice() % (high - low + 1); }; // Not the standard distribution: it differs between compilers.
    std::string name, last;
    for (int tries = 0; tries < 160; ++tries) {
        name = (*patterns)[pick(0, patterns->size() - 1)];
        if (name.find("{lead}") != std::string::npos && (request.lead.empty() || tries >= 50)) continue;
        const std::string word = name.find("{word}") == std::string::npos ? std::string{} : style.words[pick(0, style.words.size() - 1)];
        const auto put = [&](std::string_view what, const auto& with) {
            for (size_t at = name.find(what); at != std::string::npos; at = name.find(what, at)) { const std::string text = with(); name.replace(at, what.size(), text); at += text.size(); }
        };
        put("{word}", [&] { return word; });
        put("{lead}", [&] { return request.lead; });
        put("{nnn}", [&] { return std::to_string(pick(100, 899)); });
        put("{nn}", [&] { return std::to_string(pick(10, 79)); });
        put("{n}", [&] { return std::to_string(pick(1, 9)); });
        if (name.size() > MAX_BYTES) continue;
        last = name;
        if (!taken(name) && (tries >= 80 || !shared(word))) return name;
    }
    if (last.empty()) last = "Group";
    for (int n = 2;; ++n) { // Everything is taken: "KUG Granit 2".
        const std::string end = " " + std::to_string(n);
        name = last.substr(0, MAX_BYTES - end.size()) + end;
        if (!taken(name)) return name;
    }
}

// GR-044: a name for a new mission that the side has not used yet.
inline std::string suggest_mission(const Catalog& all, Tradition tradition, const std::vector<std::string>& used, uint64_t seed) {
    const Style& style = all.styles[static_cast<size_t>(tradition)];
    std::vector<std::string> taken;
    for (const auto& name : used) taken.push_back(lower(name));
    std::mt19937_64 dice(seed ^ 0xD1B54A32D192ED03ull);
    std::string name;
    for (int tries = 0; tries < 100; ++tries) {
        name = style.mission_first[dice() % style.mission_first.size()];
        if (!style.mission_second.empty()) name += " " + style.mission_second[dice() % style.mission_second.size()];
        if (std::find(taken.begin(), taken.end(), lower(name)) == taken.end()) return name;
    }
    for (int n = 2;; ++n) if (const auto more = name + " " + std::to_string(n); std::find(taken.begin(), taken.end(), lower(more)) == taken.end()) return more;
}

// --- Tactical callsigns -------------------------------------------------------------------------------------------

enum class UnitType : uint8_t { Unknown, Fighter, Attack, Bomber, MaritimePatrol, Tanker, Transport, Helicopter, Drone,
    Carrier, Battleship, Cruiser, Destroyer, Frigate, Corvette, Submarine, Ship, Merchant, Base, Count };
inline constexpr std::array<const char*, static_cast<size_t>(UnitType::Count)> TYPES{"unknown", "fighter", "attack", "bomber", "maritime_patrol", "tanker", "transport", "helicopter", "drone",
    "carrier", "battleship", "cruiser", "destroyer", "frigate", "corvette", "submarine", "ship", "merchant", "base"};
inline bool flies(UnitType t) { return t >= UnitType::Fighter && t <= UnitType::Drone; }
inline bool warship(UnitType t) { return t >= UnitType::Carrier && t <= UnitType::Ship; }
inline const char* type_name(UnitType t) { return TYPES[t < UnitType::Count ? static_cast<size_t>(t) : 0]; }

// From a platform record: role and category of aircraft, ship_type in words of the others.
inline UnitType type_of(const std::string& domain, const std::string& ship_type, const std::string& role, const std::string& category, bool civilian) {
    if (domain == "air") {
        for (size_t i = 1; i <= static_cast<size_t>(UnitType::Drone); ++i) if (role == TYPES[i]) return static_cast<UnitType>(i);
        return category == "helicopter" ? UnitType::Helicopter : category == "uav" ? UnitType::Drone : civilian ? UnitType::Transport : UnitType::Unknown;
    }
    if (domain == "land") return UnitType::Base;
    if (civilian) return UnitType::Merchant;
    const std::string words = lower(ship_type);
    // "Aircraft Carrying Cruiser" is a cruiser, "Battlecruiser" a capital ship.
    for (const auto& [word, type] : {std::pair{"submarine", UnitType::Submarine}, std::pair{"battlecruiser", UnitType::Battleship}, std::pair{"unmanned", UnitType::Drone}, std::pair{"cruiser", UnitType::Cruiser}, std::pair{"carrier", UnitType::Carrier}, std::pair{"battleship", UnitType::Battleship},
                                     std::pair{"destroyer", UnitType::Destroyer}, std::pair{"frigate", UnitType::Frigate}, std::pair{"corvette", UnitType::Corvette}})
        if (words.find(word) != std::string::npos) return type;
    return UnitType::Ship;
}

struct CallsignRule { std::string side, country, tradition, type, class_name, callsign; };
struct CallsignRules {
    std::vector<CallsignRule> rules;
    std::array<std::string, 4> otherwise; // In the order of Tradition.
};
// A unit as far as its callsign goes. country may be "Soviet Union / Russia".
struct Named { Side side = Side::Neutral; std::string country; Tradition tradition = Tradition::Other; UnitType type = UnitType::Unknown; std::string class_name; };

inline void check_callsign(const std::string& text) {
    if (text.empty() || text.size() > MAX_BYTES || !std::all_of(text.begin(), text.end(), [](unsigned char c) { return c >= 32 && c < 127; }))
        throw std::runtime_error("callsign: 1 to 23 plain letters: " + text);
}
// The "rules" list of a file or a scenario. Throws with what is wrong.
inline std::vector<CallsignRule> read_rules(const nlohmann::json& list) {
    if (!list.is_array() || list.size() > 200) throw std::runtime_error("callsign rules must be a list of at most 200");
    std::vector<CallsignRule> rules;
    for (const auto& entry : list) {
        CallsignRule rule;
        for (const auto& [key, value] : entry.items()) {
            std::string* const into = key == "side" ? &rule.side : key == "country" ? &rule.country : key == "tradition" ? &rule.tradition : key == "type" ? &rule.type : key == "class" ? &rule.class_name : key == "callsign" ? &rule.callsign : nullptr;
            if (!into) throw std::runtime_error("callsign rule: unknown word \"" + key + "\"");
            *into = value.get<std::string>();
        }
        check_callsign(rule.callsign);
        if (!rule.side.empty() && rule.side != "BLUE" && rule.side != "RED") throw std::runtime_error("callsign rule: side must be BLUE or RED");
        if (!rule.tradition.empty() && std::find(TRADITIONS.begin(), TRADITIONS.end(), rule.tradition) == TRADITIONS.end()) throw std::runtime_error("callsign rule: unknown tradition " + rule.tradition);
        if (!rule.type.empty() && rule.type != "aircraft" && rule.type != "warship" && std::find(TYPES.begin() + 1, TYPES.end(), rule.type) == TYPES.end()) throw std::runtime_error("callsign rule: unknown type " + rule.type);
        rules.push_back(std::move(rule));
    }
    return rules;
}
inline std::vector<CallsignRule> read_rules(const std::filesystem::path& file) {
    std::ifstream input(file);
    if (!input) throw std::runtime_error("cannot open " + file.string());
    return read_rules(nlohmann::json::parse(input).at("rules"));
}
// own: the player's rules, which come before those of the scenario.
inline CallsignRules load_callsigns(const std::filesystem::path& root, std::vector<CallsignRule>& own, std::string& problem) {
    problem.clear(); own.clear();
    std::ifstream input(root / "config" / "callsigns.json");
    if (!input) throw std::runtime_error("cannot open config/callsigns.json");
    const auto supplied = nlohmann::json::parse(input);
    CallsignRules all;
    all.rules = read_rules(supplied.at("rules"));
    for (size_t i = 0; i < TRADITIONS.size(); ++i) check_callsign(all.otherwise[i] = supplied.at("otherwise").at(TRADITIONS[i]).get<std::string>());
    std::error_code error;
    if (const auto file = player_folder::of(root) / "callsigns.json"; std::filesystem::exists(file, error)) {
        try {
            std::ifstream mine(file);
            const auto j = nlohmann::json::parse(mine);
            auto rules = j.contains("rules") ? read_rules(j.at("rules")) : std::vector<CallsignRule>{};
            auto otherwise = all.otherwise;
            if (j.contains("otherwise")) for (size_t i = 0; i < TRADITIONS.size(); ++i) if (j.at("otherwise").contains(TRADITIONS[i])) check_callsign(otherwise[i] = j.at("otherwise").at(TRADITIONS[i]).get<std::string>());
            own = std::move(rules); all.otherwise = otherwise;
        } catch (const std::exception& e) { problem = e.what(); }
    }
    return all;
}

inline bool fits(const CallsignRule& rule, const Named& unit) {
    if (!rule.side.empty() && rule.side != player_side_name(unit.side)) return false;
    if (!rule.country.empty() && (" / " + lower(unit.country) + " / ").find(" / " + lower(rule.country) + " / ") == std::string::npos) return false;
    if (!rule.tradition.empty() && rule.tradition != TRADITIONS[static_cast<size_t>(unit.tradition)]) return false;
    if (!rule.type.empty() && !(rule.type == "aircraft" ? flies(unit.type) : rule.type == "warship" ? warship(unit.type) : rule.type == type_name(unit.type))) return false;
    return rule.class_name.empty() || lower(unit.class_name).starts_with(lower(rule.class_name));
}
inline const CallsignRule* rule_for(const std::vector<CallsignRule>& rules, const Named& unit) {
    const auto found = std::find_if(rules.begin(), rules.end(), [&](const auto& rule) { return fits(rule, unit); });
    return found == rules.end() ? nullptr : &*found;
}

// The first number that is free: "EAGLE-[num]" gives EAGLE-1, then EAGLE-2. Without a place for one it is added from the second on.
inline std::string numbered(std::string pattern, const std::vector<std::string>& used) {
    const auto taken = [&](const std::string& name) { return std::any_of(used.begin(), used.end(), [&](const auto& u) { return lower(u) == lower(name); }); };
    const bool counts = pattern.find("[num]") != std::string::npos || pattern.find("[nn]") != std::string::npos || pattern.find("[flight]") != std::string::npos;
    if (!counts && !taken(pattern)) return pattern;
    if (!counts) pattern += "-[num]";
    for (int n = 1;; ++n) {
        std::string name = pattern;
        char two[12];
        std::snprintf(two, sizeof(two), "%02d", n);
        for (const auto& [what, with] : {std::pair{std::string("[num]"), std::to_string(n)}, std::pair{std::string("[nn]"), std::string(two)}, std::pair{std::string("[flight]"), std::to_string((n - 1) / 4 + 1) + std::to_string((n - 1) % 4 + 1)}})
            for (size_t at = name.find(what); at != std::string::npos; at = name.find(what)) name.replace(at, what.size(), with);
        if (name.size() > MAX_BYTES) name = name.substr(name.size() - MAX_BYTES); // Keep the number.
        if (counts || n > 1) if (!taken(name)) return name;
    }
}
// Put in place of [word]: the same for units of one side, country and type. words_used: what others of the side are called by.
inline std::string callsign_word(const Catalog& all, const Named& unit, const std::vector<std::string>& used, uint64_t seed) {
    const auto& words = all.styles[static_cast<size_t>(unit.tradition)].callsigns;
    uint64_t hash = seed ^ 1469598103934665603ull;
    for (const unsigned char c : std::string(player_side_name(unit.side)) + "|" + unit.country + "|" + type_name(unit.type)) hash = (hash ^ c) * 1099511628211ull;
    hash ^= hash >> 32;
    for (size_t i = 0; i < words.size(); ++i) {
        const auto& word = words[(hash + i) % words.size()];
        if (std::none_of(used.begin(), used.end(), [&](const auto& u) { return lower(u) == lower(word); })) return word;
    }
    return words[hash % words.size()];
}

} // namespace naming
