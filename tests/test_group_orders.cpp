#include "miles.hpp"
#include "GroupOrders.hpp"
#include "Formation.hpp"
#include "Graticule.hpp"
#include <memory>
#include <cstdio>

// Orders for several units at once: what the client sends for each of them.
#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "Failed: %s (line %d)\n", #expr, __LINE__); return 1; } } while (false)

int main() {
    TrackState lead{}, slow{}, escort{}, plane{};
    lead.id = 1; lead.max_speed_kts = 30.0f; lead.ordered_speed_kts = 12.0f; to_east(lead.lon) = 10.0f; to_north(lead.lat) = 10.0f;
    slow.id = 2; slow.max_speed_kts = 18.0f; slow.ordered_speed_kts = 7.0f; slow.ordered_heading_deg = 45.0f; to_east(slow.lon) = 12.0f; to_north(slow.lat) = 7.0f;
    escort.id = 3; escort.max_speed_kts = 32.0f; escort.ordered_speed_kts = 12.0f; escort.follow_count = 1; escort.follow[0] = 1;
    plane.id = 4; plane.is_aircraft = 1; plane.max_speed_kts = 500.0f; plane.ordered_speed_kts = 300.0f;
    const group_orders::Units group{&lead, &slow, &escort, &plane};

    // The slowest ship sets the pace; an escort's own top speed counts, an aircraft's does not.
    CHECK(group_orders::together_kts(30.0f, lead, group) == 18.0f && group_orders::together_kts(10.0f, lead, group) == 10.0f);

    CommandPacket course{};
    course.controlled_id = 1; course.new_course = 1; course.target_heading_deg = 270.0f; course.target_speed_kts = 12.0f;
    auto next = group_orders::for_member(course, false, lead, slow, group);
    CHECK(next && next->controlled_id == 2 && next->new_course && next->target_heading_deg == 270.0f);
    CHECK(next->target_speed_kts == 7.0f); // A course is no order for speed.
    CHECK(!group_orders::for_member(course, false, lead, lead, group)); // It has its order already.
    CHECK(!group_orders::for_member(course, false, lead, escort, group)); // Goes on keeping station.
    next = group_orders::for_member(course, false, lead, plane, group);
    CHECK(next && next->new_course && next->target_speed_kts == 300.0f);

    CommandPacket speed{};
    speed.controlled_id = 1; speed.target_speed_kts = 15.0f; speed.target_heading_deg = 90.0f;
    next = group_orders::for_member(speed, true, lead, slow, group);
    CHECK(next && next->target_speed_kts == 15.0f && !next->new_course && next->target_heading_deg == 45.0f);
    CHECK(!group_orders::for_member(speed, true, lead, plane, group));

    CommandPacket quiet{};
    quiet.controlled_id = 1; quiet.emcon_order = EmconModeOrder::Passive;
    next = group_orders::for_member(quiet, false, lead, escort, group);
    CHECK(next && next->emcon_order == EmconModeOrder::Passive && !next->new_course && next->target_speed_kts == 12.0f);

    // Nobody fires or throws chaff because another unit was told to.
    for (auto field : {&CommandPacket::fire_missile, &CommandPacket::fire_gun, &CommandPacket::deploy_chaff, &CommandPacket::ram, &CommandPacket::crash_dive}) {
        CommandPacket shot = course;
        shot.*field = 1;
        CHECK(!group_orders::for_member(shot, false, lead, slow, group));
    }
    CommandPacket follow{};
    follow.controlled_id = 1; follow.set_follow = 1; follow.follow_count = 1; follow.follow[0] = 2; follow.follow_nm = 3.0f;
    CHECK(!group_orders::for_member(follow, false, lead, slow, group)); // Not itself.
    next = group_orders::for_member(follow, false, lead, escort, group);
    CHECK(next && next->set_follow && next->follow[0] == 2 && next->follow_nm == 3.0f);

    // The same legs beside the leader's.
    RoutePacket route{};
    route.controlled_id = 1; route.count = 2;
    to_east(route.lon[0]) = 50.0f; to_north(route.lat[0]) = 10.0f; to_east(route.lon[1]) = 50.0f; to_north(route.lat[1]) = 60.0f;
    route.orders[1].set_speed = 1; route.orders[1].speed_kts = 9.0f;
    auto legs = group_orders::route_for(route, lead, slow, group);
    CHECK(legs && legs->controlled_id == 2 && legs->count == 2 && std::abs(east(legs->lon[0]) - 52.0) < 0.001 && std::abs(north(legs->lat[0]) - 7.0) < 0.001 && legs->orders[1].speed_kts == 9.0f);
    CHECK(!group_orders::route_for(route, lead, escort, group) && !group_orders::route_for(route, lead, plane, group));
    // A changed route: points the leader has passed meanwhile are left out, also on a patrol.
    route.edit = 1; route.based_on = 255; lead.route_passed = 0;
    legs = group_orders::route_for(route, lead, slow, group);
    CHECK(legs && !legs->edit && legs->count == 1 && std::abs(north(legs->lat[0]) - 57.0) < 0.001);
    route.loop = 1;
    legs = group_orders::route_for(route, lead, slow, group);
    CHECK(legs && legs->count == 2 && std::abs(north(legs->lat[0]) - 57.0) < 0.001 && std::abs(north(legs->lat[1]) - 7.0) < 0.001);
    RoutePacket clear{};
    clear.controlled_id = 1;
    legs = group_orders::route_for(clear, lead, slow, group);
    CHECK(legs && legs->count == 0);

    // Places in a formation: from the bow or from north, and back.
    lead.heading_deg = 90.0f; to_east(escort.lon) = 14.0f; to_north(escort.lat) = 10.0f; // Four miles ahead of it.
    auto place = formation::now(escort, lead, true);
    CHECK(place.nm == 4.0 && place.deg == 0.0 && formation::now(escort, lead, false).deg == 90.0);
    CHECK(formation::recount(place, 90.0, false).deg == 90.0 && formation::recount({4.0, 10.0}, 90.0, true).deg == 280.0);
    CHECK(formation::place(0.0, 0.0, 30.0, false).nm == game_follow::MIN_NM && formation::place(300.0, 0.0, 0.0, false).nm == game_follow::MAX_NM);
    auto order = formation::order(escort, 1, {6.0, 315.0}, true);
    CHECK(order.controlled_id == 3 && order.set_follow && order.follow_count == 1 && order.follow[0] == 1 && order.follow_nm == 6.0f &&
          order.station == Station::Relative && order.station_deg == 315.0f && !order.new_course);
    order = formation::order(escort, 0, {}, true);
    CHECK(order.set_follow && order.follow_count == 0);
    CHECK(!formation::keeps_station(escort, 1)); escort.station = Station::True; CHECK(formation::keeps_station(escort, 1));
    { // GR-098: groups that the server keeps.
        auto view = std::make_unique<SnapshotPacket>();
        view->track_count = 5;
        for (size_t i = 0; i < 5; ++i) { view->tracks[i] = TrackState{}; view->tracks[i].id = 1 + i; view->tracks[i].solution = ContactSolution::Exact; view->tracks[i].group = i < 3 ? 2 : i == 3 ? 5 : 0; }
        CHECK((group_orders::saved(*view, 2) == std::vector<uint64_t>{1, 2, 3}) && group_orders::saved(*view, 0).empty());
        CHECK(group_orders::saved(*view, 5).empty() && group_orders::saved_numbers(*view) == std::vector<uint8_t>{2}); // One alone is none.
        view->tracks[1].abandoned = 1; CHECK((group_orders::saved(*view, 2) == std::vector<uint64_t>{1, 3}));
        CommandPacket join{}; join.controlled_id = 1; join.group_order = GroupOrder::Join;
        CHECK(!group_orders::for_member(join, false, view->tracks[0], view->tracks[2], {&view->tracks[0], &view->tracks[2]})); // Not passed on to the others.
    }
    { // Form a Screen.
        using formation::Role;
        std::vector<TrackState> fleet;
        const auto add = [&](const char* symbol, float x, float y) {
            TrackState t{};
            t.id = 10 + fleet.size(); to_east(t.lon) = x; to_north(t.lat) = y; t.speed_limit_kts = 25.0f;
            std::snprintf(t.symbol, sizeof(t.symbol), "%s", symbol);
            t.is_submarine = symbol[1] == '5'; t.is_aircraft = symbol[0] == '0';
            fleet.push_back(t);
        };
        const auto roles = [&](const char* symbol) { fleet.clear(); add(symbol, 0, 0); return formation::role(fleet[0]); };
        CHECK(roles("30120100") == Role::MainBody && roles("30120201") == Role::MainBody && roles("30140101") == Role::MainBody && roles("30120202") == Role::AirDefense);
        CHECK(roles("30120203") == Role::AirDefense && roles("30120204") == Role::AntiSubmarine && roles("30120205") == Role::AntiSubmarine && roles("351101000802") == Role::Picket);
        const auto form = [&](double ring, double facing) {
            std::vector<const TrackState*> units;
            for (const auto& t : fleet) units.push_back(&t);
            return formation::screen(units, fleet[0], ring, facing, true);
        };
        const auto at = [](const std::vector<formation::Post>& posts, uint64_t id) -> formation::Post {
            for (const auto& p : posts) if (p.id == id) return p;
            return {}; };
        fleet.clear(); // A carrier steering north, a tanker, two cruisers, two frigates, a submarine and an aircraft.
        add("30120100", 0, 0); add("30140101", 3, 0); add("30120202", 9, 1); add("30120202", -9, 1); add("30120204", -4, 9); add("30120204", 4, 9); add("351101000802", 0, 20); add("01110100", 5, 5);
        auto posts = form(4.0, 0.0);
        CHECK(posts.size() == 6 && at(posts, 11).place.nm == 2.0 && at(posts, 11).place.deg == 180.0);
        CHECK(at(posts, 12).place.nm == 6.0 && at(posts, 12).place.deg == 60.0 && at(posts, 13).place.deg == 300.0); // Each on its own side.
        CHECK(at(posts, 14).place.nm == 10.0 && at(posts, 14).place.deg == 330.0 && at(posts, 15).place.deg == 30.0);
        CHECK(at(posts, 16).place.nm == 14.0 && at(posts, 16).place.deg == 0.0 && formation::closest(posts) == 2.0);
        CHECK(at(form(4.0, 90.0), 16).place.deg == 90.0 && at(form(4.0, 90.0), 11).place.deg == 270.0);
        fleet.clear(); // Destroyers only: every other one hunts submarines.
        for (int i = 0; i < 7; ++i) add("30120203", static_cast<float>(i), 0);
        posts = form(4.0, 0.0);
        CHECK(posts.size() == 6 && std::count_if(posts.begin(), posts.end(), [](const auto& p) { return p.role == Role::AntiSubmarine; }) == 3);
        while (fleet.size() < 40) add("30120204", 1, 1); // Crowded, but no two in one place.
        CHECK(form(4.0, 0.0).size() == 39 && formation::closest(form(4.0, 0.0)) > 0.5 && formation::closest(form(12.0, 0.0)) > 1.0);
        fleet[1].speed_limit_kts = 2.0f; fleet[2].unmanned_control = 1; fleet[3].abandoned = 1;
        CHECK(form(4.0, 0.0).size() == 36);
    }
    {
        auto view = std::make_unique<SnapshotPacket>();
        view->track_count = 2;
        for (size_t i = 0; i < 2; ++i) { view->tracks[i] = escort; view->tracks[i].id = 3 + i; view->tracks[i].solution = ContactSolution::Exact; view->tracks[i].speed_limit_kts = i ? 18.0f : 30.0f; }
        CHECK(formation::slowest(*view, 1)->id == 4 && !formation::slowest(*view, 9));
        view->tracks[1].speed_limit_kts = 3.0f; CHECK(formation::slowest(*view, 1)->id == 3); // Nobody waits for that one.
    }

    // The grid: as chosen, coarser when it would crowd, and by itself when left to the game.
    CHECK(graticule::step(60, 5.0) == 60 && graticule::step(60, 0.1) == 300 && graticule::step(5, 0.01) == 3600);
    CHECK(graticule::step(graticule::OFF, 5.0) == 0 && graticule::step(graticule::AUTOMATIC, 5.8) == 30 && graticule::step(graticule::AUTOMATIC, 0.1) == 1800);
    for (double px = 0.02; px < 200.0; px *= 1.3) {
        const int step = graticule::step(graticule::AUTOMATIC, px), tick = graticule::ticks(step, px);
        CHECK(step > 0 && (!tick || (step % tick == 0 && tick < step && tick * px >= graticule::TICK_PX)));
    }
    CHECK(graticule::latitude(61 * 60 + 30) == "61°30'N" && graticule::latitude(-5) == "0°05'S" && graticule::latitude(0) == "0°");
    CHECK(graticule::longitude(181 * 60) == "179°W" && graticule::longitude(-180 * 60) == "180°" && graticule::longitude(180 * 60) == "180°" && graticule::longitude(-90) == "1°30'W");
    CHECK(graticule::valid(15) && !graticule::valid(7));
    return 0;
}
