#include "Theme.hpp"
#include "TimeButtons.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>

// Every theme must stay readable: WCAG contrast of the color pairs it uses.
namespace {
int failures = 0;

double luminance(const QColor& c) {
    const auto part = [](double v) { return v <= 0.03928 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
    return 0.2126 * part(c.redF()) + 0.7152 * part(c.greenF()) + 0.0722 * part(c.blueF());
}
void readable(const Theme& t, const char* what, const QColor& ink, const QColor& paper, double least) {
    const double a = luminance(ink), b = luminance(paper);
    const double contrast = (std::max(a, b) + 0.05) / (std::min(a, b) + 0.05);
    if (contrast >= least) return;
    std::fprintf(stderr, "%s: %s has contrast %.2f, needs %.1f\n", t.name, what, contrast, least);
    ++failures;
}
void check(bool ok, const char* what) {
    if (!ok) { std::fprintf(stderr, "Failed: %s\n", what); ++failures; }
}
}

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    const MapPalette palette;
    for (const Theme& t : theme::all()) {
        theme::apply(app, t);
        for (const QColor& paper : {t.window, t.field, t.alternate, t.raised, t.title}) readable(t, "text", t.text, paper, 4.5);
        readable(t, "quiet text", t.quiet, t.window, 4.5);
        readable(t, "disabled text", t.disabled, t.window, 2.0);
        readable(t, "warning", t.warning, t.window, 4.5);
        readable(t, "active button", t.accentText, t.accent, 4.5);
        readable(t, "selected row", Qt::white, t.selection, 4.5);
        for (const QColor& paper : {t.field, t.alternate}) {
            readable(t, "friendly in lists", t.listFriendly, paper, 4.5);
            readable(t, "hostile in lists", t.listHostile, paper, 4.5);
            readable(t, "unknown in lists", t.listUnknown, paper, 4.5);
            readable(t, "neutral in lists", t.listNeutral, paper, 4.5);
        }
        const MapPalette::Chart* chart = palette.chart(t.chart);
        check(chart != nullptr, "each theme has a chart");
        if (!chart) continue;
        for (const auto& band : chart->depth) {
            const QColor sea(QString::fromStdString(band.color));
            const MapInks inks = theme::inks(QColor(QString::fromStdString(chart->depth.front().color)));
            for (const QColor& ink : {inks.friendly, inks.hostile, inks.unknown, inks.neutral, inks.line}) readable(t, "unit on the sea", ink, sea, 1.9);
            for (const QColor& ink : {inks.ringRadar, inks.ringSonar, inks.ringGun, inks.ringWeapon}) readable(t, "ring on the sea", ink, sea, 1.9);
        }
        // Any map goes with any theme, and the labels of the map tools have a box of the edge color.
        for (int scheme = 0; map_scheme_choice(scheme); ++scheme) {
            const QColor sea(QString::fromStdString(palette.depth_color(0.0, static_cast<MapColorScheme>(scheme))));
            const MapInks inks = theme::inks(sea);
            QColor box = inks.edge;
            box.setAlpha(255);
            readable(t, "tool label", inks.line, box, 7.0);
            readable(t, "tool warning", inks.warning, box, 4.5);
            for (const QColor& ink : {inks.friendly, inks.hostile, inks.unknown, inks.neutral, inks.line}) readable(t, "unit on any map", ink, sea, 1.9);
        }
        readable(t, "edge of an entry field", t.classic ? t.border : t.disabled, t.window, 3.0);
        // Applying one replaces every placeholder and changes the palette.
        theme::apply(app, t);
        check(&theme::current() == &t, "the applied theme is current");
        check(!app.styleSheet().contains('@'), "no unknown color name in the style sheet");
        check(app.palette().color(QPalette::Window) == t.window, "the palette follows the theme");
        // The buttons for the speed of time work alike in each theme.
        std::vector<int> asked;
        TimeButtons time([&](int rate) { asked.push_back(rate); }, nullptr);
        const auto buttons = time.findChildren<QToolButton*>("TimeRate");
        check(buttons.size() == static_cast<int>(GameClock::RATES.size()), "a button for each speed");
        for (QToolButton* button : buttons) button->click();
        check(asked == std::vector<int>(GameClock::RATES.begin() + 1, GameClock::RATES.end()), "a click asks for its speed, unless time runs so already");
        check(buttons.front()->isChecked() && !buttons.back()->isChecked(), "a click alone changes nothing");
        time.update(1, 30);
        check(buttons.back()->isChecked() && !buttons.front()->isChecked(), "the speed asked for is marked");
        check(&theme::find(t.key) == &t, "a theme is found by its key");
    }
    check(&theme::find("no such theme") == &theme::all().front(), "an unknown key gives the default");
    check(QString(theme::find("harpoon").key) == "classic", "Harpoon Style has become Harpoon Classic");
    check(QString(theme::all().front().key) == "cmo", "the CMO style is the default");
    return failures ? 1 : 0;
}
