// GR-074: every cue has a supplied sound that miniaudio can read.
#include "AudioPlayer.hpp"
#include "MediaCues.hpp"
#include <cstdio>

int main() {
    for (size_t i = 0; i < media::CUES; ++i) {
        const std::string file = std::string(HARPOON_SOURCE_DIR "/assets/sounds/") + media::cue_name(static_cast<media::Cue>(i)) + ".wav";
        if (!AudioPlayer::readable(file)) { std::fprintf(stderr, "cannot read %s\n", file.c_str()); return 1; }
    }
    return AudioPlayer::readable("no such file.wav") ? 1 : 0;
}
