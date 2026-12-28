#define MA_NO_ENCODING
#define MA_NO_GENERATION
#define MINIAUDIO_IMPLEMENTATION
#include "miniaudio.h"
#include "AudioPlayer.hpp"

// On Windows the programs run with UTF-8 paths (harpoon_windows_executable).
struct AudioPlayer::Engine { ma_engine engine; };

AudioPlayer::AudioPlayer() {
    auto engine = std::make_unique<Engine>();
    if (ma_engine_init(nullptr, &engine->engine) != MA_SUCCESS) return;
    ma_engine_set_volume(&engine->engine, 0.7f);
    engine_ = std::move(engine);
}
AudioPlayer::~AudioPlayer() {
    if (engine_) ma_engine_uninit(&engine_->engine);
}
bool AudioPlayer::ready() const { return engine_ != nullptr; }
void AudioPlayer::play(const std::string& file) {
    if (engine_) ma_engine_play_sound(&engine_->engine, file.c_str(), nullptr);
}
bool AudioPlayer::readable(const std::string& file) {
    ma_decoder decoder;
    if (ma_decoder_init_file(file.c_str(), nullptr, &decoder) != MA_SUCCESS) return false;
    float frame[8]{};
    ma_uint64 read = 0;
    const bool ok = decoder.outputChannels <= 2 && ma_decoder_read_pcm_frames(&decoder, frame, 1, &read) == MA_SUCCESS && read == 1;
    ma_decoder_uninit(&decoder);
    return ok;
}
