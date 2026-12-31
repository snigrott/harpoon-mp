#pragma once
// GR-114 (Harpoon V 10.1): what is in each torpedo tube of a submarine, and what its crew is loading. Knows weapons only by
// their catalogue numbers.
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace game_torpedo_tubes {

inline constexpr double RELOAD_SEC = 180.0, CHANGE_SEC = 540.0;
inline constexpr size_t MOST = 10; // As many as a picture shows.

struct Tube {
    std::vector<int> fits; // The first one is preferred when there is nothing else to go by.
    int loaded = 0;        // Zero: empty.
    int next = 0;          // What goes in, waiting or being loaded. Zero: nothing.
    double done_sec = -1.0; // When next is in. Negative: it waits for the crew.
    bool changing = false;  // Something has to come out first.
};
using Stock = std::map<int, int>; // All that is aboard, by catalogue number, also what is in the tubes.

struct Room {
    std::vector<Tube> tubes;
    int at_once = 2; // Tubes that the crew reloads at the same time.

    bool holds(int weapon) const { return std::any_of(tubes.begin(), tubes.end(), [&](const Tube& t) { return fits(t, weapon); }); }
    static bool fits(const Tube& t, int weapon) { return std::find(t.fits.begin(), t.fits.end(), weapon) != t.fits.end(); }
    int loaded(int weapon) const { return static_cast<int>(std::count_if(tubes.begin(), tubes.end(), [&](const Tube& t) { return t.loaded == weapon && !t.changing; })); }
    // Not in a tube and not on its way into one.
    int racked(int weapon, const Stock& stock) const {
        const auto found = stock.find(weapon);
        int left = found == stock.end() ? 0 : found->second;
        for (const Tube& t : tubes) left -= (t.loaded == weapon) + (t.next == weapon);
        return std::max(0, left);
    }
    // When the next one is in, or negative.
    double next_ready_sec(int weapon) const {
        double soonest = -1.0;
        for (const Tube& t : tubes) if (t.next == weapon && t.done_sec >= 0.0 && (soonest < 0.0 || t.done_sec < soonest)) soonest = t.done_sec;
        return soonest;
    }

    // Before the game: one of each kind, then in proportion to what is aboard.
    void fill(const Stock& stock) {
        std::map<int, int> given;
        for (Tube& t : tubes) {
            int best = 0;
            double most = 0.0;
            for (const int weapon : t.fits) {
                if (racked(weapon, stock) <= 0) continue;
                const double claim = given[weapon] == 0 ? 1.0e6 + stock.at(weapon) : static_cast<double>(stock.at(weapon)) / (given[weapon] + 1);
                if (claim > most) { most = claim; best = weapon; }
            }
            t.loaded = best;
            if (best) ++given[best];
        }
    }
    // Empties a tube. The same goes in again while there are more, otherwise what there is most of.
    bool fire(int weapon, Stock stock) {
        const auto tube = std::find_if(tubes.begin(), tubes.end(), [&](const Tube& t) { return t.loaded == weapon && !t.changing; });
        if (tube == tubes.end()) return false;
        --stock[weapon];
        tube->loaded = 0;
        tube->done_sec = -1.0;
        tube->next = choose(*tube, weapon, stock);
        return true;
    }
    // By order. Returns why not.
    std::string change(size_t number, int weapon, const Stock& stock) {
        if (number >= tubes.size()) return "has no such tube";
        Tube& t = tubes[number];
        if (!fits(t, weapon)) return "does not go into that tube";
        if (t.changing) return "has to wait: that tube is being changed";
        if (t.loaded == weapon) return "is in that tube already";
        if (t.next == weapon) return "is on its way into that tube";
        if (racked(weapon, stock) <= 0) return "is not left in the torpedo room";
        t.next = weapon;
        t.done_sec = -1.0; // Also when another one was half in.
        return {};
    }
    // The crew either loads empty tubes, several at once, or changes a single one (it is crowded).
    void work(double now, const Stock& stock) {
        for (Tube& t : tubes) {
            if (t.done_sec >= 0.0 && now >= t.done_sec) { t.loaded = t.next; t.next = 0; t.done_sec = -1.0; t.changing = false; }
        }
        // Lost with a hit: no more in the tubes than there are aboard.
        Stock left = stock;
        for (Tube& t : tubes) if (t.loaded && --left[t.loaded] < 0) t.loaded = 0;
        for (Tube& t : tubes) if (t.next && --left[t.next] < 0) { t.next = 0; t.done_sec = -1.0; t.changing = false; }
        const auto busy = [&](bool changing) { return static_cast<int>(std::count_if(tubes.begin(), tubes.end(), [&](const Tube& t) { return t.done_sec >= 0.0 && t.changing == changing; })); };
        for (Tube& t : tubes) {
            if (!t.next || t.done_sec >= 0.0 || busy(true)) continue;
            if (!t.loaded && busy(false) < at_once) t.done_sec = now + RELOAD_SEC;
        }
        if (busy(true) || busy(false)) return;
        for (Tube& t : tubes) if (t.next && t.loaded && t.done_sec < 0.0) { t.changing = true; t.done_sec = now + CHANGE_SEC; return; }
    }

private:
    int choose(const Tube& t, int wanted, const Stock& stock) const {
        if (racked(wanted, stock) > 0) return wanted;
        int best = 0, most = 0;
        for (const int weapon : t.fits) if (const int left = racked(weapon, stock); left > most) { most = left; best = weapon; }
        return best;
    }
};

} // namespace game_torpedo_tubes
