#pragma once
// GR-034: what the player can do with one point of a route. Used on the map of the
// game and of the scenario editor.
#include "game_route.hpp"

#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QLabel>
#include <QMenu>
#include <QSpinBox>
#include <functional>

namespace route_editor {

// Asks what the unit is to do at a point. False when nothing was changed.
inline bool askOrders(QWidget* parent, const TrackState& unit, int number, RouteOrders& orders) {
    constexpr double FEET = 1.0 / 0.3048;
    QDialog dialog(parent);
    dialog.setWindowTitle(QString("Waypoint %1").arg(number));
    auto* form = new QFormLayout(&dialog);
    auto* about = new QLabel("Carried out when the unit gets there. What is left unchanged stays as it is.", &dialog);
    about->setWordWrap(true);
    form->addRow(about);

    // The value below the lowest means that nothing is ordered.
    auto* speed = new QDoubleSpinBox(&dialog);
    speed->setDecimals(0); speed->setSingleStep(1.0); speed->setSuffix(" kt");
    speed->setRange(-1.0, unit.is_aircraft ? 1000.0 : 60.0);
    speed->setSpecialValueText("Unchanged");
    speed->setValue(orders.set_speed ? orders.speed_kts : -1.0);
    form->addRow("Speed", speed);

    const bool layered = unit.is_aircraft || unit.is_submarine;
    const bool feet = unit.is_aircraft != 0;
    auto* height = new QDoubleSpinBox(&dialog);
    height->setDecimals(0); height->setSingleStep(feet ? 100.0 : 10.0); height->setSuffix(feet ? " ft" : " m");
    const bool limits = unit.elevation_controllable != 0;
    height->setRange(-1.0, feet ? (limits ? unit.max_elevation_m * FEET : 60000.0) : limits ? -unit.min_elevation_m : 900.0);
    height->setSpecialValueText("Unchanged");
    height->setValue(!orders.set_elevation ? -1.0 : feet ? orders.elevation_m * FEET : -orders.elevation_m);
    if (layered) form->addRow(feet ? "Altitude" : "Depth", height);
    else height->hide();

    const auto mode = [&](const QString& name, EmconModeOrder now, SensorFamily family) {
        auto* box = new QComboBox(&dialog);
        box->addItems({"Unchanged", "Active", "Passive", "Intermittent", "Follow its mission or side"}); // As in EmconModeOrder.
        box->setCurrentIndex(static_cast<int>(now));
        box->setToolTip("Counts above what its mission and side say, from this point on. Follow goes back to them.");
        bool fitted = unit.sensor_count == 0; // The scenario editor does not know.
        for (size_t i = 0; i < unit.sensor_count; ++i)
            fitted = fitted || (unit.sensors[i].family == family && unit.sensors[i].controllable);
        box->setEnabled(fitted || now != EmconModeOrder::Preserve);
        form->addRow(name, box);
        return box;
    };
    auto* radar = mode("Radar", orders.radar, SensorFamily::Radar);
    auto* sonar = mode("Active sonar", orders.sonar, SensorFamily::Sonar);

    auto* hold = new QSpinBox(&dialog);
    hold->setRange(0, game_route::MAX_HOLD_MIN);
    hold->setSingleStep(5);
    hold->setSuffix(" min");
    hold->setSpecialValueText("No");
    hold->setValue(orders.hold_min);
    hold->setToolTip("Circles the point for this long. With a speed of 0 it lies still instead, then takes up its former speed.");
    form->addRow("Hold there", hold);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    form->addRow(buttons);
    if (dialog.exec() != QDialog::Accepted) return false;

    RouteOrders chosen;
    if (speed->value() >= 0.0) { chosen.set_speed = 1; chosen.speed_kts = static_cast<float>(speed->value()); }
    if (layered && height->value() >= 0.0) {
        chosen.set_elevation = 1;
        chosen.elevation_m = static_cast<float>(feet ? height->value() / FEET : -height->value());
    }
    chosen.radar = static_cast<EmconModeOrder>(radar->currentIndex());
    chosen.sonar = static_cast<EmconModeOrder>(sonar->currentIndex());
    chosen.hold_min = static_cast<uint16_t>(hold->value());
    if (game_route::same(chosen, orders)) return false;
    orders = chosen;
    return true;
}

inline void askOrders(QWidget* parent, const TrackState& unit, size_t index, const std::function<void(const RoutePacket&)>& send) {
    RoutePacket route = game_route::from_track(unit);
    if (index >= route.count) return;
    RouteOrders orders = route.orders[index];
    if (!askOrders(parent, unit, static_cast<int>(index) + 1, orders)) return;
    route.orders[index] = orders;
    route.edit = 1;
    send(route);
}

inline void addRepeatItem(QMenu& menu, const TrackState& unit, const std::function<void(const RoutePacket&)>& send) {
    RoutePacket route = game_route::from_track(unit);
    QAction* repeat = menu.addAction("Repeat Route");
    repeat->setCheckable(true);
    repeat->setChecked(route.loop);
    repeat->setEnabled(game_route::can_repeat(route));
    QObject::connect(repeat, &QAction::triggered, &menu, [route, send](bool on) mutable {
        route.edit = 1;
        route.loop = on ? 1 : 0;
        send(route);
    });
}

// unit is copied: the picture it comes from is replaced while the menu is open.
inline void showMenu(QWidget* parent, const TrackState& unit, size_t index, const QPoint& at, bool allowed,
                     const std::function<void(const RoutePacket&)>& send, const std::function<void(const RoutePacket&)>& draw) {
    const RoutePacket route = game_route::from_track(unit);
    if (index >= route.count) return;
    QMenu menu(parent);
    menu.addAction(QString("Waypoint %1").arg(index + 1))->setEnabled(false);
    menu.addSeparator();
    QObject::connect(menu.addAction("Orders Here…"), &QAction::triggered, parent, [&] { askOrders(parent, unit, index, send); });
    QObject::connect(menu.addAction("Redraw Route From Here"), &QAction::triggered, parent, [&] {
        RoutePacket kept = route;
        kept.count = static_cast<uint8_t>(index + 1);
        kept.loop = 0;
        draw(kept);
    });
    QObject::connect(menu.addAction("Delete Waypoint"), &QAction::triggered, parent, [&] {
        RoutePacket rest = route;
        rest.edit = 1;
        game_route::erase(rest, index);
        send(rest);
    });
    menu.addSeparator();
    addRepeatItem(menu, unit, send);
    QObject::connect(menu.addAction("Clear Route"), &QAction::triggered, parent, [&] {
        RoutePacket none;
        none.controlled_id = route.controlled_id;
        send(none);
    });
    if (!allowed) for (QAction* action : menu.actions()) action->setEnabled(false);
    menu.exec(at);
}

} // namespace route_editor
