#pragma once
#include "map_palette.hpp"
#include <QApplication>
#include <QColor>
#include <QPainter>
#include <QPalette>
#include <QPixmap>
#include <QProxyStyle>
#include <QString>
#include <array>

// The one place that defines the client's look. Every widget and the map read
// the current theme, so that it can be changed while playing.
struct Theme {
    const char* key;      // Stored in the settings.
    const char* name;     // Shown in the menu.
    MapColorScheme chart; // Map colors that belong to it.

    QColor window, field, alternate, raised, title, line, border;
    QColor text, quiet, disabled;
    QColor accent, accentText, selection, warning;
    // GR-005 affiliation colors on the map, and on the background of a list.
    QColor friendly, hostile, unknown, neutral;
    QColor listFriendly, listHostile, listUnknown, listNeutral;
    QColor ringRadar, ringSonar, ringGun, ringWeapon;
};

namespace theme {
inline const std::array<Theme, 3>& all() {
    static const std::array<Theme, 3> themes{{
        // Charcoal panels with bright blue accents. Rings: yellow surface radar,
        // green sonar and red weapons.
        {"cmo", "CMO Style", MapColorScheme::Cmo,
         "#3a3e43", "#2b2f33", "#32363a", "#54585c", "#5f6266", "#4a4e52", "#74787c",
         "#f2f2f2", "#c8ccd0", "#90959a",
         "#1e9ce4", "#04141e", "#176fa5", "#ff9a9a",
         {70, 185, 255}, {255, 75, 75}, {255, 226, 103}, {80, 220, 128},
         "#6cc4ff", "#ff8a8a", "#ffe267", "#6fe39a",
         "#f0e05a", "#46ff5a", "#e05a5a", "#e05a5a"},
        // Classic grey dialogs and white lists. Rings: yellow for active sensors
        // and red for weapons.
        {"harpoon", "Harpoon Style", MapColorScheme::Harpoon,
         "#c0c0c0", "#ffffff", "#f1f1f1", "#d6d3cc", "#a9adb5", "#a0a0a0", "#707070",
         "#000000", "#303030", "#666666",
         "#000080", "#ffffff", "#000080", "#a00000",
         {170, 222, 255}, {255, 90, 90}, {255, 236, 90}, {120, 240, 140},
         "#0000be", "#be0000", "#7a5600", "#006e00",
         "#ffff3c", "#ffff3c", "#ff5050", "#ff5050"},
        // The first dark look of version 2.5.
        {"night", "Night", MapColorScheme::Night,
         "#161f24", "#10171b", "#141c21", "#243138", "#1d282e", "#28343a", "#3a4b53",
         "#dce5e8", "#9aaab1", "#6f7f87",
         "#7cc7f5", "#0c1a22", "#2f5a74", "#ff7a7a",
         {70, 185, 255}, {255, 75, 75}, {255, 226, 103}, {80, 220, 128},
         {70, 185, 255}, "#ff6b6b", {255, 226, 103}, {80, 220, 128},
         "#cdd8dd", "#50ff78", "#deb894", "#f0954c"},
    }};
    return themes;
}

inline const Theme*& active() {
    static const Theme* theme = &all().front();
    return theme;
}
inline const Theme& current() { return *active(); }

inline const Theme& find(const QString& key) {
    for (const Theme& theme : all())
        if (key == QLatin1String(theme.key)) return theme;
    return all().front();
}

// Fills @name with a color of the current theme.
inline QString styled(QString css) {
    const Theme& t = current();
    // "Accent text" comes before "accent" because one name contains the other.
    const std::pair<const char*, QColor> names[] = {
        {"@window", t.window}, {"@field", t.field}, {"@raised", t.raised}, {"@title", t.title},
        {"@line", t.line}, {"@border", t.border}, {"@text", t.text}, {"@quiet", t.quiet},
        {"@disabled", t.disabled}, {"@accentText", t.accentText}, {"@accent", t.accent},
        {"@selection", t.selection}, {"@unitName", t.listFriendly},
        {"@warning", t.warning}};
    for (const auto& [name, color] : names) css.replace(QLatin1String(name), color.name());
    return css;
}

inline QString stateButton(const QString& background, const QString& text) {
    return styled(QString("QPushButton { background: %1; color: %2; border: 1px solid @border; border-radius: 3px; font-weight: bold; }"
                          "QPushButton:hover:enabled { border-color: @accent; }").arg(background, text));
}
inline QString stateActive() { return stateButton("@accent", "@accentText"); }
inline QString stateIntermittent() { return stateButton("#e3b04b", "#1a1408"); }
inline QString statePassive() { return stateButton("@raised", "@text"); }
inline QString stateFixed() { return stateButton("@window", "@quiet"); }

// Fusion looks the same on Windows, macOS and Linux and follows the palette.
// Its own panel title buttons vanish on mid-grey, so draw them in the text color.
class ClientStyle : public QProxyStyle {
public:
    ClientStyle() : QProxyStyle("Fusion") {}
    QIcon standardIcon(StandardPixmap which, const QStyleOption* option, const QWidget* widget) const override {
        const bool close = which == SP_TitleBarCloseButton || which == SP_DockWidgetCloseButton;
        if (!close && which != SP_TitleBarNormalButton) return QProxyStyle::standardIcon(which, option, widget);
        QPixmap pixmap(32, 32);
        pixmap.fill(Qt::transparent);
        QPainter p(&pixmap);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(current().text, 3.0));
        if (close) {
            p.drawLine(8, 8, 24, 24);
            p.drawLine(24, 8, 8, 24);
        } else {
            p.drawRect(6, 12, 14, 14);
            p.drawPolyline(QPolygonF({{12, 12}, {12, 6}, {26, 6}, {26, 20}, {20, 20}}));
        }
        return pixmap;
    }
};

inline void apply(QApplication& app, const Theme& t) {
    active() = &t;
    QPalette p;
    p.setColor(QPalette::Window, t.window);
    p.setColor(QPalette::WindowText, t.text);
    p.setColor(QPalette::Base, t.field);
    p.setColor(QPalette::AlternateBase, t.alternate);
    p.setColor(QPalette::Text, t.text);
    p.setColor(QPalette::PlaceholderText, t.quiet);
    p.setColor(QPalette::Button, t.raised);
    p.setColor(QPalette::ButtonText, t.text);
    p.setColor(QPalette::BrightText, t.warning);
    p.setColor(QPalette::ToolTipBase, t.raised);
    p.setColor(QPalette::ToolTipText, t.text);
    p.setColor(QPalette::Highlight, t.selection);
    p.setColor(QPalette::HighlightedText, Qt::white);
    p.setColor(QPalette::Link, t.accent);
    for (const auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText})
        p.setColor(QPalette::Disabled, role, t.disabled);
    p.setColor(QPalette::Disabled, QPalette::Highlight, t.border);
    p.setColor(QPalette::Disabled, QPalette::Light, t.window); // No embossed edge on disabled text.
    app.setStyle(new ClientStyle); // A new one also redraws the title buttons.
    app.setPalette(p);
    app.setStyleSheet(styled(
        "QMenuBar { background: @window; }"
        "QMenuBar::item { padding: 5px 10px; background: transparent; }"
        "QMenuBar::item:selected { background: @selection; color: white; }"
        "QToolTip { background: @raised; color: @text; border: 1px solid @border; padding: 3px; }"
        "QDockWidget::title { background: @title; padding: 6px 8px; }"
        "QHeaderView::section { background: @title; color: @text; border: 0;"
        " border-bottom: 1px solid @border; padding: 4px 6px; }"
        "QTableWidget { gridline-color: @line; border: 1px solid @line; }"
        "QCheckBox::indicator, QListView::indicator { width: 13px; height: 13px; border: 1px solid @quiet; border-radius: 2px; background: @field; }"
        "QCheckBox::indicator:checked, QListView::indicator:checked { border-color: @accent; background: @accent; }"
        "QCheckBox::indicator:disabled { border-color: @disabled; }"
        "QCheckBox::indicator:checked:disabled { background: @disabled; }"
        "#SectionBar { background: @title; border-bottom: 1px solid @line; }"
        "#SectionToggle { background: transparent; color: @text; border: 0; padding: 6px 4px; font-weight: bold; }"
        "#SectionToggle:hover, #SectionPopOut:hover { background: @selection; color: white; }"
        "#SectionPopOut { background: transparent; border: 0; padding: 3px; }"
        "#SectionSummary { color: @text; }"
        "#UnitName { color: @unitName; font-weight: bold; }"
        "#UnitFact { color: @quiet; }"
        "#UnitWarning { color: @warning; font-weight: bold; }"
        "#HullBar { background: @field; border: 1px solid @border; max-height: 10px; }"
        "#HullBar::chunk { background: #2e9e3e; }"
        "#HullBar[state=\"damaged\"]::chunk { background: #d29922; }"
        "#HullBar[state=\"critical\"]::chunk { background: #d04040; }"
        "QMainWindow::separator { background: @line; width: 4px; height: 4px; }"
        "QMainWindow::separator:hover { background: @accent; }"));
}
}
