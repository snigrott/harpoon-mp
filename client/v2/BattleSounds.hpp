#pragma once

// GR-077. Which file each cue plays, and not too often.
#include "AudioPlayer.hpp"
#include "ClientSettings.hpp"
#include "MediaCues.hpp"
#include <QElapsedTimer>
#include <QObject>
#include <QTimer>
#include <array>

class BattleSounds {
public:
    explicit BattleSounds(QObject* owner) : owner_(owner) {
        clock_.start();
        const auto root = client_root();
        for (size_t i = 0; i < media::CUES; ++i) {
            const std::string name = media::cue_name(static_cast<media::Cue>(i));
            // The player's own recording wins.
            for (const auto& folder : {player_folder::of(root) / "sounds", root / "assets" / "sounds"}) {
                for (const char* extension : {".wav", ".mp3", ".flac"}) {
                    std::error_code error;
                    const auto file = folder / (name + extension);
                    if (files_[i].empty() && std::filesystem::is_regular_file(file, error)) files_[i] = media::utf8(file);
                }
            }
        }
    }
    bool available() const { return player_.ready(); }
    bool enabled = true;

    // The same sound is not started again within a moment: many guns, or fast time, would be noise.
    void play(media::Cue cue, int delay_ms = 0) {
        if (!enabled || !available()) return;
        const auto i = static_cast<size_t>(cue);
        const qint64 due = clock_.elapsed() + delay_ms;
        if (files_[i].empty() || (last_[i] && due - last_[i] < 300)) return;
        last_[i] = due;
        QTimer::singleShot(delay_ms, owner_, [this, i] { if (enabled) player_.play(files_[i]); });
    }
private:
    QObject* owner_;
    AudioPlayer player_;
    QElapsedTimer clock_;
    std::array<std::string, media::CUES> files_{};
    std::array<qint64, media::CUES> last_{};
};
