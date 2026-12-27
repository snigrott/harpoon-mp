// harpoon_database: the database editor as a program of its own. With a command it
// works without a window, for scripts and bulk updates.
#include "DatabaseEditor.hpp"
#include "database_maintenance.hpp"
#include "ClientSettings.hpp"
#include "Theme.hpp"

#include <QApplication>
#include <QDir>
#include <QMessageBox>
#include <cstdio>
#include <cstring>

namespace fs = std::filesystem;

namespace {
constexpr const char* HELP =
    "harpoon_database [--data-root=FOLDER] [--game-files] [command]\n"
    "  (no command)             open the editor\n"
    "  check                    check every record against its schema\n"
    "  export KIND FILE.csv     KIND: ships, aircraft, weapons, sensors, facilities\n"
    "  export all FOLDER        one CSV file for each kind\n"
    "  import FILE.csv...       take the changes of CSV files; writes nothing if any line has a problem\n"
    "  import --dry-run FILE... only say what would change\n"
    "  recalculate              the derived ranges of radars\n"
    "Changes are saved in player/database. With --game-files they change the records that\n"
    "come with the game instead, for those who maintain it.\n";

fs::path path_of(const std::string& text) { return fs::path(std::u8string(text.begin(), text.end())); }

bool holds_database(const fs::path& folder) { std::error_code error; return fs::is_directory(folder / "database" / "schemas", error); }
fs::path find_root(const char* program) {
    std::error_code error;
    const auto beside = fs::absolute(path_of(program), error).parent_path();
    for (const auto& folder : {fs::current_path(error), beside, beside.parent_path(), path_of(HARPOON_SOURCE_DIR)}) if (holds_database(folder)) return folder;
    return {};
}

int check(const database::Catalog& catalog) {
    int bad = 0, all = 0;
    for (const auto& record : catalog.records()) {
        ++all;
        if (record->broken.empty() && record->problems.empty()) continue;
        ++bad;
        std::printf("%s (%s)\n", database::utf8(record->file.lexically_relative(catalog.root())).c_str(), record->name().c_str());
        if (!record->broken.empty()) std::printf("  cannot be read: %s\n", record->broken.c_str());
        for (const auto& problem : record->problems) std::printf("  %s\n", database::describe(problem).c_str());
    }
    std::printf("%d records, %d with problems\n", all, bad);
    return bad ? 1 : 0;
}

int export_csv(const database::Catalog& catalog, const std::string& kind, const fs::path& to) {
    bool found = false;
    for (size_t k = 0; k < database::KINDS.size(); ++k) {
        if (kind != "all" && kind != database::KINDS[k].folder) continue;
        found = true;
        std::vector<const database::Record*> rows;
        for (const auto& record : catalog.records()) if (record->kind == static_cast<int>(k) && record->data.is_object()) rows.push_back(record.get());
        if (kind == "all") fs::create_directories(to);
        const auto file = kind == "all" ? to / (std::string(database::KINDS[k].folder) + ".csv") : to;
        database::write_file(file, catalog.export_csv(static_cast<int>(k), rows));
        std::printf("%s: %d records\n", database::utf8(file).c_str(), static_cast<int>(rows.size()));
    }
    if (!found) { std::fputs(HELP, stderr); return 2; }
    return 0;
}

int import_csv(database::Catalog& catalog, const std::vector<std::string>& files, bool dry) {
    size_t problems = 0;
    for (const auto& file : files) {
        const auto result = catalog.import_csv(database::read_file(path_of(file)));
        for (const auto& line : result.changes) std::printf("%s\n", line.c_str());
        for (const auto& line : result.problems) std::printf("PROBLEM %s\n", line.c_str());
        std::printf("%s: %d changed, %d new, %d unchanged, %d problems\n", file.c_str(), result.changed, result.added, result.unchanged, static_cast<int>(result.problems.size()));
        problems += result.problems.size();
    }
    if (problems) { std::printf("Nothing was written.\n"); return 1; }
    if (dry) return 0;
    const auto kept = catalog.save();
    for (const auto& line : kept) std::printf("NOT SAVED %s\n", line.c_str());
    return kept.empty() ? 0 : 1;
}
}

int main(int argc, char** argv) {
    fs::path root;
    bool dry = false;
    auto scope = database::Scope::Player;
    std::vector<std::string> words;
    for (int i = 1; i < argc; ++i) {
        const std::string word = argv[i];
        if (word.rfind("--data-root=", 0) == 0) root = path_of(word.substr(12));
        else if (word == "--dry-run") dry = true;
        else if (word == "--game-files") scope = database::Scope::Game;
        else if (word == "--help" || word == "-h") { std::fputs(HELP, stdout); return 0; }
        else words.push_back(word);
    }
    if (root.empty()) root = find_root(argv[0]);
    if (!root.empty()) { std::error_code error; root = fs::absolute(root, error); player_folder::gather(root); }
    if (!words.empty()) try {
        if (root.empty() || !holds_database(root)) throw std::runtime_error("The database folder was not found. Use --data-root=FOLDER.");
        if (words[0] == "recalculate" && words.size() == 1) {
            const auto sensors = (scope == database::Scope::Game ? root / "database" : player_folder::database(root)) / "sensors";
            const auto result = database_maintenance::recalculate_derived_radar_data(sensors);
            std::printf("%d radars recalculated\n", result.updated);
            return 0;
        }
        database::Catalog catalog(root, scope);
        if (words[0] == "check" && words.size() == 1) return check(catalog);
        if (words[0] == "export" && words.size() == 3) return export_csv(catalog, words[1], path_of(words[2]));
        if (words[0] == "import" && words.size() > 1) return import_csv(catalog, {words.begin() + 1, words.end()}, dry);
        std::fputs(HELP, stderr);
        return 2;
    } catch (const std::exception& problem) { std::fprintf(stderr, "%s\n", problem.what()); return 1; }

    if (!root.empty()) { std::error_code error; fs::current_path(root, error); } // The settings are looked for here.
    QApplication app(argc, argv);
    QApplication::setApplicationName("Harpoon MP");
    theme::apply(app, theme::find(ClientSettings().value("theme").toString()));
    try {
        if (root.empty() || !holds_database(root)) throw std::runtime_error("The database folder was not found. Start the editor from the game's folder.");
        DatabaseEditor window(root, nullptr, scope);
        window.show();
        return app.exec();
    } catch (const std::exception& problem) {
        QMessageBox::critical(nullptr, "Database Editor", QString::fromUtf8(problem.what()));
        return 1;
    }
}
