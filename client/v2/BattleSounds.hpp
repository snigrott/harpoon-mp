#pragma once

// GR-074. Plays the cues. Without Qt Multimedia the game builds and runs silently.
#include "ClientSettings.hpp"
#include "MediaCues.hpp"
#include <QObject>
#ifdef HARPOON_HAS_SOUND
#include <QElapsedTimer>
#include <QSoundEffect>
#include <QTimer>
#include <QUrl>
#include <array>
#endif

class BattleSounds {
public:
    explicit BattleSounds(QObject* owner) {
#ifdef HARPOON_HAS_SOUND
        owner_ = owner;
        clock_.start();
        const auto root = client_root();
        for (size_t i = 0; i < media::CUES; ++i) {
            const auto name = std::string(media::cue_name(static_cast<media::Cue>(i))) + ".wav";
            // The player's own recording wins.
            auto file = player_folder::of(root) / "sounds" / name;
            std::error_code error;
            if (!std::filesystem::is_regular_file(file, error)) file = root / "assets" / "sounds" / name;
            effects_[i] = new QSoundEffect(owner);
            const auto text = file.generic_u16string();
            effects_[i]->setSource(QUrl::fromLocalFile(QString::fromStdU16String(text)));
            effects_[i]->setVolume(0.7);
        }
#else
        (void)owner;
#endif
    }
    static constexpr bool available() {
#ifdef HARPOON_HAS_SOUND
        return true;
#else
        return false;
#endif
    }
    bool enabled = true;

    // The same sound is not started again within a moment: many guns, or fast time, would be noise.
    void play(media::Cue cue, int delay_ms = 0) {
#ifdef HARPOON_HAS_SOUND
        if (!enabled) return;
        const auto i = static_cast<size_t>(cue);
        const qint64 due = clock_.elapsed() + delay_ms;
        if (last_[i] && due - last_[i] < 300) return;
        last_[i] = due;
        QTimer::singleShot(delay_ms, owner_, [this, i] { if (enabled) effects_[i]->play(); });
#else
        (void)cue; (void)delay_ms;
#endif
    }
private:
#ifdef HARPOON_HAS_SOUND
    QObject* owner_{};
    QElapsedTimer clock_;
    std::array<QSoundEffect*, media::CUES> effects_{};
    std::array<qint64, media::CUES> last_{};
#endif
};
