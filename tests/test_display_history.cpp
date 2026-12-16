#include "display_history.hpp"
#include <cstdlib>
#include <cstdio>
#define assert(expr) do { if (!(expr)) { std::fprintf(stderr, "CHECK FAILED: %s at line %d\n", #expr, __LINE__); std::abort(); } } while (false)
#include <cstring>
int main() {
    DisplayHistory h; SnapshotPacket s{}; s.sim_time_sec=1; s.track_count=1;
    s.tracks[0].id=7; s.tracks[0].x_nm=4; s.tracks[0].max_dp=100; s.tracks[0].dp=50;
    h.update(s); assert(!std::strcmp(h.status(h.records.at(7)),"DAMAGED"));
    s.track_count=0; s.sim_time_sec=2; h.update(s);
    assert(!h.records.at(7).current && h.records.at(7).track.x_nm==4);
    assert(!std::strcmp(h.status(h.records.at(7)),"CONTACT LOST"));
    s.track_count=1; s.sim_time_sec=3; s.tracks[0].x_nm=8; h.update(s);
    assert(h.records.size()==1 && h.records.at(7).current && h.records.at(7).track.x_nm==8);
    s.tracks[0].solution=ContactSolution::BearingOnly; s.tracks[0].dp=100; s.tracks[0].max_dp=100;
    s.sim_time_sec=4; h.update(s);
    assert(!std::strcmp(h.status(h.records.at(7)),"ESM BEARING"));
    s.track_count=0; s.sim_time_sec=5; h.update(s);
    assert(!std::strcmp(h.status(h.records.at(7)),"CONTACT LOST"));
    // Loss after a bearing-only update falls back to the last positional
    // track rather than leaving only the estimated ESM point.
    assert(h.records.at(7).track.solution==ContactSolution::Exact);
    // Passive fixes are positional display contacts and must survive history
    // without being mistaken for a single bearing-only ESM observation.
    s.track_count=1; s.sim_time_sec=5.5; s.tracks[0].solution=ContactSolution::PassiveFix;
    s.tracks[0].esm_bearing_count=2; s.tracks[0].uncertainty_major_nm=1.5f;
    s.tracks[0].uncertainty_minor_nm=0.4f; h.update(s);
    assert(h.records.at(7).track.solution==ContactSolution::PassiveFix);
    assert(h.records.at(7).track.x_nm==8);
    s.tracks[0].dp=0; s.sim_time_sec=6; s.track_count=1; h.update(s); s.track_count=0; h.update(s);
    assert(!std::strcmp(h.status(h.records.at(7)),"DESTROYED"));
    s.sim_time_sec=0; h.update(s); assert(h.records.empty());

    // Lost contacts fade progressively and expire at the configured timeout.
    DisplayHistory fade(15.0); SnapshotPacket fstate{};
    fstate.sim_time_sec=10; fstate.track_count=1; fstate.tracks[0].id=8;
    fstate.tracks[0].solution=ContactSolution::RadarTrack; fade.update(fstate);
    fstate.track_count=0; fstate.sim_time_sec=11; fade.update(fstate);
    assert(fade.records.count(8)==1);
    fstate.sim_time_sec=18.5; fade.update(fstate);
    assert(fade.fadeAlpha(fade.records.at(8)) > 0.45 && fade.fadeAlpha(fade.records.at(8)) < 0.55);
    fstate.sim_time_sec=26; fade.update(fstate);
    assert(fade.records.count(8)==0);

    h.clear(); assert(h.records.empty());
}
