#pragma once

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

// Everything a player makes or chooses is in one folder, player/ in the game's
// folder: own scenarios, database records, doctrines, settings and saved games.
// Git ignores it and updates leave it alone; copying it takes everything along.
namespace player_folder {
namespace fs = std::filesystem;

// Another place for it. The tests use one, so that what a player made cannot fail them.
inline fs::path& elsewhere() {
    static fs::path place = [] { const char* text = std::getenv("HARPOON_PLAYER_FOLDER"); return text ? fs::path(text) : fs::path(); }();
    return place;
}
inline fs::path of(const fs::path& root) { return elsewhere().empty() ? root / "player" : elsewhere(); }
inline fs::path scenarios(const fs::path& root) { return of(root) / "scenarios"; }
inline fs::path database(const fs::path& root) { return of(root) / "database"; }
inline fs::path games(const fs::path& root) { return of(root) / "games"; }
inline fs::path doctrines(const fs::path& root) { return of(root) / "doctrines.json"; }
inline fs::path settings(const fs::path& root) { return of(root) / "settings.ini"; }

// Moves one file and never over another one.
inline bool move_in(const fs::path& from, fs::path to) {
    std::error_code error;
    if (!fs::is_regular_file(from, error)) return false;
    fs::create_directories(to.parent_path(), error);
    const auto stem = to.stem();
    for (int copy = 2; fs::exists(to, error); ++copy) { auto name = stem; name += "_" + std::to_string(copy); name += to.extension(); to.replace_filename(name); }
    fs::rename(from, to, error);
    return !error;
}

// Brings in what earlier versions kept in other places. Returns how many files.
inline int gather(const fs::path& root) {
    int moved = 0;
    const auto all = [&](const fs::path& from, const fs::path& to) {
        std::error_code error;
        std::vector<fs::path> files;
        for (const auto& entry : fs::directory_iterator(from, error)) files.push_back(entry.path());
        std::sort(files.begin(), files.end());
        for (const auto& file : files) moved += move_in(file, to / file.filename());
        fs::remove(from, error); // Only when nothing is left in it.
    };
    all(root / "scenarios" / "user", scenarios(root));
    all(root / "games", games(root));
    moved += move_in(root / "config" / "doctrines_user.json", doctrines(root));
    moved += move_in(root / "config" / "mail.ini", of(root) / "mail.ini");
    return moved;
}

} // namespace player_folder
