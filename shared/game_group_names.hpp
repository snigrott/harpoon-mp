#pragma once
// GR-098: suggests a name for a group of units, in the way of the side it belongs to. Words and patterns are in
// config/group_names.json. A suggestion only: the player may write anything else. Knows nothing of units or windows.
#include "player_folder.hpp"
#include "protocol.hpp"
#include <algorithm>
#include <array>
#include <cctype>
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

namespace game_group_names {

inline constexpr size_t MAX_BYTES = 23; // Fits char[24].

enum class Tradition : uint8_t { Nato = 0, Soviet = 1, Chinese = 2, Other = 3 };
enum class Kind : uint8_t { Surface = 0, Submarine = 1, Aircraft = 2, Mixed = 3 };
enum class Task : uint8_t { Any = 0, Strike = 1, AntiSubmarine = 2, Patrol = 3 };
inline constexpr std::array<const char*, 4> TRADITIONS{"nato", "soviet", "chinese", "other"};
inline constexpr std::array<const char*, 4> KINDS{"surface", "submarine", "aircraft", "mixed"};
inline constexpr std::array<const char*, 4> TASKS{"", "strike", "anti_submarine", "patrol"};

struct Style {
    std::vector<std::string> countries, words;
    std::map<std::string, std::vector<std::string>> patterns; // By "surface.strike", "surface" or "any".
};
struct Catalog {
    std::array<Style, 4> styles; // In the order of Tradition.
    std::vector<std::string> other_countries, nobody;
    int other_until = 0;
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
        if (style.words.empty() || !std::all_of(style.words.begin(), style.words.end(), plain)) throw std::runtime_error(std::string(TRADITIONS[i]) + ": words must be plain Latin letters");
        if (!style.patterns.contains("any") || style.patterns.at("any").empty()) throw std::runtime_error(std::string(TRADITIONS[i]) + ": patterns need one for \"any\"");
        for (const auto& [kind, list] : style.patterns)
            if (!std::all_of(list.begin(), list.end(), plain)) throw std::runtime_error(std::string(TRADITIONS[i]) + ": pattern of " + kind + " is not plain text");
    }
    all.other_until = j.at("other_until").at("year").get<int>();
    all.other_countries = j.at("other_until").at("countries").get<std::vector<std::string>>();
    all.nobody = j.at("nobody").get<std::vector<std::string>>();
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
    const auto supplied = parse(root / "config" / "group_names.json");
    const auto own = player_folder::of(root) / "group_names.json";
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

} // namespace game_group_names
