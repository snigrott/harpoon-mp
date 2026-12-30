#pragma once
// GR-095: "Sail the Shipping Lane" for a ship, in the game and in the Scenario Editor.
#include "scenario_shipping.hpp"
#include <QMenu>
#include <functional>

namespace lane_menu {

using Way = std::vector<SeaUse::Point>;
inline constexpr double REACH_NM = 100.0;

// Adds nothing when no lane is near. `coast` may read the coastline first and gives nullptr without one.
// `sail` gets the way with the ship itself as its first point, or an empty one when land is between.
inline void add(QMenu& menu, const SeaUse* use, SeaUse::Point ship, std::function<const Coastline*()> coast, std::function<void(const Way&)> sail) {
    if (!use) return;
    const auto lane = use->nearest(ship);
    if (lane.nm > REACH_NM) return;
    auto* sub = menu.addMenu("Sail the Shipping Lane");
    for (const bool forward : {true, false}) {
        const auto& line = use->lanes[lane.lane].line;
        const double course = SeaUse::bearing(line[lane.leg], line[lane.leg + 1]) + (forward ? 0.0 : 180.0);
        static constexpr const char* Ways[] = {"North", "Northeast", "East", "Southeast", "South", "Southwest", "West", "Northwest"};
        const std::string port = scenario_shipping::leads_to(*use, lane, forward, 1);
        const QString text = QString(Ways[static_cast<int>(std::lround(course / 45.0)) % 8]) + (port.empty() ? QString() : ", Toward " + QString::fromStdString(port));
        QObject::connect(sub->addAction(text), &QAction::triggered, sub, [use, ship, lane, forward, coast, sail] {
            if (const Coastline* land = coast()) sail(scenario_shipping::along({*use, *land, nullptr}, ship, lane, forward, 1));
        });
    }
}

} // namespace lane_menu
