#include "ContactSymbolRenderer.hpp"
#include "scenario_files.hpp"
#include <QGuiApplication>
#include <QImage>
#include <cstdio>
#include <cmath>
#include <cstdlib>
#include <vector>

static void check(bool ok, const char* message) {
    if (!ok) {
        std::fprintf(stderr, "Contact symbol: %s\n", message);
        std::abort();
    }
}

static QImage render(ContactAffiliation affiliation, PlatformDomain domain,
                     const QColor& fill, double radius = 16.0) {
    QImage image(64, 64, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QPen(Qt::magenta, 3.0));
    painter.setBrush(Qt::cyan);
    const QPen originalPen = painter.pen();
    const QBrush originalBrush = painter.brush();
    draw2525ContactSymbol(painter, QPointF(32, 32), radius, fill, affiliation, domain);
    check(painter.pen() == originalPen && painter.brush() == originalBrush,
          "renderer must restore painter state");
    check(!painter.hasClipping(), "renderer must restore clipping");
    painter.end();
    return image;
}

// Line symbols must show in both kinds of ink: what is behind them is light for dark ink, and the other way round.
static void check_line_contrast(const QColor& ink, const QColor& sea) {
    QImage image(64, 64, QImage::Format_ARGB32_Premultiplied);
    image.fill(sea);
    QPainter painter(&image);
    draw2525ContactSymbol(painter, QPointF(32, 32), 17.0, ink, ContactAffiliation::Friendly, PlatformDomain::Surface, "301202040000", true);
    painter.end();
    const QColor inside = image.pixelColor(32, 21); // Between the frame and the letters.
    check(std::abs(inside.lightnessF() - ink.lightnessF()) > 0.35, "a line symbol stands out from its inside");
}

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv); // The question mark is a letter.
    check_line_contrast(QColor(0, 0, 128), QColor(0, 255, 255));
    check_line_contrast(QColor(192, 0, 0), QColor(0, 255, 255));
    check_line_contrast(QColor(0, 89, 28), QColor(0, 255, 255));
    check_line_contrast(QColor(70, 185, 255), QColor(18, 48, 92));
    for (const auto who : {ContactAffiliation::Friendly, ContactAffiliation::Hostile, ContactAffiliation::Neutral, ContactAffiliation::Unknown})
        check(fill2525(who).lightnessF() > 0.7, "black shows on every fill for a light chart");
    const ContactAffiliation affiliations[] = {ContactAffiliation::Friendly,
        ContactAffiliation::Hostile, ContactAffiliation::Neutral, ContactAffiliation::Unknown};
    const QColor colors[] = {QColor(70,185,255), QColor(255,75,75),
        QColor(80,220,128), QColor(255,226,103)};
    const PlatformDomain domains[] = {PlatformDomain::Surface, PlatformDomain::Air,
        PlatformDomain::Subsurface, PlatformDomain::Unknown};
    for (int i = 0; i < 4; ++i) {
        for (auto domain : domains) {
            for (double radius : {12.0, 16.0}) {
                const auto picture = render(affiliations[i], domain, colors[i], radius);
                int fillPixels = 0, inkPixels = 0;
                for (int y = 0; y < picture.height(); ++y) {
                    for (int x = 0; x < picture.width(); ++x) {
                        const auto pixel = picture.pixelColor(x, y);
                        if (pixel == colors[i]) ++fillPixels;
                        if (pixel.alpha() > 170 && pixel.red() < 90 &&
                            pixel.green() < 90 && pixel.blue() < 90) ++inkPixels;
                    }
                }
                check(fillPixels > 5, "visible affiliation-color interior");
                check(inkPixels > 5, "visible contrasting outline and glyph");
                check(picture.pixelColor(0, 0).alpha() == 0, "outside remains transparent");
            }
        }
    }
    const auto air = contact2525Frame(ContactAffiliation::Friendly, PlatformDomain::Air);
    const auto sub = contact2525Frame(ContactAffiliation::Friendly, PlatformDomain::Subsurface);
    const auto surface = contact2525Frame(ContactAffiliation::Friendly, PlatformDomain::Surface);
    check(air != sub && air != surface && sub != surface, "domain frame shapes differ");
    check(render(ContactAffiliation::Hostile, PlatformDomain::Air, colors[1]) !=
          render(ContactAffiliation::Hostile, PlatformDomain::Subsurface, colors[1]),
          "air and subsurface symbols differ");
    const auto faded = render(ContactAffiliation::Friendly, PlatformDomain::Surface,
                              QColor(70,185,255,80));
    check(faded.pixelColor(37, 25).alpha() > 0 &&
          faded.pixelColor(37, 25).alpha() < 255, "historical fill remains translucent");
    // MIL-STD-2525: open below for the air, open above under water, closed otherwise.
    const auto closed = [](const QPainterPath& frame) {
        return frame.elementAt(0) == QPointF(frame.elementAt(frame.elementCount() - 1));
    };
    for (const auto affiliation : affiliations) {
        const auto above = contact2525Frame(affiliation, PlatformDomain::Air), below = contact2525Frame(affiliation, PlatformDomain::Subsurface);
        check(!closed(above) && !closed(below) && closed(contact2525Frame(affiliation, PlatformDomain::Surface)), "open and closed frames");
        check(above.elementAt(0).y > 0.0 && below.elementAt(0).y < 0.0, "side on which a frame is open");
    }
    // GR-005: every ship, submarine, aircraft and base in the database has a symbol of the standard,
    // in the frame of where it moves, and more exact than its general type.
    const auto draw = [&](const std::string& code, bool lines) {
        QImage image(64, 64, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        QPainter painter(&image);
        painter.setRenderHint(QPainter::Antialiasing);
        draw2525ContactSymbol(painter, QPointF(32, 32), 17.0, colors[1], ContactAffiliation::Hostile, PlatformDomain::Surface, code, lines);
        painter.end();
        return image;
    };
    const auto catalog = scenario_files::platforms(HARPOON_SOURCE_DIR);
    check(catalog.size() >= 51, "database found");
    for (const auto& [id, platform] : catalog) {
        (void)id;
        const std::string set = platform.domain == PlatformDomain::Air ? "01" : platform.domain == PlatformDomain::Land ? "20" :
            platform.domain == PlatformDomain::Subsurface ? "35" : "30";
        check(symbol2525::ICONS.count(platform.symbol.substr(0, 8)) == 1, (platform.name + ": symbol is in the standard").c_str());
        check(platform.symbol.substr(0, 2) == set, (platform.name + ": symbol set").c_str());
        for (size_t sector = 1; platform.symbol.size() == 12 && sector <= 2; ++sector)
            if (const auto modifier = platform.symbol.substr(6 + 2 * sector, 2); modifier != "00")
                check(symbol2525::ICONS.count(set + "/" + std::to_string(sector) + "/" + modifier) == 1, (platform.name + ": modifier").c_str());
        check(platform.symbol != game_map_symbol::COMBATANT && platform.symbol != game_map_symbol::SUBMARINE && platform.symbol != game_map_symbol::FIXED_WING,
              (platform.name + ": has a symbol of its own").c_str());
    }
    // What contacts are shown as on the way there. Each step looks different, filled and as lines.
    namespace code = game_map_symbol;
    const std::string steps[] = {"", code::COMBATANT, code::MERCHANT, "30120202", "30120204", code::POSSIBLE_CONTACT, code::SUBMARINE,
        code::DIESEL_SUBMARINE, code::NUCLEAR_SUBMARINE, "351101000806", code::TORPEDO, code::FIXED_WING, "01110104", code::ROTARY_WING,
        code::UNMANNED_AIRCRAFT, code::MISSILE, code::missile(0, 2), code::missile(2, 1), code::AIR_BASE};
    for (const bool lines : {false, true}) {
        std::vector<QImage> icons;
        for (const auto& step : steps) {
            icons.push_back(draw(step, lines));
            for (size_t i = 0; i + 1 < icons.size(); ++i) check(icons.back() != icons[i], "icons differ");
        }
    }
    // One the client does not know falls back on the more general one.
    check(draw("30120299", false) == draw("30120200", false) && draw("30129999", false) == draw(code::COMBATANT, false), "more general icon");
    check(draw("99", false) == draw("", false), "no icon for nonsense");
    check(code::valid("30120202") && code::valid("351101000806") && !code::valid("3012020") && !code::valid("3012020x"), "codes");
    check(code::from_type("Helicopter", "air", false) == code::ROTARY_WING && code::from_type("", "surface", true) == code::MERCHANT, "general code");

    // Filled: black on the color. Lines: the color itself, with nothing filled.
    check(draw(code::SUBMARINE, false).pixelColor(32, 32) == QColor(Qt::black) && draw(code::SUBMARINE, true).pixelColor(32, 32) == colors[1], "ink");
    check(draw("", false).pixelColor(32, 32) == colors[1] && draw("", true).pixelColor(32, 32) != colors[1], "fill");
}
