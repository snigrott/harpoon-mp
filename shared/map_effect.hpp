#pragma once

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <deque>
#include <map>
#include <optional>
#include <string>
#include <tuple>
#include <vector>

// GR-073: short-lived things a side sees happen, for the map: nobody can give an order about
// them and they are no contacts. A lost packet only means that one is not drawn.
enum class MapEffectKind : uint8_t { Gunfire = 1 };

#pragma pack(push, 1)
struct MapEffect {
    uint64_t sequence = 0; // Of the side that sees it.
    double time_sec = 0.0;
    MapEffectKind kind = MapEffectKind::Gunfire;
    uint8_t from_known = 0; // Otherwise only the fall of shot is seen.
    uint8_t hit = 0;
    uint8_t size = 0;       // 0 below 75 mm, 1 below 200 mm, 2 for heavier guns.
    float from_x_nm = 0.0f, from_y_nm = 0.0f, to_x_nm = 0.0f, to_y_nm = 0.0f;
};
#pragma pack(pop)

namespace map_effect {

inline constexpr size_t KEPT = 256;       // For each side.
inline constexpr size_t PER_PACKET = 24;

inline uint8_t size_of_gun(double caliber_mm) { return caliber_mm >= 200.0 ? 2 : caliber_mm >= 75.0 ? 1 : 0; }

// What one side has seen lately.
class Queue {
public:
    void add(MapEffect effect) {
        effect.sequence = ++last_;
        effects_.push_back(effect);
        if (effects_.size() > KEPT) effects_.pop_front();
    }
    std::vector<MapEffect> since(uint64_t sequence) const {
        std::vector<MapEffect> fresh;
        for (const auto& e : effects_) if (e.sequence > sequence) fresh.push_back(e);
        return fresh;
    }
    uint64_t last() const { return last_; }
private:
    std::deque<MapEffect> effects_;
    uint64_t last_ = 0;
};

// The player's log: one line when a ship opens fire, then one a minute while it goes on.
class FireLog {
public:
    static constexpr double REPORT_SEC = 60.0;
    static constexpr double OVER_SEC = 180.0; // After this long without a salvo, the next one opens fire again.
    struct Report { uint32_t shooter, target; int salvos, hits; };

    // True when the ship opens fire on this target.
    bool salvo(uint32_t shooter, uint32_t target, bool hit, double now_sec) {
        const auto [entry, opens] = firing_.try_emplace({shooter, target}, Tally{now_sec, now_sec, 0, 0});
        auto& tally = entry->second;
        const bool again = now_sec - tally.last_sec > OVER_SEC;
        if (again) tally = {now_sec, now_sec, 0, 0};
        tally.last_sec = now_sec;
        ++tally.salvos; tally.hits += hit;
        return opens || again;
    }
    std::vector<Report> due(double now_sec) {
        std::vector<Report> reports;
        for (auto it = firing_.begin(); it != firing_.end();) {
            auto& tally = it->second;
            if (now_sec - tally.reported_sec >= REPORT_SEC) {
                if (tally.salvos > 0) reports.push_back({it->first.first, it->first.second, tally.salvos, tally.hits});
                tally.salvos = tally.hits = 0;
                tally.reported_sec = now_sec;
            }
            it = now_sec - tally.last_sec > OVER_SEC ? firing_.erase(it) : std::next(it);
        }
        return reports;
    }
    void clear() { firing_.clear(); }
private:
    struct Tally { double reported_sec, last_sec; int salvos, hits; };
    std::map<std::pair<uint32_t, uint32_t>, Tally> firing_;
};

} // namespace map_effect
