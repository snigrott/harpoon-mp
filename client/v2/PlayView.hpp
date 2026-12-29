#pragma once

#include <QSettings>
#include <QString>
#include <algorithm>

// Simple and Advanced Controls: how much of the client a player sees. Simple only hides
// controls. It never changes an order or a rule, so both kinds of player can meet in one game.
namespace play_view {
inline const QString KEY = QStringLiteral("view/controls");

// Before the client writes anything else: somebody new starts with Simple, and somebody who
// has played before keeps what they know. The database editor alone does not count as playing.
inline void settle(QSettings& settings) {
    if (settings.contains(KEY)) return;
    const auto keys = settings.allKeys();
    const bool played = std::any_of(keys.begin(), keys.end(), [](const QString& key) { return !key.startsWith("database/"); });
    settings.setValue(KEY, played ? "advanced" : "simple");
}
inline bool simple(const QSettings& settings) { return settings.value(KEY).toString() == "simple"; }
inline void store(QSettings& settings, bool simple) { settings.setValue(KEY, simple ? "simple" : "advanced"); }

// The game's own tutorials always start with Simple, whatever the player chose.
inline bool tutorial(const QString& scenarioFile) { return scenarioFile.section('/', -1).startsWith("tutorial_"); }
inline bool starts_simple(const QSettings& settings, const QString& scenarioFile) { return tutorial(scenarioFile) || simple(settings); }
}
