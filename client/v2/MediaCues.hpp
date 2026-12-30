#pragma once

// GR-077. Which sound goes with what a side sees, and which picture goes with a contact.
// Only what the player has already been sent is used. No Qt, so that it can be tested.
#include "protocol.hpp"
#include <algorithm>
#include <array>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace media {
namespace fs = std::filesystem;

enum class Cue : uint8_t { GunLight, GunMedium, GunHeavy, ShellSplash, ShellHit, Explosion, Sinking, MissileLaunch,
                           Ciws, LaunchStandard, LaunchHarpoon, LaunchTomahawk };
inline constexpr size_t CUES = 12;
inline const char* cue_name(Cue cue) { // The file is this name with .wav.
    constexpr const char* names[CUES]{"gun_light", "gun_medium", "gun_heavy", "shell_splash", "shell_hit", "explosion", "sinking", "missile_launch",
        "ciws", "launch_standard", "launch_harpoon", "launch_tomahawk"};
    return names[static_cast<size_t>(cue)];
}

inline Cue gun_cue(const MapEffect& e) { return e.size >= 2 ? Cue::GunHeavy : e.size == 1 ? Cue::GunMedium : Cue::GunLight; }
inline Cue fall_cue(const MapEffect& e) { return e.hit ? Cue::ShellHit : Cue::ShellSplash; }

// Which launch sound a weapon makes, by the name in the database.
inline Cue launch_cue(const std::string& weapon) {
    const auto has = [&](const char* word) { return weapon.find(word) != std::string::npos; };
    if (has("Tomahawk") || has("BGM-109")) return Cue::LaunchTomahawk;
    if (has("Harpoon")) return Cue::LaunchHarpoon;
    if (has("RIM-66") || has("RIM-67") || has("RIM-156") || has("RIM-174")) return Cue::LaunchStandard;
    return Cue::MissileLaunch;
}

// A close-in gun that shot a missile down, a critical hit or a loss, from a message "[T+...] DAMAGE: [SIDE] name: what".
inline std::optional<Cue> event_cue(const std::string& event) {
    std::string body = event;
    if (body.rfind("[T+", 0) == 0) {
        const auto end = body.find("] ");
        if (end == std::string::npos) return std::nullopt;
        body.erase(0, end + 2);
    }
    // Only a kill is told to the side, not every burst. Other guns have no sound of their own here.
    if (body.rfind("POINT DEFENSE: ", 0) == 0)
        for (const char* gun : {"CIWS", "Phalanx", "AK-630", "Goalkeeper"})
            if (body.find(gun) != std::string::npos) return Cue::Ciws;
    if (body.rfind("IMPACT: ", 0) == 0 && body.find("SUNK") != std::string::npos) return Cue::Sinking;
    if (body.rfind("DAMAGE: ", 0) == 0 && body.find("ran aground") == std::string::npos) return Cue::Explosion;
    return std::nullopt;
}

// Major damage without a critical hit: a quarter of the hull gone between two pictures.
class HullWatch {
public:
    bool update(const SnapshotPacket& snapshot) {
        bool major = false;
        std::map<uint64_t, int> now;
        for (size_t i = 0; i < snapshot.track_count; ++i) {
            const auto& t = snapshot.tracks[i];
            if (t.solution != ContactSolution::Exact || t.is_missile || t.max_dp <= 0) continue;
            const auto before = hull_.find(t.id);
            if (before != hull_.end() && (before->second - t.dp) * 4 >= t.max_dp) major = true;
            now[t.id] = t.dp;
        }
        hull_ = std::move(now);
        return major;
    }
    void clear() { hull_.clear(); }
private:
    std::map<uint64_t, int> hull_;
};

// A missile of the side's own that was not there before. Torpedoes run under water
// and make no such noise. Weapons already in flight when the player joins are not news.
class LaunchWatch {
public:
    // One sound for each kind of weapon that has just left.
    std::set<Cue> update(const SnapshotPacket& snapshot) {
        std::set<uint64_t> now;
        std::set<Cue> launched;
        for (size_t i = 0; i < snapshot.track_count; ++i) {
            const auto& t = snapshot.tracks[i];
            if (t.solution != ContactSolution::Exact || !t.is_missile || t.platform_domain == PlatformDomain::Subsurface) continue;
            if (primed_ && !flying_.contains(t.id))
                launched.insert(launch_cue(std::string(t.label, std::find(t.label, t.label + sizeof(t.label), '\0'))));
            now.insert(t.id);
        }
        flying_ = std::move(now);
        primed_ = true;
        return launched;
    }
    void clear() { flying_.clear(); primed_ = false; }
private:
    std::set<uint64_t> flying_;
    bool primed_ = false;
};

// Letters and digits only, so that "Kongo", "kongo" and "KONGO.jpg" are the same.
inline std::string plain(const std::string& text) {
    std::string out;
    for (const unsigned char c : text)
        if (c >= 0x80 || std::isalnum(c)) out += static_cast<char>(c < 0x80 ? std::tolower(c) : c);
    return out;
}
inline std::string utf8(const fs::path& path) {
    const auto text = path.u8string();
    return std::string(text.begin(), text.end());
}

inline fs::path from_utf8(const std::string& text) { return fs::path(std::u8string(text.begin(), text.end())); }
inline bool is_picture(const fs::path& file) {
    const auto extension = plain(utf8(file.extension()));
    return extension == "jpg" || extension == "jpeg" || extension == "png" || extension == "webp";
}
inline std::string trimmed(std::string text) {
    while (!text.empty() && (text.back() == '\r' || text.back() == ' ')) text.pop_back();
    return text;
}

struct Entry {
    fs::path picture, description;
    bool game = false; // Comes with the game, not from the player's folder.
};

// Pictures and descriptions: the player's, and for what those leave out the game's own
// (database/images). Each from one folder and the folders in it.
// A file is found by its name: kind and database number (Ship_123, Weapon_10), or
// the class name. index.csv ("number, kind and number, or class,file") overrides that:
// a name in this folder, or the path of a file anywhere on this computer.
class PictureLibrary {
public:
    void load(const fs::path& player, const fs::path& game = {}) {
        layers_[0] = read(player);
        layers_[1] = game.empty() ? Layer{} : read(game);
    }
    size_t size() const { return layers_[0].files.size() + layers_[1].files.size(); }

    // catalog_id is zero for a contact that is not identified: it gets nothing.
    std::optional<Entry> find(uint32_t catalog_id, PlatformDomain domain, const std::string& class_name, bool weapon = false) const {
        if (!catalog_id) return std::nullopt;
        for (const auto& layer : layers_)
            if (auto entry = layer.find(catalog_id, plain(kind_name(domain, weapon)), plain(class_name))) {
                entry->game = &layer == &layers_[1];
                return entry;
            }
        return std::nullopt;
    }
    static const char* kind_name(PlatformDomain domain, bool weapon) {
        return weapon ? "Weapon" : domain == PlatformDomain::Air ? "Aircraft" : domain == PlatformDomain::Subsurface ? "Submarine"
            : domain == PlatformDomain::Land ? "Facility" : "Ship";
    }
    // Whether index.csv names a picture for this record.
    static bool linked(const fs::path& folder, const std::string& kind, uint32_t id) {
        std::ifstream index(folder / "index.csv", std::ios::binary);
        for (std::string line; std::getline(index, line);) if (names(line, kind, id)) return true;
        return false;
    }
    // Writes the record's line in index.csv, or with an empty path takes it out. The other
    // lines stay as they are. Returns what went wrong.
    static std::string link(const fs::path& folder, const std::string& kind, uint32_t id, const fs::path& picture) {
        std::error_code error;
        fs::create_directories(folder, error);
        const auto place = folder / "index.csv";
        std::string text;
        {
            std::ifstream index(place, std::ios::binary);
            if (!index && fs::exists(place, error)) return "index.csv cannot be read.";
            for (std::string line; std::getline(index, line);) if (!names(line, kind, id)) text += line + "\n";
        }
        if (!picture.empty()) {
            // A file in the folder by its name in it, so that the folder can be copied.
            const auto inside = fs::weakly_canonical(picture, error).lexically_relative(fs::weakly_canonical(folder, error));
            const auto& path = inside.empty() || inside.is_absolute() || *inside.begin() == ".." ? picture : inside;
            const auto name = path.generic_u8string();
            text += kind + "_" + std::to_string(id) + "," + std::string(name.begin(), name.end()) + "\n";
        }
        auto draft = place;
        draft += ".new";
        {
            std::ofstream out(draft, std::ios::binary | std::ios::trunc);
            out << text;
            out.close();
            if (!out) { fs::remove(draft, error); return "index.csv cannot be written."; }
        }
        fs::rename(draft, place, error);
        if (!error) return {};
        const auto why = error.message();
        fs::remove(draft, error);
        return "index.csv cannot be written: " + why;
    }
private:
    // A line for this record. A bare number counts only for Harpoon-MP numbers: smaller
    // ones may mean a ship and a weapon at once.
    static bool names(const std::string& line, const std::string& kind, uint32_t id) {
        const auto key = plain(line.substr(0, line.find(',')));
        return key == plain(kind) + std::to_string(id) || (id >= 999000000 && key == std::to_string(id));
    }
    struct Layer {
        std::map<std::string, Entry> files, index;
        std::optional<Entry> find(uint32_t catalog_id, const std::string& kind, const std::string& class_name) const {
            const auto id = std::to_string(catalog_id);
            for (const auto& key : {kind + id, id, class_name})
                if (const auto named = index.find(key); named != index.end()) return named->second;
            for (const auto& key : {kind + id, class_name})
                if (const auto file = files.find(key); !key.empty() && file != files.end()) return file->second;
            return std::nullopt;
        }
    };
    static Layer read(const fs::path& folder) {
        Layer layer;
        std::error_code error;
        for (fs::recursive_directory_iterator it(folder, error), end; !error && it != end; it.increment(error)) {
            // CMO's other database: its numbers mean other things.
            if (it->is_directory(error) && plain(utf8(it->path().filename())) == "cwdb") { it.disable_recursion_pending(); continue; }
            if (!it->is_regular_file(error)) continue;
            const auto& file = it->path();
            const auto extension = plain(utf8(file.extension()));
            const bool picture = is_picture(file);
            if (!picture && extension != "txt") continue;
            auto& entry = layer.files[plain(utf8(file.stem()))];
            (picture ? entry.picture : entry.description) = file;
        }
        std::ifstream index(folder / "index.csv");
        for (std::string line; std::getline(index, line);) {
            const auto comma = line.find(',');
            if (comma == std::string::npos) continue;
            const auto key = plain(line.substr(0, comma));
            const auto wanted = from_utf8(trimmed(line.substr(comma + 1)));
            if (key.empty() || wanted.empty()) continue;
            const auto path = folder / wanted; // An absolute path stays as it is.
            if (is_picture(path) && fs::is_regular_file(path, error)) {
                auto text = path;
                text.replace_extension(".txt");
                layer.index[key] = {path, fs::is_regular_file(text, error) ? text : fs::path{}};
            } else if (const auto file = layer.files.find(plain(utf8(wanted.stem()))); file != layer.files.end()) layer.index[key] = file->second;
        }
        return layer;
    }
    std::array<Layer, 2> layers_;
};

} // namespace media
