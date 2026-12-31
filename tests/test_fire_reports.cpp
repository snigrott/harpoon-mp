// GR-073: what each side sees and hears of gunfire.
#include "miles.hpp"
#include "sim_core.hpp"
#include <cstdio>
#include <cstdlib>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "CHECK failed line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

namespace {
const auto root = std::filesystem::path(HARPOON_SOURCE_DIR);

int told(const Simulation& sim, Side side, const char* text) {
    int n = 0;
    for (const auto& e : sim.events_for_side(side)) n += e.text.find(text) != std::string::npos;
    return n;
}
void log() {
    map_effect::FireLog log;
    CHECK(log.salvo(1, 2, false, 0.0) && !log.salvo(1, 2, true, 20.0) && log.salvo(1, 3, false, 20.0));
    CHECK(log.due(59.0).empty());
    const auto first = log.due(60.0);
    CHECK(first.size() == 1 && first[0].target == 2 && first[0].salvos == 2 && first[0].hits == 1);
    CHECK(log.due(100.0).size() == 1 && log.due(180.0).empty()); // Nothing new to say.
    CHECK(!log.salvo(1, 2, false, 190.0));
    CHECK(log.salvo(1, 2, false, 400.0)); // After a long pause.
}
void packets() {
    map_effect::Queue queue;
    for (int i = 0; i < 300; ++i) { MapEffect e; to_east(e.to_lon) = static_cast<float>(i); queue.add(e); }
    CHECK(queue.last() == 300 && queue.since(0).size() == map_effect::KEPT && queue.since(298).size() == 2);
    const auto fresh = queue.since(290);
    auto bytes = encode_effects(fresh.data(), fresh.size(), 7);
    std::vector<MapEffect> back;
    CHECK(decode_effects(bytes.data(), bytes.size(), 7, back) && back.size() == 10 && back[9].sequence == 300 && std::abs(east(back[9].to_lon) - 299.0) < 0.001);
    CHECK(!decode_effects(bytes.data(), bytes.size(), 8, back) && !decode_effects(bytes.data(), bytes.size() - 1, 7, back) && !decode_effects(bytes.data(), 3, 7, back));
}
void battle() {
    Simulation sim; miles::map = {};
    sim.use_seed(1);
    CHECK(miles::load(sim, (root / "scenarios" / "denmark_strait_1941.json").string().c_str(), root));
    for (int i = 0; i < 3000; ++i) {
        sim.tick(0.1);
        sim.event_log.clear();
    }
    for (const Side side : {Side::Blue, Side::Red}) {
        CHECK(told(sim, side, "opens fire on ") > 0 && told(sim, side, "is under fire from ") > 0 && told(sim, side, " salvos, ") > 0);
        int own = 0, enemy = 0;
        for (const auto& e : sim.map_effects.at(side).since(0)) {
            const bool ours = std::any_of(sim.entities.begin(), sim.entities.end(), [&](const Entity& s) {
                return s.side == side && e.from_known && std::hypot(east(s.lon) - east(e.from_lon), north(s.lat) - north(e.from_lat)) < 3.0; });
            (ours ? own : enemy)++;
            CHECK(e.size >= 1);
        }
        CHECK(own > 0 && enemy > 0);
    }
    // Nobody hears a name the side has not earned.
    CHECK(told(sim, Side::Blue, "Bismarck opens fire") == 0 && told(sim, Side::Red, "HMS Hood opens fire") == 0);
}
void unseen() {
    // A side that has lost the shooter sees the shells fall, and not where they came from.
    Simulation sim; miles::map = {};
    CHECK(miles::load(sim, (root / "scenarios" / "denmark_strait_1941.json").string().c_str(), root));
    const auto of = [&](Side side) -> Entity& { for (auto& e : sim.entities) if (e.side == side) return e; std::exit(1); };
    sim.report_gunfire(of(Side::Red), of(Side::Blue), 380.0, 12.0, false);
    const auto seen = sim.map_effects[Side::Blue].since(0);
    CHECK(seen.size() == 1 && !seen[0].from_known && seen[0].from_lon == 0.0f && seen[0].size == 2 && told(sim, Side::Blue, "is under fire from an unseen ship") == 1);
    CHECK(sim.map_effects[Side::Neutral].since(0).empty() && sim.events_for_side(Side::Neutral).empty());
}
} // namespace

int main() {
    log(); packets(); battle(); unseen();
    std::puts("fire report tests passed");
}
