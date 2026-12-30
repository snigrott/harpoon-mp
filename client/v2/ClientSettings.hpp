#pragma once

#include "network_settings.hpp"
#include "player_folder.hpp"
#include <QDir>
#include <QFileInfo>
#include <QSettings>
#include <QString>

// The game's folder: the current one, or the source folder when started from elsewhere.
inline std::filesystem::path client_root() {
    std::error_code error;
    const auto here = std::filesystem::current_path(error);
    if (!error && std::filesystem::is_directory(here / "database", error) && std::filesystem::is_directory(here / "scenarios", error)) return here;
#ifdef HARPOON_SOURCE_DIR
    const std::string source = HARPOON_SOURCE_DIR;
    return std::filesystem::path(std::u8string(source.begin(), source.end()));
#else
    return here;
#endif
}

// What the player chose, in player/settings.ini.
class ClientSettings : public QSettings {
public:
    ClientSettings() : QSettings(file(), QSettings::IniFormat) {}

private:
    static QString file() {
        static const QString path = [] {
            const auto text = player_folder::settings(client_root()).generic_u16string();
            const QString place = QString::fromStdU16String(text);
            if (!QFileInfo::exists(place)) {
                QDir().mkpath(QFileInfo(place).absolutePath());
                // Versions before 2.5's player folder used the registry or a file in the home folder.
                if (player_folder::elsewhere().empty()) {
                    QSettings before("Harpoon MP", "Client"), now(place, QSettings::IniFormat);
                    before.setFallbacksEnabled(false);
                    for (const auto& key : before.allKeys()) now.setValue(key, before.value(key));
                }
            }
            return place;
        }();
        return path;
    }
};

// GR-101: config/network.json with the player's own changes. Without the game's files the
// usual port still lets a player join. problem: what is wrong with the player's file.
inline NetworkSettings network_settings(std::string* problem = nullptr) {
    const auto root = client_root();
    // Version 2.6 kept these three in settings.ini at first.
    if (ClientSettings before; before.contains("start/host") || before.contains("player/name") || before.contains("start/others")) {
        std::error_code error;
        nlohmann::json moved = nlohmann::json::object();
        if (!std::filesystem::exists(NetworkSettings::own_file(root), error)) {
            if (before.contains("start/host")) moved["join_address"] = before.value("start/host").toString().toStdString();
            if (before.contains("player/name")) moved["player_name"] = before.value("player/name").toString().toStdString();
            if (before.contains("start/others")) moved["open_to_others"] = before.value("start/others").toBool();
        }
        if (moved.empty() || NetworkSettings::save(root, moved))
            for (const char* key : {"start/host", "player/name", "start/others"}) before.remove(key);
    }
    std::string wrong;
    NetworkSettings settings;
    try { settings = NetworkSettings::load(root, wrong); }
    catch (const std::exception& e) { wrong = "config/network.json cannot be used: " + std::string(e.what()); settings.port = NetworkSettings::USUAL_PORT; }
    if (problem) *problem = wrong;
    return settings;
}
