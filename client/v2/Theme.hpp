#pragma once
#include "map_palette.hpp"
#include <QApplication>
#include <QColor>
#include <QPainter>
#include <QPalette>
#include <QPixmap>
#include <QProxyStyle>
#include <QString>
#include <QStringList>
#include <QStyleOption>
#include <array>
#include <cmath>
#include <optional>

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
    bool classic = false; // Bevelled controls, the font of the time and the windows of Harpoon Classic.
};

// What is drawn on the map has to stand out from the chart, not from the panels.
struct MapInks {
    QColor friendly, hostile, unknown, neutral; // Lines, letters and the frames of symbols.
    QColor ringRadar, ringSonar, ringGun, ringWeapon;
    QColor line, edge;                          // Tools and scale; the edge or box that sets letters off.
    QColor warning;                             // A tool that asks for something impossible.
    bool light = false;                         // The chart is light, so these are dark.
};

namespace theme {
inline double luminance(const QColor& c) { // Relative, as in WCAG.
    const auto part = [](double v) { return v <= 0.03928 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
    return 0.2126 * part(c.redF()) + 0.7152 * part(c.greenF()) + 0.0722 * part(c.blueF());
}

inline const std::array<Theme, 3>& all() {
    static const std::array<Theme, 3> themes{{
        // Charcoal panels with bright blue accents. Rings: yellow surface radar,
        // green sonar and red weapons.
        {"cmo", "CMO Style", MapColorScheme::Cmo,
         "#3a3e43", "#1f2225", "#282b2f", "#54585c", "#5f6266", "#4a4e52", "#74787c",
         "#f2f2f2", "#c8ccd0", "#90959a",
         "#1e9ce4", "#04141e", "#176fa5", "#ff9a9a",
         {70, 185, 255}, {255, 75, 75}, {255, 226, 103}, {80, 220, 128},
         "#6cc4ff", "#ff8a8a", "#ffe267", "#6fe39a",
         "#f0e05a", "#46ff5a", "#e05a5a", "#e05a5a"},
        // The first dark look of version 2.5.
        {"night", "Night", MapColorScheme::Night,
         "#1b262c", "#0b1013", "#11181c", "#243138", "#1d282e", "#28343a", "#3a4b53",
         "#dce5e8", "#9aaab1", "#6f7f87",
         "#7cc7f5", "#0c1a22", "#2f5a74", "#ff7a7a",
         {70, 185, 255}, {255, 75, 75}, {255, 226, 103}, {80, 220, 128},
         {70, 185, 255}, "#ff6b6b", {255, 226, 103}, {80, 220, 128},
         "#cdd8dd", "#50ff78", "#deb894", "#f0954c"},
        // The Windows editions of the nineties: grey bevels, pale blue title bars, black
        // letters and dark units on a cyan sea.
        {"classic", "Harpoon Classic", MapColorScheme::Classic,
         "#c0c0c0", "#ffffff", "#f4f4f4", "#c0c0c0", "#a6caf0", "#808080", "#404040",
         "#000000", "#303030", "#6a6a6a",
         "#000080", "#ffffff", "#000080", "#a00000",
         "#000080", "#c00000", "#6b3a00", "#00591c",
         "#000080", "#b00000", "#6b3a00", "#00591c",
         "#5a5a00", "#007a00", "#a03000", "#c00000", true},
    }};
    return themes;
}

inline const Theme*& active() {
    static const Theme* theme = &all().front();
    return theme;
}
inline const Theme& current() { return *active(); }

inline const Theme& find(const QString& key) {
    // Harpoon Style gave way to Harpoon Classic (2026-12-29).
    const QString wanted = key == QLatin1String("harpoon") ? QStringLiteral("classic") : key;
    for (const Theme& theme : all())
        if (wanted == QLatin1String(theme.key)) return theme;
    return all().front();
}

// The theme's own colors on a dark sea, dark ones on a light sea. Classic has only dark ones of
// its own, so on a dark sea it borrows those of the default theme.
inline MapInks inks(const QColor& sea) {
    const Theme& t = current().classic ? all().front() : current();
    if (luminance(sea) < 0.5)
        return {t.friendly, t.hostile, t.unknown, t.neutral, t.ringRadar, t.ringSonar, t.ringGun, t.ringWeapon, Qt::white, QColor(6, 14, 19, 215), t.warning, false};
    return {"#000080", "#c00000", "#6b3a00", "#00591c", "#5a5a00", "#007a00", "#a03000", "#c00000", Qt::black, QColor(225, 245, 250, 220), "#a00000", true};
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
    if (current().classic)
        return styled(QString("QPushButton { background: %1; color: %2; border: 2px outset #e0e0e0; font-weight: bold; }"
                              "QPushButton:pressed { border-style: inset; }").arg(background, text));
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
    ClientStyle() : QProxyStyle(current().classic ? "Windows" : "Fusion") {}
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
    // Fusion draws the edge of a field a little darker than the panel. On dark panels nobody sees that.
    void drawPrimitive(PrimitiveElement which, const QStyleOption* option, QPainter* p, const QWidget* widget) const override {
        QProxyStyle::drawPrimitive(which, option, p, widget);
        if (which == PE_FrameLineEdit) outline(p, *option);
    }
    void drawComplexControl(ComplexControl which, const QStyleOptionComplex* option, QPainter* p, const QWidget* widget) const override {
        QProxyStyle::drawComplexControl(which, option, p, widget);
        const auto* spin = qstyleoption_cast<const QStyleOptionSpinBox*>(option);
        const auto* combo = qstyleoption_cast<const QStyleOptionComboBox*>(option);
        if ((which == CC_SpinBox && spin && spin->frame) || (which == CC_ComboBox && combo && combo->frame)) outline(p, *option);
    }

private:
    static void outline(QPainter* p, const QStyleOption& option) {
        if (current().classic) return; // It has its bevels.
        const bool on = option.state & State_Enabled, focus = option.state & State_HasFocus;
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        p->setBrush(Qt::NoBrush);
        p->setPen(QPen(!on ? current().border : focus ? current().accent : current().disabled, 1.0));
        p->drawRoundedRect(QRectF(option.rect).adjusted(0.5, 0.5, -0.5, -0.5), 2.0, 2.0);
        p->restore();
    }
};

// MS Sans Serif where the system has it, or else its nearest relative. None is shipped with the game.
inline void applyFont(QApplication& app, const Theme& t) {
    static std::optional<QFont> usual; // Set once Classic has been used, to go back to.
    if (t.classic) {
        if (!usual) usual = app.font();
        QFont font = *usual;
        font.setFamilies({"MS Sans Serif", "Microsoft Sans Serif", "Geneva", "Arial", "Liberation Sans", "Helvetica"});
        app.setFont(font);
    } else if (usual) app.setFont(*usual);
}

// Only what differs from the common sheet below.
inline QString classicSheet() {
    return "QMenuBar { background: white; border-bottom: 1px solid black; }"
           "QMenuBar::item { padding: 3px 8px; }"
           "QMenu { background: white; border: 1px solid black; }"
           "QMenu::item:selected { background: @selection; color: white; }"
           "QMenu::item:disabled { color: @disabled; }"
           "QDockWidget { font-weight: bold; }"
           "QDockWidget::title { background: @title; padding: 3px 6px; border: 1px solid black; text-align: center; }"
           "QHeaderView::section { background: @window; border: 2px outset #e0e0e0; padding: 2px 4px; }"
           "QToolBar { background: @window; border-bottom: 1px solid @line; spacing: 2px; padding: 2px; }"
           "QStatusBar { background: @window; border-top: 1px solid @line; }"
           "#ClassicBar { background: @title; border: 1px solid black; }"
           "#ClassicBar QLabel { font-weight: bold; }"
           "#ZoomBox { background: white; color: black; border: 1px solid black; padding: 0; }"
           "#ZoomBox:checked { background: #6b6b2a; color: white; }"
           "#TimeRate { background: white; color: black; border: 1px solid black; padding: 2px; }"
           "#TimeRate:checked { background: #6b6b2a; color: white; }"
           "#NavPad { background: #c0c0c0; }"
           "#NavButton { background: black; color: #00ff00; border: 2px outset #a0a000; font-weight: bold; font-size: 17px; padding: 0; }"
           "#NavButton:pressed { border-style: inset; }"
           "#ClassicReport { background: @window; border: 2px inset #e0e0e0; padding: 6px; }"
           "#CommandButton { padding: 2px 9px; min-width: 40px; }";
}

// Classic has the plain boxes with a tick of its style.
inline QString checkBoxes() {
    return "QCheckBox::indicator, QListView::indicator { width: 13px; height: 13px; border: 1px solid @quiet; border-radius: 2px; background: @field; }"
           "QCheckBox::indicator:checked, QListView::indicator:checked { border-color: @accent; background: @accent; }"
           "QCheckBox::indicator:disabled { border-color: @disabled; }"
           "QCheckBox::indicator:checked:disabled { background: @disabled; }";
}

inline void apply(QApplication& app, const Theme& t) {
    active() = &t;
    applyFont(app, t);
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
    if (t.classic) { // The bevels.
        p.setColor(QPalette::Light, Qt::white);
        p.setColor(QPalette::Midlight, "#dfdfdf");
        p.setColor(QPalette::Mid, "#a0a0a0");
        p.setColor(QPalette::Dark, "#808080");
        p.setColor(QPalette::Shadow, Qt::black);
    }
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
        "QPlainTextEdit, QTextEdit { border: 1px solid @disabled; }"
        "QTableWidget { gridline-color: @line; border: 1px solid @line; }"
        "#SectionBar { background: @title; border-bottom: 1px solid @line; }"
        "#SectionToggle { background: transparent; color: @text; border: 0; padding: 6px 4px; font-weight: bold; }"
        "#SectionToggle:hover, #SectionPopOut:hover { background: @selection; color: white; }"
        "#SectionPopOut { background: transparent; border: 0; padding: 3px; }"
        "#SectionSummary { color: @text; }"
        "#UnitName { color: @unitName; font-weight: bold; }"
        "#UnitFact { color: @quiet; }"
        "#UnitWarning { color: @warning; font-weight: bold; }"
        "#TimeRate { background: @raised; color: @text; border: 1px solid @border; border-radius: 3px; padding: 3px 6px; }"
        "#TimeRate:hover { border-color: @accent; }"
        "#TimeRate:checked { background: @accent; color: @accentText; font-weight: bold; }"
        "#HullBar { background: @field; border: 1px solid @border; max-height: 10px; }"
        "#HullBar::chunk { background: #2e9e3e; }"
        "#HullBar[state=\"damaged\"]::chunk { background: #d29922; }"
        "#HullBar[state=\"critical\"]::chunk { background: #d04040; }"
        "QMainWindow::separator { background: @line; width: 4px; height: 4px; }"
        "QMainWindow::separator:hover { background: @accent; }") + styled(t.classic ? classicSheet() : checkBoxes()));
}
}
