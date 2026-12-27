#include "ContactSymbolRenderer.hpp"
#include <QGuiApplication>
#include <QImage>
#include <cstdio>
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

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv); // The question mark is a letter.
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
    // Every kind has its icon, and all of them differ.
    std::vector<QImage> icons;
    for (int kind = 0; kind <= static_cast<int>(PlatformKind::Airfield); ++kind) {
        QImage image(64, 64, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        QPainter painter(&image);
        draw2525ContactSymbol(painter, QPointF(32, 32), 16.0, colors[1], ContactAffiliation::Hostile, PlatformDomain::Surface, static_cast<PlatformKind>(kind));
        painter.end();
        for (const auto& other : icons) check(image != other, "icons differ");
        icons.push_back(image);
    }
    // Unfilled: the lines carry the color.
    QImage outline(64, 64, QImage::Format_ARGB32_Premultiplied);
    outline.fill(Qt::transparent);
    QPainter painter(&outline);
    draw2525ContactSymbol(painter, QPointF(32, 32), 16.0, colors[1], ContactAffiliation::Hostile, PlatformDomain::Subsurface, PlatformKind::Submarine, true);
    painter.end();
    check(outline.pixelColor(32, 32) == colors[1] && outline.pixelColor(32, 40) != colors[1], "unfilled symbol");
}
