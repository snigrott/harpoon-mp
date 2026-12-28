#pragma once

// GR-077. Plays sound files with miniaudio. Without a sound device it stays silent.
#include <memory>
#include <string>

class AudioPlayer {
public:
    AudioPlayer();
    ~AudioPlayer();
    AudioPlayer(const AudioPlayer&) = delete;
    AudioPlayer& operator=(const AudioPlayer&) = delete;
    bool ready() const; // There is a device to play on.
    // Returns at once; sounds play over each other. The path is UTF-8.
    void play(const std::string& file);
    // True when the file can be read as sound. Needs no device.
    static bool readable(const std::string& file);
private:
    struct Engine;
    std::unique_ptr<Engine> engine_;
};
