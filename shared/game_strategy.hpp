#pragma once

#include "player_folder.hpp"
#include "game_doctrine.hpp"
#include "protocol.hpp"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

// GR-038: a side's doctrine is what it is trying to do and where. The rules of
// engagement (GR-029) say how it may fight while doing it. Doctrine never permits
// firing: it only decides where ships go and whom they go after.
//
// Doctrines are data: config/doctrines.json, and the player's own beside it. Nothing
// here or in the computer opponent may ask which doctrine it is, only what it says.
namespace game_strategy {

inline constexpr float MIN_RADIUS_NM = 2.0f, MAX_RADIUS_NM = 200.0f, MAX_PURSUIT_NM = 200.0f;
inline constexpr double MAX_COORDINATE_NM = 10000.0;

// The choices of each setting: scenario name, and what the player reads.
struct Choice { const char* key; const char* label; };
inline constexpr std::array<Choice, 4> SHAPES{{{"anywhere", "Anywhere: around the starting position"}, {"circle", "A circle"},
    {"route", "A route between two points"}, {"line", "A line across an approach"}}};
inline constexpr std::array<Choice, 4> LOOKS{{{"warships", "Likely warships first"}, {"merchants", "Merchant ships first"},
    {"nearest", "The nearest first"}, {"nobody", "At nobody"}}};
inline constexpr std::array<Choice, 3> ENEMIES{{{"attack", "Goes after them"}, {"shadow", "Follows them at a distance"}, {"ignore", "Leaves them alone"}}};
inline constexpr std::array<Choice, 4> TARGETS{{{"any", "Ships and submarines"}, {"ships", "Ships only"}, {"submarines", "Submarines only"},
    {"aircraft", "Aircraft only: wait for them"}}};

// What the points and the radius of a shape are; empty when it has none.
struct ShapeInfo { const char* point; const char* to; const char* radius; };
inline const ShapeInfo& shape_info(DoctrineShape shape) {
    static constexpr std::array<ShapeInfo, 4> table{{{"", "", ""}, {"Center", "", "Area radius"}, {"From", "To", "Width to each side"},
        {"Port or strait", "Middle of the line", ""}}};
    return table[std::min<size_t>(static_cast<size_t>(shape), table.size() - 1)];
}
inline bool bounded(const Strategy& s) { return s.style.shape != DoctrineShape::Anywhere; }

template<size_t N> void set_text(char (&field)[N], const std::string& text) {
    std::fill(std::begin(field), std::end(field), '\0'); // So that equal texts compare equal.
    size_t length = std::min(text.size(), N - 1);
    while (length > 0 && length < text.size() && (static_cast<unsigned char>(text[length]) & 0xC0) == 0x80) --length; // Whole letters only.
    std::copy_n(text.data(), length, field);
}

// A name of its own where `name` is taken: "Patrol 2".
inline void number_name(char (&field)[sizeof(Mission::name)], const std::string& name, int n) {
    char start[sizeof(Mission::name) - 4];
    set_text(start, name);
    set_text(field, std::string(start) + " " + std::to_string(n));
}

// Empty when the definition makes sense, otherwise what is wrong with it.
inline std::string problem(const DoctrineStyle& d) {
    const auto within = [](float value, float low, float high) { return std::isfinite(value) && value >= low && value <= high; };
    if (!d.key[0] || !std::all_of(d.key, d.key + std::char_traits<char>::length(d.key), [](char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_'; }))
        return "its key must be small letters, digits and _";
    if (!d.name[0]) return "it needs a name";
    if (d.shape >= DoctrineShape::Count || d.look_first >= LookFirst::Count || d.enemy >= EnemyAction::Count || d.targets >= TargetChoice::Count ||
        d.look_on_hold > 1 || d.travel_first > 1 || d.supply_ships > 1) return "a setting has an unknown value";
    if (!within(d.patrol_kts, 0, 60) || !within(d.submarine_kts, 0, 60)) return "speeds must be 0 to 60 kt";
    if (!within(d.inspect_nm, 1, 50)) return "inspect_nm must be 1 to 50";
    if (!within(d.keep_nm, 0, 200)) return "keep_nm must be 0 to 200";
    if (!within(d.arc_deg, 5, 180)) return "arc_deg must be 5 to 180";
    if (d.travel_first && d.shape == DoctrineShape::Anywhere) return "travel_first needs somewhere to go";
    return {};
}

inline double line_radius_nm(const Strategy& s) { return std::hypot(s.to_x_nm - s.x_nm, s.to_y_nm - s.y_nm); }

// Empty when the orders make sense, otherwise what is wrong with them.
inline std::string problem(const Strategy& s) {
    if (std::memchr(s.style.key, '\0', sizeof(s.style.key)) == nullptr || std::memchr(s.style.name, '\0', sizeof(s.style.name)) == nullptr) return "a name is too long";
    if (const std::string wrong = problem(s.style); !wrong.empty()) return wrong;
    if (!game_doctrine::valid_rules(s)) return "a rule of engagement has an unknown value";
    for (const float value : {s.x_nm, s.y_nm, s.to_x_nm, s.to_y_nm})
        if (!std::isfinite(value) || std::abs(value) > MAX_COORDINATE_NM) return "a position is out of range";
    if (!std::isfinite(s.radius_nm) || s.radius_nm < MIN_RADIUS_NM || s.radius_nm > MAX_RADIUS_NM) return "the radius must be 2 to 200 nm";
    if (!std::isfinite(s.pursuit_nm) || s.pursuit_nm < 0.0f || s.pursuit_nm > MAX_PURSUIT_NM) return "the pursuit distance must be 0 to 200 nm";
    if (shape_info(s.style.shape).to[0] && line_radius_nm(s) < MIN_RADIUS_NM) return "the two points are too close together";
    return {};
}

// How far a position is outside the area. Zero inside it, and without an area.
inline double outside_nm(const Strategy& s, double x, double y) {
    if (!bounded(s)) return 0.0;
    double from_center = std::hypot(x - s.x_nm, y - s.y_nm), reach = s.radius_nm;
    if (s.style.shape == DoctrineShape::Line) reach = line_radius_nm(s);
    if (s.style.shape == DoctrineShape::Route) {
        const double dx = s.to_x_nm - s.x_nm, dy = s.to_y_nm - s.y_nm;
        const double part = std::clamp(((x - s.x_nm) * dx + (y - s.y_nm) * dy) / std::max(1e-6, dx * dx + dy * dy), 0.0, 1.0);
        from_center = std::hypot(x - (s.x_nm + part * dx), y - (s.y_nm + part * dy));
    }
    return std::max(0.0, from_center - reach);
}
// Near enough to the area to be worth going after.
inline bool concerns(const Strategy& s, double x, double y) { return outside_nm(s, x, y) <= s.pursuit_nm; }

struct Point { double x = 0.0, y = 0.0; };
inline Point middle(const Strategy& s) {
    if (s.style.shape == DoctrineShape::Route) return {(s.x_nm + s.to_x_nm) / 2.0, (s.y_nm + s.to_y_nm) / 2.0};
    if (s.style.shape == DoctrineShape::Line) return {s.to_x_nm, s.to_y_nm};
    return {s.x_nm, s.y_nm};
}

// Whom the orders are about. A contact of unknown kind could be a ship or a submarine.
inline bool about(const DoctrineStyle& d, PlatformDomain domain) {
    if (d.targets == TargetChoice::Aircraft || domain == PlatformDomain::Air) return false;
    return d.targets == TargetChoice::Any || domain == PlatformDomain::Unknown ||
        (d.targets == TargetChoice::Submarines) == (domain == PlatformDomain::Subsurface);
}

// Where a ship should go while nothing happens. Ship number `index` of `count`
// alternates between the points of its own beat as `leg` counts up.
inline Point station(const Strategy& s, size_t index, size_t count, unsigned leg) {
    const double pi = 3.14159265358979323846;
    const double ships = static_cast<double>(std::max<size_t>(1, count)), share = (static_cast<double>(index) + 0.5) / ships;
    const auto from_center = [&](double degrees, double distance) {
        return Point{s.x_nm + std::sin(degrees * pi / 180.0) * distance, s.y_nm + std::cos(degrees * pi / 180.0) * distance};
    };
    if (s.style.shape == DoctrineShape::Line) {
        const double middle = std::atan2(s.to_x_nm - s.x_nm, s.to_y_nm - s.y_nm) * 180.0 / pi, reach = s.style.arc_deg;
        return from_center(middle - reach + 2.0 * reach * share + (leg % 2 ? 0.8 : -0.8) * reach / ships, line_radius_nm(s));
    }
    if (s.style.travel_first && leg == 0) return {s.x_nm, s.y_nm};
    if (s.style.shape == DoctrineShape::Route) {
        const bool back = s.style.travel_first ? leg % 2 == 0 : (leg + index) % 2 != 0;
        return back ? Point{s.x_nm, s.y_nm} : Point{s.to_x_nm, s.to_y_nm};
    }
    return from_center(360.0 * share + 90.0 * leg, 0.6 * s.radius_nm);
}

// What a definition makes the computer do, in words. Made from the settings, so
// that it is always true.
inline std::string explain(const DoctrineStyle& d) {
    const auto number = [](float value) { char text[24]; std::snprintf(text, sizeof(text), "%g", value); return std::string(text); };
    std::string text = d.travel_first ? "Ships go straight to the area and look for nobody on the way; aircraft scout ahead. Then they " : "Ships ";
    text += d.shape == DoctrineShape::Circle ? "patrol a circle." : d.shape == DoctrineShape::Route ? "sweep a route from end to end." :
        d.shape == DoctrineShape::Line ? "share a line across an approach, " + number(d.arc_deg) + " degrees to each side." : "stay around their starting positions.";
    if (d.targets == TargetChoice::Aircraft) text += " They wait there for aircraft and go after nobody.";
    else if (d.targets != TargetChoice::Any) text += std::string(" They are only after ") + (d.targets == TargetChoice::Ships ? "ships." : "submarines.");
    if (d.targets == TargetChoice::Aircraft) return text + (d.supply_ships ? " Supply ships come along." : "");
    if (d.look_first == LookFirst::Nobody) text += " They do not go to look at unknown contacts.";
    else {
        text += d.look_first == LookFirst::Merchants ? " They look at merchant ships first" : d.look_first == LookFirst::Nearest ? " They look at the nearest contact first" : " They look at likely warships first";
        text += ", going as close as " + number(d.inspect_nm) + " nm" + (d.look_on_hold ? ", even when the rules let them attack nobody." : ", but only when the rules let them attack somebody.");
    }
    text += d.enemy == EnemyAction::Ignore ? " They leave known enemies alone." : d.enemy == EnemyAction::Shadow ? " They follow known enemies at a distance" : " They go after known enemies";
    if (d.enemy != EnemyAction::Ignore) text += d.keep_nm > 0.0f ? ", keeping " + number(d.keep_nm) + " nm away." : ".";
    if (d.supply_ships) text += " Supply ships come along.";
    return text;
}
// The rules of engagement that come with the orders, or nothing.
inline std::string explain_rules(const Doctrine& rules, uint32_t rules_set) {
    std::string text;
    for (size_t i = 0; i < DOCTRINE_FIELDS; ++i) {
        const auto field = static_cast<DoctrineField>(i);
        if (!(rules_set & doctrine_bit(field))) continue;
        std::string label = game_doctrine::info(field).label;
        if (std::string(game_doctrine::info(field).group) == game_doctrine::WRA_FULL) label = std::string(game_doctrine::WRA) + " " + std::string(1, static_cast<char>(label[0] + 32)) + label.substr(1);
        else label[0] = static_cast<char>(label[0] + 32);
        text += (text.empty() ? "Comes with its own rules: " : ", ") + label + " " + game_doctrine::text(field, rules[field]);
    }
    return text.empty() ? text : text + ".";
}

// Files. A definition as it stands in a catalog or a scenario:
//   { "key": "raid", "name": "Attack shipping", "summary": "...", "shape": "route", "look_first": "merchants", ... }
struct Definition {
    DoctrineStyle style;
    std::string summary;
    float radius_nm = 15.0f, pursuit_nm = 10.0f; // What new orders start with.
    Doctrine rules; uint32_t rules_set = 0;      // The same.
    bool user = false;
};

template<class Json> DoctrineStyle read_style(const Json& object) {
    if (!object.is_object()) throw std::runtime_error("a doctrine must be an object");
    DoctrineStyle d;
    const auto fail = [&](const std::string& what) -> std::runtime_error { return std::runtime_error("doctrine '" + std::string(d.key) + "': " + what); };
    const auto text = [&](const char* key, auto& field) {
        if (!object.contains(key) || !object.at(key).is_string()) throw fail(std::string(key) + " is missing");
        const auto value = object.at(key).template get<std::string>();
        if (value.size() >= sizeof(field)) throw fail(std::string(key) + " is too long");
        set_text(field, value);
    };
    const auto choice = [&](const char* key, const auto& list, auto& field) {
        if (!object.contains(key)) return;
        const std::string value = object.at(key).is_string() ? object.at(key).template get<std::string>() : std::string{};
        for (size_t i = 0; i < list.size(); ++i) if (value == list[i].key) { field = static_cast<std::remove_reference_t<decltype(field)>>(i); return; }
        throw fail("unknown value for " + std::string(key));
    };
    const auto flag = [&](const char* key, uint8_t& field) {
        if (!object.contains(key)) return;
        if (!object.at(key).is_boolean()) throw fail(std::string(key) + " must be true or false");
        field = object.at(key).template get<bool>() ? 1 : 0;
    };
    const auto number = [&](const char* key, float& field) {
        if (!object.contains(key)) return;
        if (!object.at(key).is_number()) throw fail(std::string(key) + " must be a number");
        field = static_cast<float>(object.at(key).template get<double>());
    };
    text("key", d.key); text("name", d.name);
    choice("shape", SHAPES, d.shape); choice("look_first", LOOKS, d.look_first); choice("enemy", ENEMIES, d.enemy); choice("targets", TARGETS, d.targets);
    flag("look_on_hold", d.look_on_hold); flag("travel_first", d.travel_first); flag("supply_ships", d.supply_ships);
    number("patrol_kts", d.patrol_kts); number("submarine_kts", d.submarine_kts); number("inspect_nm", d.inspect_nm);
    number("keep_nm", d.keep_nm); number("arc_deg", d.arc_deg);
    if (const std::string wrong = problem(d); !wrong.empty()) throw fail(wrong);
    return d;
}
// The rules of engagement a definition brings along. The first doctrines had two
// settings of their own for what the rules now say.
template<class Json, class Orders> void read_rules(const Json& definition, Orders& into) {
    const auto set = [&](DoctrineField field, uint8_t value) { into.rules[field] = value; into.rules_set |= doctrine_bit(field); };
    if (definition.contains("radar")) {
        const auto& word = definition.at("radar");
        if (word == "active") set(DoctrineField::Radar, static_cast<uint8_t>(EmconMode::Active));
        else if (word == "silent") set(DoctrineField::Radar, static_cast<uint8_t>(EmconMode::Passive));
        else if (word != "as_set") throw std::runtime_error("doctrine: unknown value for radar");
    }
    if (definition.contains("withdraw_pct")) {
        const auto& number = definition.at("withdraw_pct");
        const double share = number.is_number() ? number.template get<double>() : -1.0;
        if (!(share >= 0.0 && share <= 100.0)) throw std::runtime_error("doctrine: withdraw_pct must be 0 to 100");
        const auto value = static_cast<uint8_t>(5 * std::lround(share / 5.0));
        if (value != Doctrine{}[DoctrineField::WithdrawBelow]) set(DoctrineField::WithdrawBelow, value);
    }
    if (definition.contains("rules_of_engagement")) into.rules_set |= game_doctrine::read(definition.at("rules_of_engagement"), into.rules);
}
inline double tidy(float value) { return std::round(value * 100.0) / 100.0; }
template<class Json> Json write_style(const DoctrineStyle& d) {
    Json object = Json::object();
    object["key"] = std::string(d.key); object["name"] = std::string(d.name);
    object["shape"] = SHAPES[static_cast<size_t>(d.shape)].key;
    object["targets"] = TARGETS[static_cast<size_t>(d.targets)].key;
    object["look_first"] = LOOKS[static_cast<size_t>(d.look_first)].key;
    object["look_on_hold"] = d.look_on_hold != 0;
    object["inspect_nm"] = tidy(d.inspect_nm);
    object["enemy"] = ENEMIES[static_cast<size_t>(d.enemy)].key;
    object["keep_nm"] = tidy(d.keep_nm);
    object["travel_first"] = d.travel_first != 0;
    object["supply_ships"] = d.supply_ships != 0;
    object["patrol_kts"] = tidy(d.patrol_kts); object["submarine_kts"] = tidy(d.submarine_kts);
    object["arc_deg"] = tidy(d.arc_deg);
    return object;
}

// GR-104: how a side plays, as rules of engagement for everything a scenario leaves open. Data only:
// nothing in the game may ask for a style by its name.
struct PlayStyle {
    std::string key, name, summary;
    Doctrine rules;
    uint32_t rules_set = 0;
};

class Catalog {
public:
    std::vector<Definition> list;
    std::vector<PlayStyle> styles; // The first is the usual one.
    Doctrine defaults; // What a side has where its scenario sets nothing.
    nlohmann::json user_defaults; // Those the player has changed.
    nlohmann::json user_styles;   // The player's own.
    std::string user_problem; // The player's own file could not be read; the game goes on without it.

    static std::filesystem::path supplied_file(const std::filesystem::path& root) { return root / "config" / "doctrines.json"; }
    static std::filesystem::path user_file(const std::filesystem::path& root) { return player_folder::doctrines(root); }

    static Catalog load(const std::filesystem::path& root) {
        Catalog c;
        c.add_file(supplied_file(root), false);
        if (!c.find("none")) throw std::runtime_error("the doctrine catalog has no 'none'");
        std::error_code error;
        if (std::filesystem::exists(user_file(root), error)) {
            Catalog with = c;
            try { with.add_file(user_file(root), true); c = std::move(with); }
            catch (const std::exception& problem) { c.user_problem = problem.what(); }
        }
        return c;
    }
    // Empty: the usual one.
    const PlayStyle* style(const std::string& key) const {
        for (const auto& s : styles) if (key.empty() || key == s.key) return &s;
        return nullptr;
    }
    // What a side starts from. The usual style counts less than what the player has set as defaults, another one more.
    // Neutrals have no style: they do not fight.
    Doctrine side_rules(const std::string& key, bool neutral) const {
        Doctrine rules = defaults;
        if (neutral || styles.empty()) return rules;
        const auto take = [&](const PlayStyle& s) { for (size_t i = 0; i < DOCTRINE_FIELDS; ++i) if (s.rules_set >> i & 1u) rules.value[i] = s.rules.value[i]; };
        take(styles.front());
        if (user_defaults.is_object()) game_doctrine::read(user_defaults, rules);
        const PlayStyle* chosen = style(key);
        if (!chosen) throw std::runtime_error("unknown play style '" + key + "'");
        if (chosen != &styles.front()) take(*chosen);
        return rules;
    }
    // For people to choose from.
    nlohmann::json style_list() const {
        auto all = nlohmann::json::array();
        for (const auto& s : styles) all.push_back({{"key", s.key}, {"name", s.name}, {"summary", s.summary}});
        return all;
    }
    static std::string style_of(const nlohmann::json& scenario, const std::string& side) {
        if (scenario.is_object() && scenario.contains("sides") && scenario.at("sides").is_array())
            for (const auto& entry : scenario.at("sides"))
                if (entry.is_object() && entry.contains("play_style") && entry.at("play_style").is_string() && entry.value("id", std::string{}) == side) return entry.at("play_style").get<std::string>();
        return {};
    }
    // A player wants a side to play otherwise than the scenario says. Then the style counts more than the side's own
    // rules, where it has something to say. Missions and units keep theirs: those are their tasks.
    void choose_style(nlohmann::json& scenario, const std::string& side, const std::string& key) const {
        const PlayStyle* wanted = style(key);
        if (!wanted) throw std::runtime_error("unknown play style '" + key + "'");
        if (key.empty() || style(style_of(scenario, side)) == wanted) return;
        if (!scenario.contains("sides") || !scenario["sides"].is_array()) scenario["sides"] = nlohmann::json::array();
        nlohmann::json* entry = nullptr;
        for (auto& s : scenario["sides"]) if (s.is_object() && s.value("id", std::string{}) == side) entry = &s;
        if (!entry) { scenario["sides"].push_back({{"id", side}}); entry = &scenario["sides"].back(); }
        (*entry)["play_style"] = wanted->key;
        for (const char* place : {"rules_of_engagement", "doctrine"}) // Older files have the rules in "doctrine".
            if (entry->contains(place) && (*entry)[place].is_object())
                for (size_t i = 0; i < DOCTRINE_FIELDS; ++i)
                    if ((wanted->rules_set | styles.front().rules_set) >> i & 1u) (*entry)[place].erase(game_doctrine::info(static_cast<DoctrineField>(i)).key);
    }
    const Definition* find(const std::string& key) const {
        for (const auto& d : list) if (key == d.style.key) return &d;
        return nullptr;
    }
    // Changes orders to another doctrine. Rules that came with the one before go with
    // it; those somebody has changed stay.
    static void choose(Strategy& orders, const Definition* before, const Definition& chosen) {
        for (size_t i = 0; before && i < DOCTRINE_FIELDS; ++i)
            if ((before->rules_set >> i & 1u) && orders.rules.value[i] == before->rules.value[i]) orders.rules_set &= ~(1u << i);
        for (size_t i = 0; i < DOCTRINE_FIELDS; ++i)
            if (chosen.rules_set >> i & 1u) { orders.rules_set |= 1u << i; orders.rules.value[i] = chosen.rules.value[i]; }
        game_doctrine::tidy_rules(orders);
        orders.style = chosen.style; orders.radius_nm = chosen.radius_nm; orders.pursuit_nm = chosen.pursuit_nm;
    }
    // A scenario needs to carry a definition unless everybody has it.
    bool supplied(const DoctrineStyle& style) const {
        const auto* known = find(style.key);
        return known && !known->user && known->style == style;
    }
    // Writes the player's own doctrines. A failed save leaves the old file as it was.
    void save_user(const std::filesystem::path& root) const {
        nlohmann::ordered_json all = nlohmann::ordered_json::array();
        for (const auto& d : list) {
            if (!d.user) continue;
            auto object = write_style<nlohmann::ordered_json>(d.style);
            object["summary"] = d.summary; object["radius_nm"] = tidy(d.radius_nm); object["pursuit_nm"] = tidy(d.pursuit_nm);
            if (d.rules_set) object["rules_of_engagement"] = game_doctrine::write<nlohmann::ordered_json>(d.rules, d.rules_set);
            all.push_back(std::move(object));
        }
        const auto file = user_file(root);
        std::filesystem::create_directories(file.parent_path());
        auto temporary = file;
        temporary += ".tmp";
        {
            std::ofstream output(temporary, std::ios::binary | std::ios::trunc);
            nlohmann::ordered_json content;
            if (user_defaults.is_object()) content["defaults"] = user_defaults;
            if (user_styles.is_array()) content["play_styles"] = user_styles;
            content["doctrines"] = std::move(all);
            output << content.dump(2, ' ', false, nlohmann::ordered_json::error_handler_t::replace) << '\n';
            if (!output.flush()) throw std::runtime_error("cannot write " + file.string());
        }
        std::filesystem::rename(temporary, file);
    }

private:
    void add_file(const std::filesystem::path& file, bool user) {
        std::ifstream input(file);
        if (!input) throw std::runtime_error("cannot open doctrine catalog: " + file.string());
        const auto root = nlohmann::json::parse(input);
        if (!root.is_object() || !root.contains("doctrines") || !root.at("doctrines").is_array()) throw std::runtime_error("no \"doctrines\" in " + file.string());
        if (root.contains("defaults")) {
            game_doctrine::read(root.at("defaults"), defaults);
            if (user) user_defaults = root.at("defaults");
        }
        if (root.contains("play_styles"))
            for (const auto& entry : root.at("play_styles")) {
                PlayStyle s;
                s.key = entry.at("key").get<std::string>(); s.name = entry.at("name").get<std::string>(); s.summary = entry.value("summary", std::string{});
                if (s.key.empty() || s.key.size() > 23 || s.name.empty() || s.name.size() > 39) throw std::runtime_error("play style: a key has 1 to 23 letters and a name 1 to 39");
                s.rules_set = game_doctrine::read(entry.value("rules_of_engagement", nlohmann::json::object()), s.rules);
                // A player's own may replace one that comes with the game, and stays where it was.
                const auto known = std::find_if(styles.begin(), styles.end(), [&](const PlayStyle& other) { return other.key == s.key; });
                if (known != styles.end() && !user) throw std::runtime_error("two play styles have the key '" + s.key + "'");
                if (user) user_styles = root.at("play_styles");
                if (known != styles.end()) *known = std::move(s); else styles.push_back(std::move(s));
            }
        for (const auto& entry : root.at("doctrines")) {
            Definition d;
            d.style = read_style(entry);
            d.summary = entry.value("summary", std::string{});
            d.user = user;
            read_rules(entry, d);
            Strategy orders;
            orders.style = d.style; orders.to_x_nm = 20.0f;
            orders.radius_nm = d.radius_nm = entry.value("radius_nm", d.radius_nm);
            orders.pursuit_nm = d.pursuit_nm = entry.value("pursuit_nm", d.pursuit_nm);
            if (const std::string wrong = problem(orders); !wrong.empty()) throw std::runtime_error("doctrine '" + std::string(d.style.key) + "': " + wrong);
            if (find(d.style.key)) throw std::runtime_error("two doctrines have the key '" + std::string(d.style.key) + "'");
            list.push_back(std::move(d));
        }
    }
};

// Scenario form:
//   { "strategy": "raid", "point": {"x_nm": 0, "y_nm": 0}, "to": {...}, "radius_nm": 15, "pursuit_nm": 10 }
// with a "definition" when the doctrine is not one that comes with the game. Takes its
// own keys out of `object`: older files keep rules of engagement in the same place.
template<class Json>
Strategy read(Json& object, const Catalog& catalog) {
    Strategy s;
    if (!object.is_object()) throw std::runtime_error("doctrine must be an object");
    if (object.contains("definition")) {
        s.style = read_style(object.at("definition"));
        read_rules(object.at("definition"), s);
        if (object.contains("strategy") && object.at("strategy") != std::string(s.style.key)) throw std::runtime_error("doctrine: strategy and definition differ");
    } else if (object.contains("strategy")) {
        const std::string key = object.at("strategy").is_string() ? object.at("strategy").template get<std::string>() : std::string{};
        const auto* known = catalog.find(key);
        if (!known) throw std::runtime_error("unknown doctrine '" + key + "'");
        s.style = known->style; s.radius_nm = known->radius_nm; s.pursuit_nm = known->pursuit_nm;
        s.rules = known->rules; s.rules_set = known->rules_set;
    }
    const auto number = [&](const Json& from, const char* key, float fallback) {
        if (!from.contains(key)) return fallback;
        if (!from.at(key).is_number()) throw std::runtime_error(std::string("doctrine: ") + key + " must be a number");
        return static_cast<float>(from.at(key).template get<double>());
    };
    const auto place = [&](const char* key, bool needed, float& x, float& y) {
        if (!object.contains(key)) {
            if (needed) throw std::runtime_error("doctrine '" + std::string(s.style.key) + "' needs \"" + key + "\"");
            return;
        }
        const auto& at = object.at(key);
        if (!at.is_object() || !at.contains("x_nm") || !at.contains("y_nm")) throw std::runtime_error(std::string("doctrine: ") + key + " needs x_nm and y_nm");
        x = number(at, "x_nm", 0.0f); y = number(at, "y_nm", 0.0f);
    };
    const auto& shape = shape_info(s.style.shape);
    place("point", shape.point[0] != '\0', s.x_nm, s.y_nm);
    place("to", shape.to[0] != '\0', s.to_x_nm, s.to_y_nm);
    s.radius_nm = number(object, "radius_nm", s.radius_nm);
    s.pursuit_nm = number(object, "pursuit_nm", s.pursuit_nm);
    if (object.contains("rules_of_engagement")) { s.rules = {}; s.rules_set = game_doctrine::read(object.at("rules_of_engagement"), s.rules); }
    game_doctrine::tidy_rules(s);
    if (const std::string wrong = problem(s); !wrong.empty()) throw std::runtime_error("doctrine: " + wrong);
    for (const char* key : {"strategy", "definition", "rules_of_engagement", "point", "to", "radius_nm", "pursuit_nm"}) object.erase(key);
    return s;
}

template<class Json>
Json write(const Strategy& s, const Catalog& catalog) {
    const auto& shape = shape_info(s.style.shape);
    Json object = Json::object();
    object["strategy"] = std::string(s.style.key);
    const auto place = [](float x, float y) { Json at = Json::object(); at["x_nm"] = tidy(x); at["y_nm"] = tidy(y); return at; };
    if (shape.point[0]) object["point"] = place(s.x_nm, s.y_nm);
    if (shape.to[0]) object["to"] = place(s.to_x_nm, s.to_y_nm);
    if (shape.radius[0]) object["radius_nm"] = tidy(s.radius_nm);
    if (bounded(s)) object["pursuit_nm"] = tidy(s.pursuit_nm);
    const bool supplied = catalog.supplied(s.style);
    if (!supplied) object["definition"] = write_style<Json>(s.style);
    Strategy usual;
    if (supplied) { const auto* known = catalog.find(s.style.key); usual.rules = known->rules; usual.rules_set = known->rules_set; game_doctrine::tidy_rules(usual); }
    if (!(usual.rules == s.rules) || usual.rules_set != s.rules_set) object["rules_of_engagement"] = game_doctrine::write<Json>(s.rules, s.rules_set);
    return object;
}

// The plainest orders: what a side without a doctrine has.
inline bool nothing_ordered(const Strategy& s) { return s.style == DoctrineStyle{} && s.rules_set == 0; }

// Scenario form of a side's missions: a list of doctrines as above, each with a "name".
template<class Json>
std::vector<Mission> read_missions(const Json& list, const Catalog& catalog) {
    if (!list.is_array() || list.size() > MAX_MISSIONS) throw std::runtime_error("missions must be a list of at most " + std::to_string(MAX_MISSIONS));
    std::vector<Mission> missions;
    for (const auto& entry : list) {
        const std::string name = entry.is_object() && entry.contains("name") && entry.at("name").is_string() ? entry.at("name").template get<std::string>() : std::string{};
        if (name.empty() || name.size() >= sizeof(Mission::name)) throw std::runtime_error("every mission needs a name of at most " + std::to_string(sizeof(Mission::name) - 1) + " letters");
        for (const auto& other : missions) if (name == other.name) throw std::runtime_error("two missions are called '" + name + "'");
        Mission m;
        m.id = static_cast<uint8_t>(missions.size() + 1);
        set_text(m.name, name);
        auto orders = entry;
        try { m.orders = read(orders, catalog); }
        catch (const std::exception& problem) { throw std::runtime_error("mission '" + name + "': " + problem.what()); }
        missions.push_back(m);
    }
    return missions;
}
template<class Json>
Json write_mission(const Mission& m, const Catalog& catalog) {
    Json object = Json::object();
    object["name"] = std::string(m.name);
    const Json orders = write<Json>(m.orders, catalog);
    for (const auto& [key, value] : orders.items()) object[key] = value;
    return object;
}

} // namespace game_strategy
