#include "sim_core.hpp"
#include <limits>
#include <cstdlib>
static void check(bool ok) { if (!ok) std::abort(); }
int main() {
    Simulation s;
    Entity e{}; e.side = Side::Blue; e.id = 1;
    s.entities.push_back(e);
    auto* original = &s.entities.front();
    for (int i=0;i<10000;++i) s.entities.push_back(Entity{});
    check(original == &s.entities.front());
    check(original->id == 1);
    CommandPacket c{}; c.target_heading_deg = std::numeric_limits<float>::quiet_NaN();
    s.apply_command(Side::Blue,c);
    check(std::isfinite(original->heading_deg));
    s.tick(-1); s.tick(std::numeric_limits<double>::quiet_NaN());
    check(s.sim_time == 0);
    auto snap = s.build_snapshot(Side::Blue);
    check(snap.track_count <= 16);
}
