#pragma once
#include <array>
#include <cmath>
#include <cstdio>
#include <string>

// The lines of latitude and longitude on the map, without Qt. Everything is in minutes of arc.
namespace graticule {

inline constexpr int OFF = -1, AUTOMATIC = 0;
inline constexpr std::array<int, 9> STEPS{1800, 600, 300, 120, 60, 30, 15, 10, 5};
inline constexpr double AUTOMATIC_PX = 150.0; // At least this far apart when the player leaves it to us.
inline constexpr double CROWDED_PX = 28.0;    // Closer than this a chosen grid gets coarser, too.
inline constexpr double TICK_PX = 7.0;

inline bool valid(int choice) {
    if (choice == OFF || choice == AUTOMATIC) return true;
    for (const int step : STEPS) if (step == choice) return true;
    return false;
}

// The step to draw; `px_per_minute` is how long a minute is on the screen. Zero: no lines.
inline int step(int choice, double px_per_minute) {
    if (choice == OFF || !(px_per_minute > 0.0)) return 0;
    const double least = choice == AUTOMATIC ? AUTOMATIC_PX : CROWDED_PX;
    int found = 3600; // One size more, for the whole world.
    for (const int candidate : STEPS)
        if (candidate * px_per_minute >= least && (choice == AUTOMATIC || candidate >= choice)) found = candidate;
    return found;
}

// Marks between the lines, as on a chart, every so many minutes. Zero when there is no room.
inline int ticks(int step, double px_per_minute) {
    for (const int candidate : {1, 5, 10, 30, 60, 300, 600})
        if (candidate < step && step % candidate == 0 && candidate * px_per_minute >= TICK_PX) return candidate;
    return 0;
}

// "61°N", "61°30'N"; `positive` and `negative` are the letters of the two halves.
inline std::string label(int minutes, char positive, char negative) {
    const int size = std::abs(minutes);
    char text[24];
    if (size % 60) std::snprintf(text, sizeof(text), "%d°%02d'", size / 60, size % 60);
    else std::snprintf(text, sizeof(text), "%d°", size / 60);
    std::string result = text;
    if (minutes) result += minutes > 0 ? positive : negative;
    return result;
}
inline std::string latitude(int minutes) { return label(minutes, 'N', 'S'); }
inline std::string longitude(int minutes) {
    int wrapped = (minutes + 180 * 60) % (360 * 60);
    if (wrapped < 0) wrapped += 360 * 60;
    wrapped -= 180 * 60;
    return wrapped == -180 * 60 ? "180°" : label(wrapped, 'E', 'W');
}

inline std::string name(int choice) {
    if (choice == OFF) return "Off";
    if (choice == AUTOMATIC) return "Automatic";
    return choice >= 60 ? std::to_string(choice / 60) + (choice == 60 ? " Degree" : " Degrees") : std::to_string(choice) + " Minutes";
}

} // namespace graticule
