// The pilot at close range (GR-094). Nothing here knows the game.
#include "../geo.hpp"
#include "dogfight.hpp"
#include <algorithm>

namespace doctrine {
namespace {
using game_dogfight::Move;
using game_dogfight::Plan;
using game_dogfight::Settings;

constexpr double RADIANS = 3.14159265358979323846 / 180.0;
constexpr double STEEP_DEG = 20.0;       // A turn of more than this is worth a hard one.
constexpr double KEEP_TARGET = 0.5;      // Another one has to be this much closer to be fought instead.
constexpr double KEEP_FIGHT = 1.5;       // A fight goes on out to this many times the range at which it began.
constexpr double OVERTAKE_KTS = 40.0, DROP_BACK_KTS = 60.0, KTS_PER_NM = 150.0; // Behind him, so as not to fly past.
constexpr double GUN_AIM_DEG = 4.0;      // Behind him with the gun he turns hard for less.
constexpr double BEHIND_DEG = 60.0;

template<class Flyer> double up_nm(const Flyer& p, const Opponent& o) { return p.height_m && o.height_m ? (*o.height_m - *p.height_m) / 1852.0 : 0.0; }
template<class Flyer> double range(const Flyer& p, const Opponent& o) { return std::hypot(geo::distance(p, o), up_nm(p, o)); }
double wrap(double deg) { return std::fmod(std::fmod(deg, 360.0) + 360.0, 360.0); }
template<class Flyer> double course_to(const Flyer& p, const Opponent& o) { return geo::bearing(p, o); }
double off(double from, double to) { return std::abs(std::remainder(to - from, 360.0)); }

// Close, behind him and with the nose on him.
template<class Flyer> bool on_his_tail(const Flyer& p, const Opponent& o, const Settings& s) {
    const double there = course_to(p, o);
    return range(p, o) <= s.break_nm && o.heading_deg && off(p.heading_deg, there) > 90.0 && off(*o.heading_deg, there + 180.0) <= s.nose_deg &&
        std::abs(up_nm(p, o)) <= range(p, o) * std::sin(s.nose_deg * RADIANS);
}
bool is_behind(const Pilot& p, const Opponent& o) { return !o.heading_deg || off(course_to(p, o), *o.heading_deg) <= BEHIND_DEG; }

// Where to point to end up behind him.
double pursue(const Pilot& p, const Opponent& o, const Settings& s) {
    const double away = range(p, o), there = course_to(p, o);
    if (!o.heading_deg) return there;
    const auto to = [&](double nm) { return geo::bearing(p, geo::ahead(o, *o.heading_deg, nm)); }; // So far in front of him.
    if (away > s.break_nm) { // Still far: to where they meet.
        return to(std::min(away, o.speed_kts * away / std::max(p.speed_kts, 1.0)));
    }
    // In reach of the gun: to where he will be when the shells are there.
    if (away <= p.gun_reach_nm && is_behind(p, o)) {
        return to(o.speed_kts * away / (p.speed_kts + p.shell_kts));
    }
    // Pointing at one who crosses or comes on leads past him. Behind his tail there is room to turn in.
    return is_behind(p, o) ? there : to(-p.turn_radius_nm);
}
} // namespace

namespace {
// GR-119. A friend with somebody on his tail comes first, then whom no friend attacks yet.
const Opponent* choose(const Pilot& p, const std::vector<Opponent>& opponents, const Opponent* before, const Settings& s, uint32_t& helps) {
    const Opponent* best = nullptr;
    for (const auto& friendly : p.friends) for (const auto& o : opponents)
        if (range(p, o) <= s.fight_nm && on_his_tail(friendly, o, s) && (!best || range(p, o) < range(p, *best))) { best = &o; helps = friendly.id; }
    if (best) return best;
    const auto taken = [&](const Opponent& o) { return std::any_of(p.friends.begin(), p.friends.end(), [&](const Wingman& w) { return w.attacks == o.id && range(w, o) <= range(p, o); }); };
    const Opponent* nearest = nullptr;
    for (const auto& o : opponents) {
        if (!nearest || range(p, o) < range(p, *nearest)) nearest = &o;
        if (range(p, o) <= s.fight_nm && !taken(o) && (!best || range(p, o) < range(p, *best))) best = &o;
    }
    if (!best) best = nearest;
    return before && (!taken(*before) || taken(*best)) && range(p, *best) >= KEEP_TARGET * range(p, *before) ? before : best;
}
// Down to win speed, or up to lose it without giving it away.
std::optional<double> height_to_fly(const Pilot& p, const Opponent& o, const Settings& s, bool aims) {
    if (!o.height_m || !p.height_m || aims || range(p, o) > s.break_nm) return o.height_m;
    if (is_behind(p, o) && o.heading_deg && p.speed_kts > o.speed_kts + s.too_fast_kts) return *o.height_m + s.climb_m;
    if (p.speed_kts < p.best_kts) return std::max(s.lowest_m, *p.height_m - s.dive_m);
    return o.height_m;
}
} // namespace

Plan dogfight(const Pilot& p, const std::vector<Opponent>& opponents, const Settings& s) {
    const Opponent *nearest = nullptr, *threat = nullptr, *target = nullptr;
    int close = 0;
    for (const auto& o : opponents) {
        if (range(p, o) <= s.fight_nm) ++close;
        if (!nearest || range(p, o) < range(p, *nearest)) nearest = &o;
        if (on_his_tail(p, o, s) && (!threat || range(p, o) < range(p, *threat))) threat = &o;
        if (o.id == p.before.opponent && p.before.move == Move::Attack) target = &o;
    }
    if (!nearest) return {};
    const auto turn_to = [&](Move move, const Opponent& about, double course, double straight_kts, bool hard) {
        Plan plan;
        plan.move = move; plan.opponent = about.id; plan.course_deg = course;
        plan.hard = hard && off(p.heading_deg, course) > STEEP_DEG;
        plan.speed_kts = plan.hard ? std::min(p.best_kts, p.top_kts) : straight_kts;
        return plan;
    };
    // First whoever is about to shoot him: towards him, which spoils his aim the most.
    if (threat && p.may_break) {
        Plan plan = turn_to(Move::Break, *threat, course_to(p, *threat), p.top_kts, true);
        if (p.height_m) plan.height_m = p.speed_kts < p.best_kts ? std::max(s.lowest_m, *p.height_m - s.dive_m) : *p.height_m;
        return plan;
    }
    const bool losing = p.short_of_fuel || close >= s.outnumbered * (1.0 + static_cast<double>(p.friends.size()));
    if (p.may_attack && !losing && (!p.only_gun || range(p, *nearest) <= s.break_nm)) {
        uint32_t helps = 0;
        target = choose(p, opponents, target, s, helps);
        const double away = range(p, *target);
        if (away > s.fight_nm * (p.before.move == Move::Attack ? KEEP_FIGHT : 1.0)) return {};
        const bool there = away <= s.break_nm && is_behind(p, *target) && target->heading_deg;
        Plan plan = turn_to(Move::Attack, *target, pursue(p, *target, s),
            there ? std::min(target->speed_kts + std::clamp((away - p.trail_nm) * KTS_PER_NM, -DROP_BACK_KTS, OVERTAKE_KTS), p.top_kts) : away <= s.break_nm ? p.top_kts : p.military_kts,
            away <= s.break_nm * 2.0);
        if (there && away <= p.gun_reach_nm && off(p.heading_deg, plan.course_deg) > GUN_AIM_DEG) plan.hard = true;
        plan.height_m = height_to_fly(p, *target, s, there && away <= p.gun_reach_nm);
        plan.helps = helps;
        return plan;
    }
    // Nothing to win here. On afterburner only while he could still be shot at.
    if (p.may_leave && range(p, *nearest) <= (p.before.move == Move::Leave ? s.clear_nm : s.fight_nm))
    {
        const bool hurries = range(p, *nearest) <= s.burner_nm;
        Plan plan = turn_to(Move::Leave, *nearest, wrap(course_to(p, *nearest) + 180.0), hurries && !p.short_of_fuel ? p.top_kts : p.military_kts, true);
        if (hurries && p.height_m && p.speed_kts < p.military_kts) plan.height_m = std::max(s.lowest_m, *p.height_m - s.dive_m);
        return plan;
    }
    return {};
}

} // namespace doctrine
