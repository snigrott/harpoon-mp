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
#include <QGridLayout>
#include <QMenu>
#include <QPushButton>
#include <QScrollArea>
#include <QVBoxLayout>
#include <QSpinBox>
#include <array>
#include <functional>
#include <string>

namespace route_editor {

// Every rule of engagement (GR-029) that a point can change.
inline void askRules(QWidget* parent, int number, RouteOrders& orders) {
    QDialog dialog(parent);
    dialog.setWindowTitle(QString("Waypoint %1 — Rules of Engagement").arg(number));
    dialog.resize(460, 600);
    auto* layout = new QVBoxLayout(&dialog);
    auto* about = new QLabel("From this waypoint on, above what its mission and side say. Follow goes back to them.", &dialog);
    about->setWordWrap(true);
    layout->addWidget(about);
    auto* page = new QWidget;
    auto* grid = new QGridLayout(page);
    std::array<QComboBox*, DOCTRINE_FIELDS> boxes{};
    std::string group;
    int row = 0;
    for (size_t i = 0; i < DOCTRINE_FIELDS; ++i) {
        if (!(game_route::RULE_FIELDS & (1u << i))) continue;
        const auto& field = game_doctrine::fields()[i];
        if (group != field.group) { group = field.group; grid->addWidget(new QLabel(QString("<b>%1</b>").arg(field.group), page), row++, 0, 1, 2); }
        auto* box = boxes[i] = new QComboBox(page);
        box->addItem("Unchanged", -1);
        for (int v = field.min; v <= field.max; v += field.step)
            box->addItem(QString::fromStdString(game_doctrine::text(static_cast<DoctrineField>(i), static_cast<uint8_t>(v))), v);
        box->addItem("Follow its mission or side", -2);
        box->setCurrentIndex(box->findData(orders.rules_follow & (1u << i) ? -2 : orders.rules_set & (1u << i) ? int(orders.rules.value[i]) : -1));
        grid->addWidget(new QLabel(field.label, page), row, 0);
        grid->addWidget(box, row++, 1);
    }
    auto* scroll = new QScrollArea(&dialog);
    scroll->setWidgetResizable(true);
    scroll->setWidget(page);
    layout->addWidget(scroll);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(buttons);
    if (dialog.exec() != QDialog::Accepted) return;
    orders.rules_set = orders.rules_follow = 0;
    orders.rules = Doctrine{};
    for (size_t i = 0; i < DOCTRINE_FIELDS; ++i) {
        const int value = boxes[i] ? boxes[i]->currentData().toInt() : -1;
        if (value == -2) orders.rules_follow = orders.rules_follow | 1u << i;
        if (value >= 0) { orders.rules_set = orders.rules_set | 1u << i; orders.rules.value[i] = static_cast<uint8_t>(value); }
    }
}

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

    // Weapon control for every kind of target at once; the button has each on its own.
    RouteOrders rules = orders;
    auto* weapons = new QComboBox(&dialog);
    weapons->addItems({"Unchanged", "Hold", "Tight", "Free", "Follow its mission or side", "Different for each target"});
    weapons->setToolTip("Whom automatic weapons may fire at from here on. Tight: known enemies only. Free: anyone not marked friendly or neutral.");
    auto* more = new QPushButton(&dialog);
    const auto showRules = [&] {
        const size_t air = static_cast<size_t>(DoctrineField::WeaponsAir);
        const uint32_t given = (rules.rules_set | rules.rules_follow) & game_route::WEAPON_CONTROL;
        const bool alike = rules.rules.value[air] == rules.rules.value[air + 1] && rules.rules.value[air] == rules.rules.value[air + 2];
        weapons->setCurrentIndex(!given ? 0 : (rules.rules_follow & game_route::WEAPON_CONTROL) == game_route::WEAPON_CONTROL ? 4
            : (rules.rules_set & game_route::WEAPON_CONTROL) == game_route::WEAPON_CONTROL && alike ? 1 + rules.rules.value[air] : 5);
        int count = 0;
        for (size_t i = 0; i < DOCTRINE_FIELDS; ++i) count += ((rules.rules_set | rules.rules_follow) >> i) & 1u;
        more->setText(count ? QString("All Rules (%1 changed)…").arg(count) : QString("All Rules…"));
    };
    showRules();
    QObject::connect(weapons, qOverload<int>(&QComboBox::activated), &dialog, [&](int index) {
        if (index == 5) { askRules(&dialog, number, rules); return showRules(); }
        rules.rules_set = rules.rules_set & ~game_route::WEAPON_CONTROL;
        rules.rules_follow = rules.rules_follow & ~game_route::WEAPON_CONTROL;
        if (index == 4) rules.rules_follow = rules.rules_follow | game_route::WEAPON_CONTROL;
        else if (index > 0) { rules.rules_set = rules.rules_set | game_route::WEAPON_CONTROL; rules.rules.set_weapon_control(static_cast<WeaponControlStatus>(index - 1)); }
        showRules();
    });
    QObject::connect(more, &QPushButton::clicked, &dialog, [&] { askRules(&dialog, number, rules); showRules(); });
    form->addRow("Weapons", weapons);
    form->addRow("", more);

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
    chosen.rules_set = rules.rules_set; chosen.rules_follow = rules.rules_follow; chosen.rules = rules.rules;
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
