#include "TacticalPlotWidget.hpp"
#include <QApplication>
#include <QMouseEvent>
#include <cmath>
#include <cstdio>
#include <vector>

// Drives the map with mouse events, as a player would.
#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "Failed: %s (line %d)\n", #expr, __LINE__); return 1; } } while (false)

namespace {
void send(QWidget& w, QEvent::Type type, const QPointF& at, Qt::MouseButton button, Qt::MouseButtons held) {
    QMouseEvent event(type, at, w.mapToGlobal(at), button, held, Qt::NoModifier);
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
    contact.id = 77; contact.solution = ContactSolution::RadarTrack; contact.x_nm = 20.0f;
    map.setWorldState(picture, DisplayHistory{});
    map.centerOn({0.0, 0.0});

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
    CHECK(courses.size() == 1 && std::abs(courses[0].x()) < 0.3 && std::abs(courses[0].y() - 20.0) < 0.3);
    // Letting go on a contact aims at the contact itself.
    press(map, ship); move(map, target + QPointF(6, 5)); release(map, target + QPointF(6, 5));
    CHECK(courses.size() == 2 && std::abs(courses[1].x() - 20.0) < 0.01 && std::abs(courses[1].y()) < 0.01);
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

    // God Mode is read-only.
    map.setDebugView(true);
    press(map, ship + QPointF(100, 0)); move(map, ship); release(map, ship);
    CHECK(courses.size() == 2 && activated.size() == 1);
    return 0;
}
