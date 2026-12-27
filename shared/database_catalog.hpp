#pragma once

#include "json_schema.hpp"
#include "player_folder.hpp"
#include <array>
#include <cctype>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

// The game's database as the database editor works on it: one JSON file for each
// record, checked against database/schemas. It uses nothing else of the game and
// has no Qt. Players change nothing that comes with the game: their records, and their
// versions of the game's, are in player/database. docs/DATABASE_EDITOR.md describes it for the user.
namespace database {
using json_schema::Json;
using json_schema::Pointer;
using json_schema::Problem;
namespace fs = std::filesystem;

struct Kind {
    const char* folder;
    const char* entity; // The name in the schema's file and in the ID register.
    const char* id_key;
    const char* title;
    const char* group;  // The field its records are grouped by.
};
inline constexpr std::array<Kind, 5> KINDS{{
    {"ships", "ship", "ship_id", "Ships", "ship_type"},
    {"aircraft", "aircraft", "aircraft_id", "Aircraft", "category"},
    {"weapons", "weapon", "weapon_id", "Weapons", "category"},
    {"sensors", "sensor", "sensor_id", "Sensors", "category"},
    {"facilities", "facility", "facility_id", "Land Bases", nullptr},
}};
inline constexpr int64_t FIRST_OWN_ID = 999000000, LAST_OWN_ID = 999999999;
inline constexpr int64_t FIRST_PLAYER_ID = 999500000; // The register of the game's own records ends before it.
inline constexpr const char* OWN_SOURCE = "Harpoon-MP";

inline std::string utf8(const fs::path& path) { const auto text = path.generic_u8string(); return {text.begin(), text.end()}; }
// With the line ends of the file it replaces: Git gives files Windows ones there.
inline std::string write(const Json& value, const std::string& before = {}) {
    const auto text = value.dump(2, ' ', false, Json::error_handler_t::strict) + "\n";
    if (before.find("\r\n") == std::string::npos) return text;
    std::string lines;
    for (const char c : text) { if (c == '\n') lines += '\r'; lines += c; }
    return lines;
}

inline std::string read_file(const fs::path& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) throw std::runtime_error("Cannot read " + utf8(path));
    return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}
// The old file stays whole until the new one is complete.
inline void write_file(const fs::path& path, const std::string& text) {
    auto part = path;
    part += ".tmp";
    {
        std::ofstream output(part, std::ios::binary | std::ios::trunc);
        output << text;
        output.flush();
        if (!output) { output.close(); std::error_code ignored; fs::remove(part, ignored); throw std::runtime_error("Cannot write " + utf8(path)); }
    }
    std::error_code error;
    fs::rename(part, path, error);
    if (error) { std::error_code ignored; fs::remove(part, ignored); throw std::runtime_error("Cannot write " + utf8(path) + ": " + error.message()); }
}

// "/game_attributes/max_speed_kts" as "game_attributes.max_speed_kts" and "/sensors/0/label" as "sensors[1].label".
inline std::string label(const Pointer& where) {
    std::string text;
    std::vector<std::string> steps;
    for (Pointer at = where; !at.empty(); at.pop_back()) steps.push_back(at.back());
    for (auto step = steps.rbegin(); step != steps.rend(); ++step) {
        const bool number = !step->empty() && std::all_of(step->begin(), step->end(), [](unsigned char c) { return std::isdigit(c); });
        text += number && !text.empty() ? "[" + std::to_string(std::stoul(*step) + 1) + "]" : (text.empty() ? "" : ".") + *step;
    }
    return text;
}
inline std::string describe(const Problem& problem) { return (problem.where.empty() ? "The record" : label(problem.where)) + " " + problem.what; }

inline std::string trimmed(std::string text) {
    const auto space = [](unsigned char c) { return std::isspace(c); };
    text.erase(text.begin(), std::find_if_not(text.begin(), text.end(), space));
    text.erase(std::find_if_not(text.rbegin(), text.rend(), space).base(), text.end());
    return text;
}
inline std::string lower(std::string text) { for (char& c : text) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a'); return text; }

inline const Json* get(const Json& record, const Pointer& where) { return record.contains(where) ? &record.at(where) : nullptr; }
inline std::string text_at(const Json& record, const char* pointer) {
    const auto* value = get(record, Pointer(pointer));
    return value && value->is_string() ? value->get<std::string>() : std::string{};
}

// Which kind of record a field's number stands for, or -1.
inline int refers_to(const std::string& key) {
    if (key == "covered_weapons") return 2;
    for (size_t i = 0; i < KINDS.size(); ++i) if (key == KINDS[i].id_key) return static_cast<int>(i);
    return -1;
}

// Calls use(kind, id, where) for every other record this one names.
inline void each_reference(const Json& value, const Pointer& at, const std::function<void(int, const Json&, const Pointer&)>& use) {
    if (value.is_array()) for (size_t i = 0; i < value.size(); ++i) each_reference(value[i], at / i, use);
    if (!value.is_object()) return;
    for (const auto& [key, part] : value.items()) {
        const int kind = refers_to(key);
        if (kind < 0 || at.empty()) each_reference(part, at / key, use);
        else if (part.is_array()) for (size_t i = 0; i < part.size(); ++i) use(kind, part[i], at / key / i);
        else use(kind, part, at / key);
    }
}

// One column of the table: a single value, or a whole list.
struct Field {
    Pointer where;
    Json schema; // Its rules. A field that no schema describes gets the types found in the records.
    bool described = true;
    bool list = false; // A list of groups of fields, written as JSON in a table.
    bool required = false; // By the group it is in.
};

// ---- Values as text, for the table and for CSV ----

inline std::string to_text(const Json* value) {
    if (!value || value->is_null()) return {};
    if (value->is_string()) return value->get<std::string>();
    if (value->is_array() && !value->empty() && std::all_of(value->begin(), value->end(), [](const Json& v) {
            return v.is_number() || (v.is_string() && !v.get_ref<const std::string&>().empty() && v.get_ref<const std::string&>().find(';') == std::string::npos
                && trimmed(v.get<std::string>()) == v.get_ref<const std::string&>()); }) && !(value->front().is_string() && value->front().get_ref<const std::string&>().front() == '[')) {
        std::string text;
        for (const auto& part : *value) text += (text.empty() ? "" : "; ") + to_text(&part);
        return text;
    }
    return value->dump(-1, ' ', false, Json::error_handler_t::replace);
}

struct Parsed { std::optional<Json> value; std::string problem; }; // No value: the field is left out.

inline Parsed parse(const json_schema::Schema& all, const Json& given, const std::string& raw) {
    const Json& schema = all.resolve(given);
    const std::string text = trimmed(raw);
    if (text.empty()) return {};
    std::optional<Json> value;
    if (schema.contains("enum")) {
        for (const auto& choice : schema["enum"]) if (!choice.is_null() && to_text(&choice) == text) return {choice, {}};
        for (const auto& choice : schema["enum"]) if (!choice.is_null() && lower(to_text(&choice)) == lower(text)) return {choice, {}};
        value = Json(text); // Not one of them; the check below says which there are.
    }
    if (!value && json_schema::allows(schema, "array") && (json_schema::types(schema).size() || schema.contains("items"))) {
        Json list = Json::array();
        if (text.front() == '[') {
            list = Json::parse(text, nullptr, false);
            if (list.is_discarded()) return {{}, "is a list that cannot be read"};
        } else {
            std::istringstream parts(text);
            const Json any = Json::object();
            const Json& items = schema.contains("items") ? schema["items"] : any;
            for (std::string part; std::getline(parts, part, ';');) {
                if (trimmed(part).empty()) continue;
                auto one = parse(all, items, part);
                if (!one.problem.empty()) return one;
                if (one.value) list.push_back(std::move(*one.value));
            }
        }
        value = std::move(list);
    }
    if (!value && (json_schema::allows(schema, "integer") || json_schema::allows(schema, "number"))) {
        const auto number = Json::parse(text, nullptr, false);
        if (number.is_number() && std::isfinite(number.get<double>())) value = number;
    }
    if (!value && !json_schema::types(schema).empty() && json_schema::allows(schema, "boolean")) {
        const auto word = lower(text);
        if (word == "true" || word == "yes") value = Json(true);
        else if (word == "false" || word == "no") value = Json(false);
    }
    if (!value && text.front() == '{' && json_schema::allows(schema, "object")) {
        const auto group = Json::parse(text, nullptr, false);
        if (group.is_object()) value = group;
    }
    if (!value) value = Json(text); // Text, or the wrong type; the check says so.
    if (const auto problems = all.check(given, *value); !problems.empty())
        return {{}, (problems.front().where.empty() ? "" : label(problems.front().where) + " ") + problems.front().what};
    return {std::move(value), {}};
}

// ---- CSV ----

inline std::string csv_cell(const std::string& text) {
    if (text.find_first_of("\",;\r\n") == std::string::npos && trimmed(text) == text) return text;
    std::string quoted = "\"";
    for (const char c : text) { quoted += c; if (c == '"') quoted += '"'; }
    return quoted + "\"";
}

struct CsvRow { int line = 1; std::vector<std::string> cells; };

// Spreadsheets in some countries write semicolons or tabs instead of commas.
inline std::vector<CsvRow> read_csv(std::string text) {
    if (text.rfind("\xEF\xBB\xBF", 0) == 0) text.erase(0, 3);
    const auto head = text.substr(0, text.find('\n'));
    const char separator = head.find(',') != std::string::npos ? ',' : head.find('\t') != std::string::npos ? '\t' : ';';
    std::vector<CsvRow> rows;
    CsvRow row;
    std::string cell;
    bool quoted = false, any = false;
    int line = 1;
    const auto end_row = [&] {
        row.cells.push_back(std::move(cell)); cell.clear();
        if (std::any_of(row.cells.begin(), row.cells.end(), [](const auto& c) { return !trimmed(c).empty(); })) rows.push_back(std::move(row));
        row = {}; any = false;
    };
    for (size_t i = 0; i < text.size(); ++i) {
        const char c = text[i];
        if (!any) { row.line = line; any = true; }
        if (c == '\n') ++line;
        if (quoted) {
            if (c == '"' && i + 1 < text.size() && text[i + 1] == '"') { cell += '"'; ++i; }
            else if (c == '"') quoted = false;
            else if (c != '\r' || i + 1 >= text.size() || text[i + 1] != '\n') cell += c;
        } else if (c == '"' && cell.empty()) quoted = true;
        else if (c == separator) { row.cells.push_back(std::move(cell)); cell.clear(); }
        else if (c == '\n') end_row();
        else if (c != '\r') cell += c;
    }
    if (quoted) throw std::runtime_error("The CSV file ends inside a quoted cell. It is not complete.");
    if (any) end_row();
    return rows;
}

// ---- The catalogue ----

struct Record {
    int kind = 0;
    fs::path file;        // Empty until the first save.
    bool own = false;     // The file is in the player's folder.
    Json original;        // What the game itself says, for a record that comes with it.
    fs::path original_file;
    std::string original_text;
    std::string on_disk;  // What the file held when it was read.
    Json data, saved;     // Null: there is no such record (now, or in the files).
    std::string broken;   // Why the file cannot be read.
    std::vector<Problem> problems;

    const Kind& about() const { return KINDS[static_cast<size_t>(kind)]; }
    bool exists() const { return !data.is_null() || !broken.empty(); }
    bool changed() const { return data != saved; }
    bool differs() const { return !original.is_null() && data != original; } // The player's version of a record of the game.
    bool mine() const { return own || file.empty(); }
    int64_t id() const { const auto* value = data.is_object() && data.contains(about().id_key) ? &data[about().id_key] : nullptr; return value && value->is_number_integer() ? value->get<int64_t>() : 0; }
    std::string name() const { const auto name = text_at(data, "/name"); return !name.empty() ? name : !file.empty() ? utf8(file.filename()) : "(no name)"; }
    std::string group() const { return about().group ? text_at(data, (std::string("/") + about().group).c_str()) : std::string{}; }
    bool submarine() const { const auto type = text_at(data, "/contact_type"); return kind == 0 && (type == "subsurface" || lower(group()).find("submarine") != std::string::npos); }
};

struct ImportResult {
    int kind = -1;
    int changed = 0, added = 0, unchanged = 0;
    std::vector<std::string> changes, problems; // A row with a problem is left out.
};

enum class Scope {
    Player, // Changes go to the player's folder.
    Game    // The records that come with the game, for those who maintain it.
};

class Catalog {
public:
    explicit Catalog(fs::path root, Scope scope = Scope::Player) : root_(std::move(root)), scope_(scope) { reload(); }
    Scope scope() const { return scope_; }

    // Reads everything again. Changes that were not saved are lost.
    void reload() {
        records_.clear(); undo_.clear(); redo_.clear();
        for (size_t kind = 0; kind < KINDS.size(); ++kind) {
            schemas_[kind] = json_schema::Schema(Json::parse(read_file(folder() / "schemas" / (std::string(KINDS[kind].entity) + ".schema.json"))));
            for (const bool own : {false, true}) {
            if (own && scope_ == Scope::Game) break;
            std::vector<fs::path> files;
            std::error_code error;
            for (const auto& entry : fs::directory_iterator((own ? player_folder::database(root_) : folder()) / KINDS[kind].folder, error))
                if (entry.is_regular_file() && entry.path().extension() == ".json") files.push_back(entry.path());
            std::sort(files.begin(), files.end());
            for (const auto& file : files) {
                auto record = std::make_unique<Record>();
                record->kind = static_cast<int>(kind);
                record->file = file;
                record->own = own;
                try {
                    record->on_disk = read_file(file);
                    record->data = Json::parse(record->on_disk);
                    if (!record->data.is_object()) throw std::runtime_error("It holds no record.");
                } catch (const std::exception& problem) { record->data = nullptr; record->broken = problem.what(); }
                record->saved = record->data;
                if (!own && scope_ == Scope::Player) { record->original = record->data; record->original_file = file; record->original_text = record->on_disk; }
                // The player's version of a record takes the place of the game's.
                auto* game = own && record->data.is_object() ? find(static_cast<int>(kind), record->id()) : nullptr;
                if (game && !game->own) {
                    game->data = game->saved = std::move(record->data);
                    game->file = file; game->on_disk = std::move(record->on_disk); game->own = true;
                } else records_.push_back(std::move(record));
            }
            }
        }
        check_all();
    }

    const fs::path& root() const { return root_; }
    fs::path folder() const { return root_ / "database"; }
    const json_schema::Schema& schema(int kind) const { return schemas_[static_cast<size_t>(kind)]; }
    const std::vector<std::unique_ptr<Record>>& records() const { return records_; }

    Record* find(int kind, int64_t id) const {
        for (const auto& record : records_) if (record->kind == kind && record->data.is_object() && record->id() == id) return record.get();
        return nullptr;
    }

    // ---- Changes. Each call is one step to undo. ----

    using Edit = std::pair<Record*, Json>; // The record and what it becomes; null removes it.
    void edit(std::vector<Edit> edits) {
        std::vector<Change> step;
        for (auto& [record, next] : edits) if (record->data != next) step.push_back({record, record->data, std::move(next)});
        for (const auto& change : step) if (change.after.is_null() && !change.record->original.is_null()) throw std::runtime_error(change.record->name() + " comes with the game and cannot be deleted");
        if (step.empty()) return;
        redo_.clear();
        for (const auto& change : step) change.record->data = change.after;
        recheck(step);
        undo_.push_back(std::move(step));
    }
    bool can_undo() const { return !undo_.empty(); }
    bool can_redo() const { return !redo_.empty(); }
    Record* undo() { return replay(undo_, redo_, true); }
    Record* redo() { return replay(redo_, undo_, false); }

    // Sets one value, or takes the field away. Groups come and go with their fields.
    static void set(Json& data, const Json& schema_root, const Pointer& where, const std::optional<Json>& value) {
        if (value) {
            Pointer group;
            std::vector<std::string> steps;
            for (Pointer at = where; !at.empty(); at.pop_back()) steps.push_back(at.back());
            for (size_t i = steps.size(); i-- > 1;) { // A group that was written as null or as one number.
                group /= steps[i];
                if (!data.contains(group) || !(data.at(group).is_object() || data.at(group).is_array())) put(data, schema_root, group, Json::object());
            }
            put(data, schema_root, where, *value);
            return;
        }
        if (!data.contains(where)) return;
        Pointer group = where;
        group.pop_back();
        auto& holder = data.at(group);
        if (holder.is_array()) { holder.erase(static_cast<size_t>(std::stoul(where.back()))); return; }
        holder.erase(where.back());
        if (holder.empty() && !group.empty() && !is_required(schema_root, group)) {
            Pointer outer = group;
            outer.pop_back();
            if (data.at(outer).is_object()) set(data, schema_root, group, std::nullopt);
        }
    }
    // What an empty cell means: null where the field must be there and may be null.
    std::optional<Json> empty_value(int kind, const Json& data, const Pointer& where) const {
        const Json* rules = rules_at(kind, where);
        const auto* now = get(data, where);
        if (now && now->is_null()) return Json(nullptr);
        if (is_required(schema(kind).root(), where) && rules && json_schema::allows(*rules, "null") && !json_schema::types(*rules).empty()) return Json(nullptr);
        return std::nullopt;
    }

    // An empty record with everything the schema demands. What has no obvious value
    // is null, which the check then asks for.
    Record* create(int kind, const std::string& name, const std::vector<std::pair<std::string, std::string>>& given = {}) {
        Json data = skeleton(kind, schema(kind).root());
        own_identity(kind, data, next_id());
        data["name"] = name;
        for (const auto& [key, value] : given) data[key] = value;
        return add(kind, std::move(data));
    }
    Json skeleton(int kind, const Json& given) const {
        const Json& rules = schema(kind).resolve(given);
        if (rules.contains("const")) return rules["const"];
        const auto types = json_schema::types(rules);
        if (std::find(types.begin(), types.end(), "null") != types.end() || types.empty()) return nullptr;
        if (types.front() == "array") return Json::array();
        if (types.front() != "object") return nullptr;
        Json group = Json::object();
        if (rules.contains("properties") && rules.contains("required"))
            for (const auto& [key, part] : rules["properties"].items())
                if (std::find(rules["required"].begin(), rules["required"].end(), key) != rules["required"].end()) group[key] = skeleton(kind, part);
        return group;
    }

    // Copies of one record that differ in a few fields: the ships of a class, or a
    // changed version of a weapon. A copy is this game's own, whatever the
    // original came from, so it gets an ID of the reserved range (AGENTS.md).
    std::vector<Record*> copy(const Record& source, const std::vector<std::vector<std::pair<Pointer, Json>>>& differences) {
        std::vector<Edit> edits;
        int64_t id = next_id();
        for (const auto& difference : differences) {
            Json data = source.data;
            own_identity(source.kind, data, id++);
            const auto notes = text_at(data, "/notes");
            std::string origin = "Copied from " + source.name() + " (ID " + std::to_string(source.id());
            if (const auto system = text_at(source.data, "/source/system"); !system.empty() && system != OWN_SOURCE) origin += ", " + system;
            set(data, schema(source.kind).root(), Pointer("/notes"), Json(origin + ")." + (notes.empty() ? "" : " " + notes)));
            for (const auto& [where, value] : difference) set(data, schema(source.kind).root(), where, value.is_null() ? std::nullopt : std::optional<Json>(value));
            edits.emplace_back(blank(source.kind), std::move(data));
        }
        std::vector<Record*> made;
        for (const auto& [record, data] : edits) made.push_back(record);
        edit(std::move(edits));
        return made;
    }

    // Who needs this record: other records, then scenarios.
    std::vector<Record*> used_by(const Record& wanted) const {
        std::vector<Record*> users;
        for (const auto& record : records_) {
            bool uses = false;
            if (record.get() != &wanted && record->data.is_object())
                each_reference(record->data, Pointer(), [&](int kind, const Json& id, const Pointer&) { uses |= kind == wanted.kind && id.is_number_integer() && id.get<int64_t>() == wanted.id(); });
            if (uses) users.push_back(record.get());
        }
        return users;
    }
    std::vector<std::string> scenarios_with(const Record& wanted) const {
        std::vector<std::string> found;
        if (std::string(wanted.about().group ? wanted.about().group : "") == "category" && wanted.kind != 1) return found; // Weapons and sensors.
        for (const auto& place : {root_ / "scenarios", player_folder::scenarios(root_)}) {
            std::error_code error;
            for (const auto& entry : fs::directory_iterator(place, error)) {
                if (entry.path().extension() != ".json") continue;
                try {
                    const auto scenario = Json::parse(read_file(entry.path()));
                    for (const auto& unit : scenario.at("units"))
                        if (unit.at("ship_id").get<int64_t>() == wanted.id()) { found.push_back(utf8(entry.path().filename())); break; }
                } catch (const std::exception&) {} // Not a scenario.
            }
        }
        std::sort(found.begin(), found.end());
        return found;
    }

    // Numbers are never used twice, not even those of records that were deleted.
    int64_t next_id() const {
        const bool player = scope_ == Scope::Player;
        int64_t next = player ? FIRST_PLAYER_ID : FIRST_OWN_ID;
        const int64_t first = next, last = player ? LAST_OWN_ID : FIRST_PLAYER_ID - 1;
        const auto registry = read_registry();
        next = std::max(next, registry.value("next_id", next));
        for (const auto& entry : registry.value("allocated", Json::array())) next = std::max(next, entry.value("id", int64_t{0}) + 1);
        for (const auto& record : records_)
            for (const auto* data : {&record->data, &record->saved})
                if (data->is_object() && data->contains(record->about().id_key) && (*data)[record->about().id_key].is_number_integer())
                    if (const auto id = (*data)[record->about().id_key].get<int64_t>(); id >= first && id <= last) next = std::max(next, id + 1);
        if (next > last) throw std::runtime_error("There are no free IDs left.");
        return next;
    }

    // ---- Saving ----

    int unsaved() const { return static_cast<int>(std::count_if(records_.begin(), records_.end(), [](const auto& r) { return r->changed(); })); }

    // Saves each changed record that has no problems and returns why others were kept back.
    std::vector<std::string> save() {
        std::vector<std::string> kept;
        std::vector<Record*> ready;
        for (const auto& record : records_) if (record->changed()) ready.push_back(record.get());
        // One that names a new record waits with it.
        std::set<const Record*> held;
        for (bool again = true; again;) {
            again = false;
            for (auto* record : ready) {
                if (held.count(record)) continue;
                std::string why = record->data.is_null() || record->problems.empty() ? std::string{} : describe(record->problems.front());
                if (why.empty() && record->data.is_object())
                    each_reference(record->data, Pointer(), [&](int kind, const Json& id, const Pointer&) {
                        const auto* other = id.is_number_integer() ? find(kind, id.get<int64_t>()) : nullptr;
                        if (other && held.count(other) && other->saved.is_null()) why = "it uses " + other->name() + ", which could not be saved";
                    });
                if (why.empty()) continue;
                kept.push_back(record->name() + ": " + why);
                held.insert(record);
                again = true;
            }
        }
        // New records first and removals last, so that no file names one that is not there.
        std::stable_sort(ready.begin(), ready.end(), [](const Record* a, const Record* b) {
            const auto order = [](const Record* r) { return r->data.is_null() ? 2 : r->saved.is_null() ? 0 : 1; };
            return order(a) < order(b);
        });
        for (auto* record : ready) {
            if (held.count(record)) continue;
            try { save(*record); } catch (const std::exception& problem) { kept.push_back(record->name() + ": " + problem.what()); }
        }
        return kept;
    }

    // ---- The table ----

    // All fields of a kind: those of the schema, then those only the records have.
    std::vector<Field> fields(int kind) const {
        std::vector<Field> found;
        std::vector<const Json*> samples;
        for (const auto& record : records_) if (record->kind == kind && record->data.is_object()) samples.push_back(&record->data);
        collect(kind, schema(kind).root(), Pointer(), samples, found);
        // Name and ID first.
        std::stable_sort(found.begin(), found.end(), [&](const Field& a, const Field& b) {
            const auto order = [&](const Field& f) { const auto text = label(f.where); return text == KINDS[static_cast<size_t>(kind)].id_key ? 0 : text == "name" ? 1 : 2; };
            return order(a) < order(b);
        });
        return found;
    }

    std::string export_csv(int kind, const std::vector<const Record*>& rows) const {
        const auto columns = fields(kind);
        std::string text = "\xEF\xBB\xBF"; // Tells Excel that the file is UTF-8.
        for (size_t i = 0; i < columns.size(); ++i) text += (i ? "," : "") + csv_cell(label(columns[i].where));
        text += "\r\n";
        for (const auto* record : rows) {
            if (!record->data.is_object()) continue;
            for (size_t i = 0; i < columns.size(); ++i) text += (i ? "," : "") + csv_cell(to_text(get(record->data, columns[i].where)));
            text += "\r\n";
        }
        return text;
    }

    // Takes the rows of a CSV file as changes that are not saved yet. Columns and
    // records that the file lacks stay as they are. A row without an ID is a new record.
    ImportResult import_csv(const std::string& text) {
        try { (void)Json(text).dump(); } catch (const std::exception&) {
            throw std::runtime_error("The file is not UTF-8 text. In Excel, save it as \"CSV UTF-8 (Comma delimited)\".");
        }
        const auto rows = read_csv(text);
        if (rows.empty()) throw std::runtime_error("The file is empty.");
        ImportResult result;
        size_t id_column = 0;
        for (size_t i = 0; i < rows[0].cells.size(); ++i)
            for (size_t kind = 0; kind < KINDS.size(); ++kind)
                if (trimmed(rows[0].cells[i]) == KINDS[kind].id_key) { result.kind = static_cast<int>(kind); id_column = i; }
        if (result.kind < 0) throw std::runtime_error("The first line must name the columns, with one of ship_id, aircraft_id, weapon_id, sensor_id or facility_id.");
        const int kind = result.kind;

        const auto all = fields(kind);
        std::vector<const Field*> columns;
        for (const auto& cell : rows[0].cells) {
            const auto title = trimmed(cell);
            const auto field = std::find_if(all.begin(), all.end(), [&](const Field& f) { return label(f.where) == title; });
            columns.push_back(field == all.end() ? nullptr : &*field);
            if (field == all.end() && !title.empty()) result.problems.push_back("Column " + title + " is not a field of " + lower(KINDS[static_cast<size_t>(kind)].title) + ". It was left out.");
            else if (field != all.end() && std::count(columns.begin(), columns.end(), columns.back()) > 1) throw std::runtime_error("Column " + title + " is there twice.");
        }

        std::vector<Edit> edits;
        std::set<int64_t> seen;
        int64_t fresh = next_id();
        for (size_t r = 1; r < rows.size(); ++r) {
            const auto& row = rows[r];
            std::vector<std::string> wrong;
            const std::string id_text = id_column < row.cells.size() ? trimmed(row.cells[id_column]) : std::string{};
            Record* record = nullptr;
            int64_t id = 0;
            if (!id_text.empty()) {
                const auto number = Json::parse(id_text, nullptr, false);
                if (!number.is_number() || !json_schema::has_type(number, "integer") || number.get<double>() < 1 || number.get<double>() > static_cast<double>(LAST_OWN_ID)) wrong.push_back("the ID " + id_text + " is not a valid number");
                else {
                    id = static_cast<int64_t>(number.get<double>());
                    record = find(kind, id);
                    if (!seen.insert(id).second) wrong.push_back("the ID " + id_text + " is in the file twice. Leave it empty for a new record");
                    else if (!record && id >= FIRST_OWN_ID) wrong.push_back("there is no record " + id_text + ". Leave the ID empty for a new one");
                    else if (std::count_if(records_.begin(), records_.end(), [&](const auto& other) { return other->kind == kind && other->id() == id; }) > 1) wrong.push_back("two files have the ID " + id_text);
                }
            }
            const Json before = record ? record->data : skeleton(kind, schema(kind).root());
            Json after = before;
            std::vector<std::string> notes;
            for (size_t c = 0; c < columns.size() && wrong.empty(); ++c) {
                if (!columns[c] || c == id_column) continue;
                const auto& where = columns[c]->where;
                const std::string cell = c < row.cells.size() ? row.cells[c] : std::string{}, old = to_text(get(before, where));
                if (cell == old || (record && c >= row.cells.size())) continue;
                auto next = parse(schema(kind), columns[c]->schema, cell);
                if (!next.problem.empty()) { wrong.push_back(label(where) + " " + next.problem); continue; }
                if (!next.value) next.value = empty_value(kind, before, where);
                const auto* now = get(before, where);
                if (now ? next.value && *next.value == *now : !next.value) continue;
                set(after, schema(kind).root(), where, next.value);
                const auto shorten = [](const std::string& t) { return t.empty() ? "(empty)" : t.size() > 40 ? "(long text)" : t; };
                notes.push_back(label(where) + ": " + shorten(old) + " to " + shorten(cell));
            }
            if (wrong.empty() && !record) {
                if (id) after[KINDS[static_cast<size_t>(kind)].id_key] = id;
                else own_identity(kind, after, fresh);
                // An empty cell cannot tell null from nothing; here only null will do.
                for (const auto& problem : schema(kind).check(after))
                    if (const auto* rules = rules_at(kind, problem.where); rules && !after.contains(problem.where) && !json_schema::types(*rules).empty() && json_schema::allows(*rules, "null"))
                        set(after, schema(kind).root(), problem.where, Json(nullptr));
            }
            if (wrong.empty() && after != before) {
                // Only what this row brings; an older fault does not stop a correction elsewhere.
                std::set<std::string> known;
                if (record) for (const auto& problem : record->problems) known.insert(describe(problem));
                for (const auto& problem : problems_of(kind, after)) if (!known.count(describe(problem))) wrong.push_back(describe(problem));
            }
            const auto name = record ? record->name() : text_at(after, "/name");
            const std::string line = "Line " + std::to_string(row.line) + (name.empty() ? "" : " (" + name + ")") + ": ";
            if (!wrong.empty()) { for (const auto& what : wrong) result.problems.push_back(line + what); continue; }
            if (record && after == before) { ++result.unchanged; continue; }
            if (!record) { if (!id) ++fresh; ++result.added; result.changes.push_back("New: " + name); }
            else { ++result.changed; for (const auto& note : notes) result.changes.push_back(name + ": " + note); }
            edits.emplace_back(record ? record : blank(kind), std::move(after));
        }
        edit(std::move(edits));
        return result;
    }

    // The rules of a field, or nothing when no schema describes it.
    const Json* rules_at(int kind, const Pointer& where) const {
        std::vector<std::string> steps;
        for (Pointer at = where; !at.empty(); at.pop_back()) steps.push_back(at.back());
        const Json* rules = &schema(kind).root();
        for (auto step = steps.rbegin(); step != steps.rend(); ++step) {
            const Json& here = schema(kind).resolve(*rules);
            if (here.contains("items")) rules = &here["items"];
            else if (here.contains("properties") && here["properties"].contains(*step)) rules = &here["properties"][*step];
            else if (here.contains("additionalProperties") && here["additionalProperties"].is_object()) rules = &here["additionalProperties"];
            else return nullptr;
        }
        return &schema(kind).resolve(*rules);
    }

    // The names of a group's fields, those of the schema first.
    std::vector<std::string> keys(int kind, const Json* given, const Json* group) const {
        std::vector<std::string> names;
        if (given) {
            const Json& rules = schema(kind).resolve(*given);
            if (rules.contains("properties")) for (const auto& [key, part] : rules["properties"].items()) names.push_back(key);
            else if (rules.contains("propertyNames") && rules["propertyNames"].contains("enum")) for (const auto& key : rules["propertyNames"]["enum"]) names.push_back(key.get<std::string>());
        }
        if (group && group->is_object()) for (const auto& [key, part] : group->items()) if (std::find(names.begin(), names.end(), key) == names.end()) names.push_back(key);
        return names;
    }

    static bool is_required(const Json& schema_root, const Pointer& where) {
        const auto resolve = [&](const Json* at) { while (at->contains("$ref")) at = &schema_root.at(Pointer((*at)["$ref"].get<std::string>().substr(1))); return at; };
        std::vector<std::string> steps;
        for (Pointer at = where; !at.empty(); at.pop_back()) steps.push_back(at.back());
        const Json* rules = resolve(&schema_root);
        for (size_t i = steps.size(); i-- > 0;) {
            if (i == 0) return rules->contains("required") && std::find((*rules)["required"].begin(), (*rules)["required"].end(), steps[0]) != (*rules)["required"].end();
            if (rules->contains("items")) rules = resolve(&(*rules)["items"]);
            else if (rules->contains("properties") && (*rules)["properties"].contains(steps[i])) rules = resolve(&(*rules)["properties"][steps[i]]);
            else return false;
        }
        return false;
    }

    // A file name from the record's name, in the style of the others.
    static std::string file_name(const std::string& name) {
        std::string text;
        for (const unsigned char c : name) {
            if (std::isalnum(c) && c < 128) text += static_cast<char>(std::tolower(c));
            else if (!text.empty() && text.back() != '_') text += '_';
        }
        while (!text.empty() && text.back() == '_') text.pop_back();
        return text.substr(0, 60);
    }

private:
    struct Change { Record* record; Json before, after; };

    static void put(Json& data, const Json& schema_root, const Pointer& where, Json value) {
        if (data.contains(where)) { data.at(where) = std::move(value); return; }
        Pointer group = where;
        group.pop_back();
        if (!group.empty() && !data.contains(group)) put(data, schema_root, group, Json::object());
        auto& holder = data.at(group);
        if (holder.is_array()) holder.push_back(std::move(value));
        else holder[where.back()] = std::move(value);
    }

    void own_identity(int kind, Json& data, int64_t id) const {
        data[KINDS[static_cast<size_t>(kind)].id_key] = id;
        data["source"] = Json{{"system", OWN_SOURCE}, {"original_id", nullptr}};
    }

    Record* blank(int kind) {
        records_.push_back(std::make_unique<Record>());
        records_.back()->kind = kind;
        return records_.back().get();
    }
    Record* add(int kind, Json data) {
        auto* record = blank(kind);
        edit({{record, std::move(data)}});
        return record;
    }

    Record* replay(std::vector<std::vector<Change>>& from, std::vector<std::vector<Change>>& to, bool back) {
        if (from.empty()) return nullptr;
        auto step = std::move(from.back());
        from.pop_back();
        for (const auto& change : step) change.record->data = back ? change.before : change.after;
        recheck(step);
        auto* first = step.front().record;
        to.push_back(std::move(step));
        return first;
    }

    std::vector<Problem> problems_of(int kind, const Json& data) const {
        auto found = schema(kind).check(data);
        each_reference(data, Pointer(), [&](int other, const Json& id, const Pointer& where) {
            if (id.is_number_integer() && !find(other, id.get<int64_t>())) found.push_back({where, "names " + std::string(KINDS[static_cast<size_t>(other)].entity) + " " + std::to_string(id.get<int64_t>()) + ", which is not in the database"});
        });
        return found;
    }
    void check(Record& record) {
        record.problems.clear();
        if (!record.data.is_object()) return;
        record.problems = problems_of(record.kind, record.data);
        // A scenario names ships, aircraft and bases by one number.
        const bool platform = record.kind < 2 || record.kind == 4;
        for (const auto& other : records_)
            if (other.get() != &record && other->data.is_object() && other->id() == record.id() && (other->kind == record.kind || (platform && (other->kind < 2 || other->kind == 4))))
                record.problems.push_back({Pointer(std::string("/") + record.about().id_key), "is also the ID of " + other->name() + (other->file.empty() ? "" : " in " + utf8(other->file.filename())) + ". Make copies with Duplicate, which gives them their own"});
    }
    void check_all() { for (const auto& record : records_) check(*record); }
    void recheck(const std::vector<Change>& step) {
        // A record that comes or goes matters to others.
        if (std::any_of(step.begin(), step.end(), [](const Change& c) { return c.before.is_null() || c.after.is_null(); })) check_all();
        else for (const auto& change : step) check(*change.record);
    }

    fs::path registry_file() const { return scope_ == Scope::Game ? folder() / "id_registry.json" : player_folder::database(root_) / "next_id.json"; }
    Json read_registry() const {
        if (scope_ == Scope::Game || fs::exists(registry_file())) return Json::parse(read_file(registry_file()));
        return Json{{"next_id", FIRST_PLAYER_ID}}; // The player's own numbers: only how far they have come.
    }

    void save(Record& record) {
        if (!record.file.empty()) { // Not over somebody else's work.
            std::error_code error;
            if (!fs::exists(record.file, error) || read_file(record.file) != record.on_disk)
                throw std::runtime_error("the file was changed outside the editor. Use File > Read Again, which drops the changes made here");
        }
        const bool player = scope_ == Scope::Player;
        if (record.data.is_null()) {
            if (!record.original.is_null()) throw std::runtime_error("it comes with the game and cannot be deleted");
            if (!record.file.empty()) fs::remove(record.file);
            record.file.clear(); record.on_disk.clear();
            record.saved = nullptr;
            return;
        }
        if (player && !record.original.is_null() && record.data == record.original) { // Back to the game's version.
            if (record.own) fs::remove(record.file);
            record.own = false; record.file = record.original_file; record.on_disk = record.original_text;
            record.saved = record.data;
            return;
        }
        const auto text = write(record.data, record.on_disk);
        if (record.file.empty() || (player && !record.own)) {
            const auto id = record.id();
            auto stem = record.file.empty() ? file_name(record.name()) : utf8(record.file.stem());
            const auto place = (player ? player_folder::database(root_) : folder()) / record.about().folder;
            std::error_code error;
            fs::create_directories(place, error);
            if (stem.empty()) stem = record.about().entity;
            auto file = place / (stem + ".json");
            if (fs::exists(file)) file = place / (stem + "_" + std::to_string(id) + ".json");
            if (fs::exists(file)) throw std::runtime_error("there already is a file " + utf8(file.filename()));
            if (player && id >= FIRST_PLAYER_ID) write_file(registry_file(), write(Json{{"next_id", std::max(next_id(), id + 1)}}));
            if (!player && id >= FIRST_OWN_ID) {
                auto registry = read_registry();
                for (const auto& entry : registry.at("allocated"))
                    if (entry.at("id").get<int64_t>() == id && entry.at("path").get<std::string>() != "database/" + std::string(record.about().folder) + "/" + utf8(file.filename()))
                        throw std::runtime_error("the ID " + std::to_string(id) + " was given to another record in the meantime. Duplicate this one and delete it");
                const auto notes = text_at(record.data, "/notes");
                const auto listed = std::any_of(registry["allocated"].begin(), registry["allocated"].end(), [&](const Json& entry) { return entry.at("id").get<int64_t>() == id; });
                if (!listed) registry["allocated"].push_back({{"id", id}, {"entity_type", record.about().entity},
                    {"path", "database/" + std::string(record.about().folder) + "/" + utf8(file.filename())}, {"name", record.name()},
                    {"purpose", notes.rfind("Copied from ", 0) == 0 ? notes.substr(0, notes.find(").") + 2) : "Made with the database editor."}});
                registry["next_id"] = std::max<int64_t>(registry.value("next_id", FIRST_OWN_ID), next_id());
                write_file(registry_file(), write(registry, read_file(registry_file()))); // First: a number may be wasted, but never given out twice.
            }
            write_file(file, text);
            record.file = file;
            record.own = player;
        } else write_file(record.file, text);
        record.on_disk = text;
        record.saved = record.data;
    }

    void collect(int kind, const Json& given, const Pointer& at, const std::vector<const Json*>& samples, std::vector<Field>& found) const {
        const Json& rules = schema(kind).resolve(given);
        Json together = Json::object();
        std::vector<const Json*> groups;
        for (const auto* data : samples) if (const auto* group = get(*data, at); group && group->is_object()) {
            groups.push_back(group);
            for (const auto& [key, value] : group->items()) if (!together.contains(key)) together[key] = nullptr;
        }
        for (const auto& key : keys(kind, &given, &together)) {
            const Pointer where = at / key;
            const Json* part = rules_at(kind, where);
            const bool required = rules.contains("required") && std::find(rules["required"].begin(), rules["required"].end(), key) != rules["required"].end();
            if (part) {
                const auto types = json_schema::types(*part);
                if (std::find(types.begin(), types.end(), "object") != types.end()) { collect(kind, *part, where, samples, found); continue; }
                const bool groups_in_list = part->contains("items") && json_schema::types(schema(kind).resolve((*part)["items"])) == std::vector<std::string>{"object"};
                found.push_back({where, *part, true, groups_in_list, required});
                continue;
            }
            std::set<std::string> types;
            bool list = false, nested = false;
            for (const auto* group : groups) {
                if (!group->contains(key)) continue;
                const auto& value = (*group)[key];
                if (value.is_object()) { nested = true; continue; }
                if (value.is_array()) { types.insert("array"); list |= std::any_of(value.begin(), value.end(), [](const Json& v) { return v.is_structured(); }); }
                else types.insert(value.is_string() ? "string" : value.is_boolean() ? "boolean" : value.is_number() ? "number" : "null");
            }
            if (types.size() > (types.count("null") ? 1u : 0u)) {
                types.insert("null");
                if (nested) types.insert("object");
                found.push_back({where, Json{{"type", types}}, false, list, false});
            }
            if (nested) collect(kind, Json::object(), where, samples, found);
        }
    }

    fs::path root_;
    Scope scope_;
    std::array<json_schema::Schema, KINDS.size()> schemas_;
    std::vector<std::unique_ptr<Record>> records_;
    std::vector<std::vector<Change>> undo_, redo_;
};

} // namespace database
