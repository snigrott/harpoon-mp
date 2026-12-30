#pragma once

#include <QComboBox>
#include <QString>
#include <nlohmann/json.hpp>
#include <string>

// GR-104: boxes to choose how BLUE and RED play. styles: as game_strategy::Catalog::style_list() gives them.
// The first entry is what the scenario says, with nothing as its data. playing: the style in the game that is going on, if it is this scenario.
namespace style_choice {
inline QString text(const nlohmann::json& style, const char* key) {
    return style.is_object() && style.contains(key) && style[key].is_string() ? QString::fromStdString(style[key].get<std::string>()) : QString();
}
inline QString of_scenario(const nlohmann::json& scenario, const char* side) {
    return scenario.is_object() && scenario.contains("styles") ? text(scenario["styles"], side) : QString();
}
// Leaves a choice alone while the scenario stays the same.
inline void fill(QComboBox* box, const nlohmann::json& styles, const nlohmann::json& scenario, const char* side, const QString& playing = {}) {
    const QString file = text(scenario, "file"), chosen = box->property("file").toString() == file ? box->currentData().toString() : playing;
    box->clear();
    box->setProperty("file", file);
    if (styles.is_array() && !styles.empty()) {
        QString usual = of_scenario(scenario, side);
        if (usual.isEmpty()) usual = text(styles.front(), "key");
        for (const auto& style : styles) {
            if (text(style, "key") != usual) continue;
            box->addItem(text(style, "name") + " (this scenario)", QString());
            box->setItemData(0, text(style, "summary"), Qt::ToolTipRole);
        }
        for (const auto& style : styles) {
            if (text(style, "key") == usual) continue;
            box->addItem(text(style, "name"), text(style, "key"));
            box->setItemData(box->count() - 1, text(style, "summary"), Qt::ToolTipRole);
        }
    }
    const int at = box->findData(chosen);
    box->setCurrentIndex(at > 0 ? at : 0);
    box->setEnabled(box->count() > 1);
    box->setToolTip("How this side plays: its rules of engagement, for the computer and for a player's units until the player changes them.\nEverybody in the game sees it.");
    box->setSizeAdjustPolicy(QComboBox::AdjustToContents);
}
}
