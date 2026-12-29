#include "GroupOrders.hpp"
#include "Formation.hpp"
#include "Graticule.hpp"
#include <memory>
#include <cstdio>

// Orders for several units at once: what the client sends for each of them.
#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "Failed: %s (line %d)\n", #expr, __LINE__); return 1; } } while (false)

int main() {
    TrackState lead{}, slow{}, escort{}, plane{};
    lead.id = 1; lead.max_speed_kts = 30.0f; lead.ordered_speed_kts = 12.0f; lead.x_nm = 10.0f; lead.y_nm = 10.0f;
    slow.id = 2; slow.max_speed_kts = 18.0f; slow.ordered_speed_kts = 7.0f; slow.ordered_heading_deg = 45.0f; slow.x_nm = 12.0f; slow.y_nm = 7.0f;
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
    route.x_nm[0] = 50.0f; route.y_nm[0] = 10.0f; route.x_nm[1] = 50.0f; route.y_nm[1] = 60.0f;
    route.orders[1].set_speed = 1; route.orders[1].speed_kts = 9.0f;
    auto legs = group_orders::route_for(route, lead, slow, group);
    CHECK(legs && legs->controlled_id == 2 && legs->count == 2 && legs->x_nm[0] == 52.0f && legs->y_nm[0] == 7.0f && legs->orders[1].speed_kts == 9.0f);
    CHECK(!group_orders::route_for(route, lead, escort, group) && !group_orders::route_for(route, lead, plane, group));
    // A changed route: points the leader has passed meanwhile are left out, also on a patrol.
    route.edit = 1; route.based_on = 255; lead.route_passed = 0;
    legs = group_orders::route_for(route, lead, slow, group);
    CHECK(legs && !legs->edit && legs->count == 1 && legs->y_nm[0] == 57.0f);
    route.loop = 1;
    legs = group_orders::route_for(route, lead, slow, group);
    CHECK(legs && legs->count == 2 && legs->y_nm[0] == 57.0f && legs->y_nm[1] == 7.0f);
    RoutePacket clear{};
    clear.controlled_id = 1;
    legs = group_orders::route_for(clear, lead, slow, group);
    CHECK(legs && legs->count == 0);

    // Places in a formation: from the bow or from north, and back.
    lead.heading_deg = 90.0f; escort.x_nm = 14.0f; escort.y_nm = 10.0f; // Four miles ahead of it.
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
