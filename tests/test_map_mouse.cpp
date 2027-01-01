#include "geo.hpp"
#include "miles.hpp"
#include "TacticalPlotWidget.hpp"
#include "game_route.hpp"
#include <QApplication>
#include <QKeyEvent>
#include <QMouseEvent>
#include <cmath>
#include <cstdio>
#include <vector>

// Drives the map with mouse events, as a player would.
#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "Failed: %s (line %d)\n", #expr, __LINE__); return 1; } } while (false)

namespace {
void send(QWidget& w, QEvent::Type type, const QPointF& at, Qt::MouseButton button, Qt::MouseButtons held, Qt::KeyboardModifiers keys = Qt::NoModifier) {
    QMouseEvent event(type, at, w.mapToGlobal(at), button, held, keys);
    QApplication::sendEvent(&w, &event);
}
void press(QWidget& w, const QPointF& at) { send(w, QEvent::MouseButtonPress, at, Qt::LeftButton, Qt::LeftButton); }
void move(QWidget& w, const QPointF& at) { send(w, QEvent::MouseMove, at, Qt::NoButton, Qt::LeftButton); }
void release(QWidget& w, const QPointF& at) { send(w, QEvent::MouseButtonRelease, at, Qt::LeftButton, Qt::NoButton); }
}

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    TacticalPlotWidget map;
    map.resize(800, 600);
    map.setOverviewVisible(false);

    SnapshotPacket picture{};
    picture.track_count = 2;
    auto& own = picture.tracks[0];
    own.id = 1; own.side = Side::Blue; own.solution = ContactSolution::Exact; own.speed_kts = 20.0f;
    auto& contact = picture.tracks[1];
    contact.id = 77; contact.solution = ContactSolution::RadarTrack; to_east(contact.lon) = 20.0f;
    map.setWorldState(picture, DisplayHistory{});
    map.centerOn({0.0, 0.0});

    // GR-015: the wedge of a seeker points where the weapon flies, and can be switched off.
    {
        TacticalPlotWidget plain;
        plain.resize(480, 400);
        plain.setOverviewVisible(false);
        SnapshotPacket shot{};
        shot.track_count = 1;
        auto& weapon = shot.tracks[0];
        weapon.id = 5; weapon.side = Side::Blue; weapon.solution = ContactSolution::Exact; weapon.is_missile = 1;
        weapon.heading_deg = 90.0f; weapon.seeker_half_deg = 45.0f; weapon.seeker_nm = 25.0f;
        const auto shown = [&](SeekerState state, bool on) {
            weapon.seeker = state;
            auto options = plain.contactDisplayOptions(); options.seekers = on; plain.setContactDisplayOptions(options);
            plain.setWorldState(shot, DisplayHistory{}); plain.centerOn({0.0, 0.0});
            return plain.grab().toImage();
        };
        const QImage silent = shown(SeekerState::Silent, true), searching = shown(SeekerState::Searching, true), off = shown(SeekerState::Searching, false);
        const auto changed = [&](const QImage& picture, int dx, int dy) { return picture.pixel(240 + dx, 200 + dy) != silent.pixel(240 + dx, 200 + dy); };
        CHECK(changed(searching, 34, 0) && changed(searching, 27, 20) && !changed(searching, -34, 0) && !changed(searching, 0, 34) && !changed(searching, 60, 0));
        CHECK(!changed(off, 34, 0));
        CHECK(shown(SeekerState::Locked, true).pixel(274, 200) != searching.pixel(274, 200));
    }

    // A box takes the own units inside it: no contacts, weapons or bases, and it neither pans nor orders.
    {
        TacticalPlotWidget many;
        many.resize(800, 600);
        many.setOverviewVisible(false);
        SnapshotPacket fleet{};
        fleet.track_count = 5;
        for (size_t i = 0; i < 5; ++i) {
            auto& t = fleet.tracks[i];
            t.id = i + 1; t.solution = i == 2 ? ContactSolution::RadarTrack : ContactSolution::Exact; to_east(t.lon) = static_cast<float>(i) * 5.0f;
        }
        fleet.tracks[3].is_base = 1;
        many.setWorldState(fleet, DisplayHistory{});
        many.centerOn({0.0, 0.0});
        std::vector<uint64_t> boxed; std::vector<uint64_t> toggled; int boxes = 0; bool added = false; int orders = 0;
        QObject::connect(&many, &TacticalPlotWidget::unitsBoxed, [&](const std::vector<uint64_t>& own, bool add) { boxed = own; added = add; ++boxes; });
        QObject::connect(&many, &TacticalPlotWidget::unitToggled, [&](uint64_t id) { toggled.push_back(id); });
        QObject::connect(&many, &TacticalPlotWidget::coursePlotted, [&](double, double) { ++orders; });
        const QPointF middle(many.rect().center());
        const auto drag = [&](const QPointF& from, const QPointF& to, Qt::KeyboardModifiers keys) {
            send(many, QEvent::MouseButtonPress, from, Qt::LeftButton, Qt::LeftButton, keys);
            send(many, QEvent::MouseMove, (from + to) / 2.0, Qt::NoButton, Qt::LeftButton, keys);
            send(many, QEvent::MouseMove, to, Qt::NoButton, Qt::LeftButton, keys);
            send(many, QEvent::MouseButtonRelease, to, Qt::LeftButton, Qt::NoButton, keys);
        };
        const QPointF view = many.viewCenter();
        drag(middle + QPointF(150, 40), middle - QPointF(40, 40), Qt::ShiftModifier); // From any corner.
        CHECK(boxes == 1 && !added && boxed == (std::vector<uint64_t>{1, 2, 5}) && many.viewCenter() == view);
        drag(middle, middle + QPointF(40, 40), Qt::ControlModifier); // Starts on a ship, yet gives no order.
        CHECK(boxes == 2 && added && orders == 0);
        many.setTool(MapTool::SelectBox);
        drag(middle - QPointF(20, 20), middle + QPointF(10, 10), Qt::NoModifier);
        CHECK(boxes == 3 && boxed == std::vector<uint64_t>{1} && many.tool() == MapTool::Select);
        send(many, QEvent::MouseButtonPress, middle, Qt::LeftButton, Qt::LeftButton, Qt::ShiftModifier);
        send(many, QEvent::MouseButtonRelease, middle, Qt::LeftButton, Qt::NoButton, Qt::ShiftModifier);
        CHECK(toggled == std::vector<uint64_t>{1} && boxes == 3);
        send(many, QEvent::MouseButtonPress, middle, Qt::LeftButton, Qt::LeftButton, Qt::ShiftModifier);
        send(many, QEvent::MouseMove, middle + QPointF(60, 60), Qt::NoButton, Qt::LeftButton, Qt::ShiftModifier);
        CHECK(many.cancelDrag());
        send(many, QEvent::MouseButtonRelease, middle + QPointF(60, 60), Qt::LeftButton, Qt::NoButton, Qt::ShiftModifier);
        CHECK(boxes == 3);
    }

    std::vector<uint64_t> selected, activated;
    std::vector<QPointF> courses;
    QObject::connect(&map, &TacticalPlotWidget::contactSelected, [&](uint64_t id) {
        selected.push_back(id);
        if (id == 1) map.setControlledId(1); // The main window takes command.
    });
    QObject::connect(&map, &TacticalPlotWidget::contactActivated, [&](uint64_t id) { activated.push_back(id); });
    QObject::connect(&map, &TacticalPlotWidget::coursePlotted, [&](double x, double y) { courses.push_back({x, y}); });

    const QPointF ship(map.rect().center());
    const double pxPerNm = 5.8; // Start-up zoom.
    const QPointF target = ship + QPointF(20.0 * pxPerNm, 0.0);

    // A click selects and gives no order.
    press(map, ship); release(map, ship);
    CHECK(selected == std::vector<uint64_t>{1} && courses.empty());
    // A shaky click is still only a click.
    press(map, ship); move(map, ship + QPointF(3, 2)); release(map, ship + QPointF(3, 2));
    CHECK(courses.empty());

    // Dragging from the ship orders a course to where the button is let go.
    press(map, ship); move(map, ship + QPointF(0, -60)); move(map, ship + QPointF(0, -116)); release(map, ship + QPointF(0, -116));
    CHECK(courses.size() == 1 && std::abs(east(courses[0].x())) < 0.3 && std::abs(north(courses[0].y()) - 20.0) < 0.3);
    // Letting go on a contact aims at the contact itself.
    press(map, ship); move(map, target + QPointF(6, 5)); release(map, target + QPointF(6, 5));
    CHECK(courses.size() == 2 && std::abs(east(courses[1].x()) - 20.0) < 0.01 && std::abs(north(courses[1].y())) < 0.01);
    // Coming back to the ship, or Esc, gives no order.
    press(map, ship); move(map, ship + QPointF(80, 0)); move(map, ship); release(map, ship);
    CHECK(courses.size() == 2);
    press(map, ship); move(map, ship + QPointF(80, 0)); CHECK(map.cancelDrag()); release(map, ship + QPointF(80, 0));
    CHECK(courses.size() == 2 && !map.cancelDrag());

    // Dragging from a contact is not an order and does not move the map.
    press(map, target); move(map, target + QPointF(50, 50)); release(map, target + QPointF(50, 50));
    CHECK(courses.size() == 2 && selected.back() == 77);

    // Double-click activates a unit.
    press(map, target); release(map, target);
    send(map, QEvent::MouseButtonDblClick, target, Qt::LeftButton, Qt::LeftButton); release(map, target);
    CHECK(activated == std::vector<uint64_t>{77});

    // Dragging open water moves the map: the ship is then found 100 px further right.
    const size_t before = selected.size();
    press(map, {200, 500}); move(map, {250, 500}); move(map, {300, 500}); release(map, {300, 500});
    CHECK(selected.size() == before && courses.size() == 2);
    press(map, ship + QPointF(100, 0)); release(map, ship + QPointF(100, 0));
    CHECK(selected.back() == 1);

    // GR-034: drawing a route. Nothing is ordered before it is finished.
    std::vector<RoutePacket> routes;
    std::vector<int> opened, menus;
    QObject::connect(&map, &TacticalPlotWidget::routePlotted, [&](const RoutePacket& route) { routes.push_back(route); });
    QObject::connect(&map, &TacticalPlotWidget::waypointActivated, [&](int index) { opened.push_back(index); });
    QObject::connect(&map, &TacticalPlotWidget::waypointMenuRequested, [&](int index, const QPoint&) { menus.push_back(index); });
    const auto key = [&](int code) { QKeyEvent event(QEvent::KeyPress, code, Qt::NoModifier); QApplication::sendEvent(&map, &event); };
    const auto right = [&](const QPointF& at) {
        send(map, QEvent::MouseButtonPress, at, Qt::RightButton, Qt::RightButton);
        send(map, QEvent::MouseButtonRelease, at, Qt::RightButton, Qt::NoButton);
    };
    const auto click = [&](const QPointF& at) { press(map, at); release(map, at); };
    const auto near = [](double a, double b) { return std::abs(a - b) < 0.3; };
    map.centerOn({0.0, 0.0});
    const auto px = [&](double x, double y) { return ship + QPointF(x * pxPerNm, -y * pxPerNm); };
    map.startRoute();
    click(px(0, 10)); click(px(10, 20)); click(px(30, 20)); key(Qt::Key_Backspace); click(px(20, 0));
    CHECK(routes.empty() && map.tool() == MapTool::PlotCourse);
    send(map, QEvent::MouseButtonDblClick, px(20, 0), Qt::LeftButton, Qt::LeftButton); release(map, px(20, 0));
    CHECK(map.tool() == MapTool::Select && routes.size() == 1 && routes[0].count == 3 && routes[0].controlled_id == 1 && !routes[0].edit);
    CHECK(near(north(routes[0].lat[0]), 10) && near(east(routes[0].lon[1]), 10) && std::abs(east(routes[0].lon[2]) - 20.0f) < 0.01f); // Snapped to the contact.
    CHECK(courses.size() == 2);
    // Enter, a right click and any other tool finish it too; without a point nothing is sent.
    map.startRoute(); click(px(5, 5)); key(Qt::Key_Return); CHECK(routes.size() == 2 && routes[1].count == 1);
    map.startRoute(); click(px(5, 5)); right(px(5, 5)); CHECK(routes.size() == 3 && menus.empty());
    map.startRoute(); click(px(5, 5)); map.setTool(MapTool::Measure); CHECK(routes.size() == 4 && map.tool() == MapTool::Measure);
    map.setTool(MapTool::Select);
    map.startRoute(); map.setTool(MapTool::Select); map.startRoute(); click(px(5, 5)); key(Qt::Key_Backspace); map.setTool(MapTool::Select);
    CHECK(routes.size() == 4);
    // It ends by itself when full.
    map.startRoute(); for (size_t i = 0; i < MAX_ROUTE_POINTS; ++i) click(px(-5.0 - static_cast<double>(i), 5));
    CHECK(map.tool() == MapTool::Select && routes.size() == 5 && routes[4].count == MAX_ROUTE_POINTS);

    // Changing the route the unit is on: 0,20 then 30,20 with orders.
    auto& routed = picture.tracks[0];
    routed.route_count = 2; routed.route_passed = 7;
    to_east(routed.route_lon[0]) = 0; to_north(routed.route_lat[0]) = 20; to_east(routed.route_lon[1]) = 30; to_north(routed.route_lat[1]) = 20;
    routed.route_orders[1].hold_min = 15;
    map.setWorldState(picture, DisplayHistory{});
    routes.clear();
    press(map, px(0, 20)); move(map, px(-3, 22)); move(map, px(-5, 25)); CHECK(routes.empty()); release(map, px(-5, 25));
    CHECK(routes.size() == 1 && routes[0].count == 2 && routes[0].edit == 1 && routes[0].based_on == 7);
    CHECK(near(east(routes[0].lon[0]), -5) && near(north(routes[0].lat[0]), 25) && routes[0].orders[1].hold_min == 15);
    // Pulling at a leg puts a point into it.
    press(map, px(15, 20)); move(map, px(15, 25)); release(map, px(15, 25));
    CHECK(routes.size() == 2 && routes[1].count == 3 && near(east(routes[1].lon[1]), 15) && near(north(routes[1].lat[1]), 25) && routes[1].orders[2].hold_min == 15);
    // Esc drops it, a click alone changes nothing.
    press(map, px(0, 20)); move(map, px(-5, 25)); CHECK(map.cancelDrag()); release(map, px(-5, 25)); click(px(0, 20)); click(px(15, 20));
    CHECK(routes.size() == 2);
    send(map, QEvent::MouseButtonDblClick, px(30, 20), Qt::LeftButton, Qt::LeftButton); release(map, px(30, 20));
    right(px(0, 20));
    CHECK(opened == std::vector<int>{1} && menus == std::vector<int>{0} && activated.size() == 1);
    move(map, px(0, 20)); key(Qt::Key_Delete);
    CHECK(routes.size() == 3 && routes[2].count == 1 && routes[2].orders[0].hold_min == 15);
    // Going on from a point keeps what comes before it.
    { RoutePacket kept = game_route::from_track(routed); kept.count = 1; map.startRoute(kept); }
    key(Qt::Key_Backspace); click(px(8, 8)); key(Qt::Key_Return);
    CHECK(routes.size() == 4 && routes[3].count == 2 && routes[3].edit == 1 && near(north(routes[3].lat[0]), 20) && near(east(routes[3].lon[1]), 8));
    map.setTool(MapTool::Select);
    map.centerOn({0.0, 0.0});
    { QPixmap page(map.size()); map.render(&page); } // Draws without trouble.
    map.startRoute(); click(px(5, 5)); map.setDebugView(true); // God Mode takes no orders.
    CHECK(routes.size() == 4 && map.tool() == MapTool::Select);
    map.setDebugView(false);
    map.panBy(-100.0 / 800.0, 0.0); // Where the next check expects the ship.

    // GR-047: a path for a weapon. The target ends it; the last point it can take does too.
    {
        std::vector<WeaponPath> paths;
        QObject::connect(&map, &TacticalPlotWidget::weaponPathPlotted, [&](const WeaponPath& path) { paths.push_back(path); });
        picture.tracks[0].route_count = 0; map.setWorldState(picture, DisplayHistory{}); map.centerOn({0.0, 0.0});
        const size_t picked = selected.size(), routed_before = routes.size();
        const WeaponPlot plot{1, 77, 3, 80.0, 90.0};
        map.plotWeaponPath(plot); CHECK(map.tool() == MapTool::PlotPath);
        click(px(5, 10)); click(px(9, 30)); key(Qt::Key_Backspace); click(px(15, 10)); move(map, px(18, 5));
        { QPixmap page(map.size()); map.render(&page); }
        CHECK(paths.empty()); click(px(20, 0));
        CHECK(paths.size() == 1 && paths[0].count == 2 && near(east(paths[0].lon[0]), 5) && near(east(paths[0].lon[1]), 15) && map.tool() == MapTool::Select);
        map.plotWeaponPath(plot); for (int i = 1; i <= 3; ++i) click(px(i * 4, 12)); CHECK(paths.size() == 2 && paths[1].count == 3 && map.tool() == MapTool::Select);
        map.plotWeaponPath(plot); click(px(20, 0)); CHECK(paths.size() == 3 && paths[2].count == 0); // Straight there after all.
        map.plotWeaponPath(plot); click(px(5, 10)); map.setTool(MapTool::Select); CHECK(paths.size() == 4 && paths[3].count == 1); // Esc keeps what there is.
        map.plotWeaponPath(plot); click(px(5, 10)); map.hideWeaponPath(); CHECK(paths.size() == 4 && map.tool() == MapTool::Select); // Dropped.
        map.plotWeaponPath(plot); click(px(5, 10)); map.setDebugView(true); CHECK(paths.size() == 4); map.setDebugView(false);
        CHECK(selected.size() == picked && routes.size() == routed_before && courses.size() == 2);
        map.panBy(-100.0 / 800.0, 0.0);
    }

    // God Mode is read-only.
    map.setDebugView(true);
    press(map, ship + QPointF(100, 0)); move(map, ship); release(map, ship);
    CHECK(courses.size() == 2 && activated.size() == 1);
    map.setDebugView(false);

    // Zoomed out, a quarter of the globe to every side fits, and the map cannot be pushed off that.
    picture.map_center_lat = 60.0; picture.map_center_lon = -20.0; map.setWorldState(picture, DisplayHistory{}); map.centerOn({-20.0, 60.0});
    for (int i = 0; i < 60; ++i) map.zoomBy(0.8);
    const auto away = [&](const QPointF& at) { return geo::distance(geo::Place{at.x(), at.y()}, geo::Place{-20.0, 60.0}); };
    CHECK(std::abs(away(map.worldFromGlobal(map.mapToGlobal(QPoint(400, 0)))) - 5400.0) < 40.0);
    CHECK(map.worldFromGlobal(map.mapToGlobal(QPoint(400, 0))).x() > 159.0); // Over the pole and down the other side.
    map.panBy(50.0, 50.0);
    CHECK(std::abs(away(map.viewCenter()) - 5400.0) < 5.0);
    { QPixmap page(map.size()); map.render(&page); }
    // GR-005: a contact known only by direction has an icon on its line, on every side
    // and at any zoom, and it can be clicked.
    for (const auto domain : {PlatformDomain::Unknown, PlatformDomain::Subsurface}) for (const Side side : {Side::Blue, Side::Red}) {
        TacticalPlotWidget plot;
        plot.resize(800, 600);
        plot.setOverviewVisible(false);
        SnapshotPacket heard{};
        heard.track_count = 1;
        auto& observer = heard.tracks[0];
        observer.id = 1; observer.side = side; observer.solution = ContactSolution::Exact; observer.affiliation = ContactAffiliation::Friendly;
        plot.setWorldState(heard, DisplayHistory{});
        plot.centerOn({0.0, 0.0});
        const QImage without = plot.grab().toImage();
        heard.track_count = 2;
        auto& sub = heard.tracks[1];
        sub.id = 78; sub.solution = ContactSolution::BearingOnly; sub.bearing_deg = 90.0f; sub.platform_domain = domain;
        sub.affiliation = domain == PlatformDomain::Unknown ? ContactAffiliation::Unknown : ContactAffiliation::Hostile;
        std::snprintf(sub.label, sizeof(sub.label), "%s", "Victor III");
        plot.setWorldState(heard, DisplayHistory{});
        const QImage with = plot.grab().toImage();
        const QPointF icon = QPointF(plot.rect().center()) + QPointF(40.0, 0.0);
        int drawn = 0; // Off the line itself, where the frame is.
        for (int y = -12; y <= 12; ++y) for (int x = -12; x <= 12; ++x)
            if (std::abs(y) > 3) drawn += with.pixel(icon.toPoint() + QPoint(x, y)) != without.pixel(icon.toPoint() + QPoint(x, y));
        CHECK(drawn > 60);
        uint64_t picked = 0;
        QObject::connect(&plot, &TacticalPlotWidget::contactSelected, [&](uint64_t id) { picked = id; });
        press(plot, icon); release(plot, icon);
        CHECK(picked == 78);
    }

    // GR-113: a field of one's own is a shaded box, as deep as it is.
    {
        TacticalPlotWidget plot;
        plot.resize(800, 500);
        plot.setOverviewVisible(false);
        plot.setPixelsPerNm(100.0);
        plot.setWorldState(SnapshotPacket{}, DisplayHistory{});
        plot.centerOn({0.0, 0.0});
        const QImage without = plot.grab().toImage();
        SnapshotPacket mined{};
        mined.mines.push_back({-1.5f / 60, 0.0f, 1.5f / 60, 0.0f, 0.6f, 60, 58, 3, 1, "C-1-1000"});
        mined.mines.push_back({-1.5f / 60, 1.4f / 60, 0.5f / 60, 1.8f / 60, 0.3f, 24, 24, 1, 0, "M-08 mine"});
        plot.setWorldState(mined, DisplayHistory{});
        const QImage with = plot.grab().toImage();
        const auto changed = [&](double x, double y) { const QPoint at = plot.rect().center() + QPoint(static_cast<int>(x * 100), static_cast<int>(-y * 100)); return with.pixel(at) != without.pixel(at); };
        CHECK(changed(0.0, 0.1) && changed(1.4, -0.2) && !changed(0.0, 0.5) && !changed(-1.7, 0.0));
        if (const auto file = qEnvironmentVariable("HARPOON_TEST_PICTURE"); !file.isEmpty()) with.save(file);
        // GR-127: a place to keep out of is hatched; of a lane only the two sides are drawn.
        SnapshotPacket known{};
        MineMark danger{-2.5f / 60, 1.0f / 60, -0.5f / 60, 1.0f / 60, 1.0f}; danger.kind = MineMarkKind::Danger; std::snprintf(danger.name, sizeof(danger.name), "Mines met here");
        MineMark lane{1.0f / 60, -1.5f / 60, 1.0f / 60, 1.5f / 60, 0.4f}; lane.kind = MineMarkKind::Lane; lane.open = lane.begins = 1; lane.passes = 3; std::snprintf(lane.name, sizeof(lane.name), "Lane 2");
        known.mines = {danger, lane};
        plot.setWorldState(known, DisplayHistory{});
        const QImage marked = plot.grab().toImage();
        const auto inked = [&](double x, double y) { const QPoint at = plot.rect().center() + QPoint(static_cast<int>(x * 100), static_cast<int>(-y * 100)); int n = 0; for (int i = -8; i <= 8; ++i) n += marked.pixel(at + QPoint(i, 0)) != without.pixel(at + QPoint(i, 0)); return n; };
        CHECK(inked(-1.5, 1.0) > 0 && inked(0.8, 0.0) > 0 && inked(1.2, 0.0) > 0 && inked(1.0, 0.0) == 0);
        if (const auto file = qEnvironmentVariable("HARPOON_TEST_PICTURE2"); !file.isEmpty()) marked.save(file);
    }

    // GR-073: a salvo shows on the map, unless the player has switched that off.
    {
        TacticalPlotWidget quiet;
        quiet.resize(400, 400);
        quiet.setOverviewVisible(false);
        quiet.centerOn({0.0, 0.0});
        const auto lit = [&] {
            const QImage image = quiet.grab().toImage();
            int n = 0;
            for (int y = 0; y < image.height(); ++y) for (int x = 0; x < image.width(); ++x) {
                const QColor c = image.pixelColor(x, y);
                n += c.red() > 200 && c.red() > c.blue() + 40;
            }
            return n;
        };
        const int before = lit();
        MapEffect salvo;
        salvo.from_known = 1; salvo.hit = 1; salvo.size = 2; to_east(salvo.from_lon) = -10.0f; to_east(salvo.to_lon) = 10.0f;
        quiet.addEffects({salvo});
        CHECK(lit() > before + 50);
        ContactDisplayOptions options;
        options.gunfire = false;
        quiet.setContactDisplayOptions(options);
        CHECK(lit() == before);
    }
    return 0;
}
