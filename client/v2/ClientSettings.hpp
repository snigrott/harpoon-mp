#pragma once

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
