#pragma once
#include "protocol.hpp"
#include <QFont>
#include <QPainter>
#include <QPainterPath>
#include <QStringList>
#include <QTransform>
#include <algorithm>
#include <vector>

// MIL-STD-2525D symbols (GR-005). The outlines are the standard's, as drawn by milsymbol 3.0.7;
// do not reshape them or add your own. Take new ones from the standard.
//
// milsymbol: The MIT License (MIT), Copyright (c) 2017 Mans Beckman - www.spatialillusions.com
// Permission is hereby granted, free of charge, to any person obtaining a copy of this software and
// associated documentation files (the "Software"), to deal in the Software without restriction, including
// without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the
// following conditions: The above copyright notice and this permission notice shall be included in all
// copies or substantial portions of the Software. THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY
// KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A
// PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR
// ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
namespace symbol2525 {
enum class Fill { Open, Ink, White, Yellow };
struct Part { double pen; Fill fill; const char* outline; };

// Outlines are in the standard's own units: centre at 100, 100, frames up to 144 wide.
inline QPainterPath path(const char* outline) {
    QPainterPath shape;
    const QStringList words = QString::fromLatin1(outline).split(' ');
    const auto at = [&](qsizetype i) { return QPointF(words[i].toDouble() - 100.0, words[i + 1].toDouble() - 100.0); };
    for (qsizetype i = 0; i < words.size();) {
        const QString& command = words[i];
        if (command == "M") { shape.moveTo(at(i + 1)); i += 3; }
        else if (command == "L") { shape.lineTo(at(i + 1)); i += 3; }
        else if (command == "C") { shape.cubicTo(at(i + 1), at(i + 3), at(i + 5)); i += 7; }
        else { shape.closeSubpath(); ++i; } // Z
    }
    return shape;
}

// Closed for the surface and land, open below for the air, open above under water.
inline const char* frame(ContactAffiliation affiliation, PlatformDomain domain) {
    const int who = affiliation == ContactAffiliation::Friendly ? 0 : affiliation == ContactAffiliation::Hostile ? 1 :
        affiliation == ContactAffiliation::Neutral ? 2 : 3;
    static constexpr const char* AIR[] = {
                "M 155 150 C 155 50 115 30 100 30 C 85 30 45 50 45 150",
                "M 45 150 L 45 70 L 100 20 L 155 70 L 155 150",
                "M 45 150 L 45 30 L 155 30 L 155 150",
                "M 65 150 C 10 150 15 60 65 60 C 65 10 135 10 135 60 C 185 60 190 150 135 150"};
    static constexpr const char* SUBSURFACE[] = {
                "M 45 50 C 45 150 85 170 100 170 C 115 170 155 150 155 50",
                "M 45 50 L 45 130 L 100 180 L 155 130 L 155 50",
                "M 45 50 L 45 170 L 155 170 L 155 50",
                "M 65 50 C 10 50 15 140 65 140 C 65 190 135 190 135 140 C 185 140 190 50 135 50"};
    static constexpr const char* LAND[] = {
                "M 25 50 L 175 50 L 175 150 L 25 150 Z",
                "M 100 28 L 172 100 L 100 172 L 28 100 L 100 28 Z",
                "M 45 45 L 155 45 L 155 155 L 45 155 Z",
                "M 63 63 C 63 20 137 20 137 63 C 180 63 180 137 137 137 C 137 180 63 180 63 137 C 20 137 20 63 63 63 Z"};
    static constexpr const char* SURFACE[] = {
                "M 40 100 C 40 133.14 66.86 160 100 160 C 133.14 160 160 133.14 160 100 C 160 66.86 133.14 40 100 40 C "
                "66.86 40 40 66.86 40 100 Z",
                "M 100 28 L 172 100 L 100 172 L 28 100 L 100 28 Z",
                "M 45 45 L 155 45 L 155 155 L 45 155 Z",
                "M 63 63 C 63 20 137 20 137 63 C 180 63 180 137 137 137 C 137 180 63 180 63 137 C 20 137 20 63 63 63 Z"};
    switch (domain) {
        case PlatformDomain::Air: return AIR[who];
        case PlatformDomain::Subsurface: return SUBSURFACE[who];
        case PlatformDomain::Land: return LAND[who];
        default: return SURFACE[who];
    }
}

// The bar on top of a land installation.
inline const char* installation(ContactAffiliation affiliation) {
    if (affiliation == ContactAffiliation::Friendly) return "M 85 48 L 85 40 L 115 40 L 115 48 L 100 46 Z";
    if (affiliation == ContactAffiliation::Hostile) return "M 85 40 L 85 18 L 115 18 L 115 40 L 100 24 Z";
    if (affiliation == ContactAffiliation::Neutral) return "M 85 43 L 85 35 L 115 35 L 115 43 L 100 41 Z";
    return "M 85 30.75 L 85 20.75 L 115 20.75 L 115 30.75 L 100 26.75 Z";
}

inline std::vector<Part> icon(PlatformKind kind) {
    switch (kind) {
        case PlatformKind::Warship: // 30 120000 Combatant
            return {{3, Fill::Open,
                "M 86.9 110 C 83.3 112 79.7 113.9 76.1 115.9 C 78.2 118.8 82.8 119.8 86.1 118 C 88.7 117.1 90.8 114.2 89.2 "
                "111.9 C 88.4 111.3 87.7 110.6 86.9 110 Z M 113.2 110.1 C 116.8 112.1 120.4 114 124 116 C 121.9 118.9 "
                "117.3 119.9 114 118.1 C 111.4 117.2 109.3 114.3 110.9 112 C 111.7 111.4 112.4 110.7 113.2 110.1 Z"},
                    {2, Fill::White,
                "M 112.9 110 C 107.3 106 101.6 102.1 96.8 97.5 C 92.6 93 89.8 87.7 87.6 82.4 C 86.8 86.8 86.7 91.7 90 95.6 "
                "C 93.6 100.1 98.6 103.7 103.5 107.4 C 105.8 109.1 108.2 110.7 110.6 112.2 C 111.4 111.5 112.1 110.7 112.9 "
                "110 M 87.2 110 C 92.8 106 98.5 102.1 103.3 97.5 C 107.5 93 110.3 87.7 112.5 82.4 C 113.3 86.8 113.4 91.7 "
                "110.1 95.6 C 106.5 100.1 101.5 103.7 96.6 107.4 C 94.3 109.1 91.9 110.7 89.5 112.2 C 88.7 111.5 88 110.7 "
                "87.2 110"}};
        case PlatformKind::Merchant: // 30 140100 Merchant ship, general
            return {{3, Fill::White,
                "M 75 100 L 75 65 L 125 65 L 125 100 L 145 100 L 130 135 L 70 135 L 55 100 Z"}};
        case PlatformKind::Submarine: // 35 110100 Submarine
            return {{3, Fill::Ink,
                "M 75 85 L 125 85 L 140 100 L 125 115 L 75 115 L 60 100 Z"}};
        case PlatformKind::Torpedo: // 35 130100 Torpedo
            return {{3, Fill::Ink,
                "M 65 105 L 60 100 L 65 95 L 125 95 C 125 95 130 100 130 100 L 135 95 L 135 105 L 130 100 L 125 105 Z"}};
        case PlatformKind::FixedWing: // 01 110100 Fixed-wing
            return {{3, Fill::Ink,
                "M 99.4 80.8 C 97.9 81.1 98.1 83.4 98.1 83.4 L 98 90.7 L 78.6 107.4 L 79.3 109.4 L 98.1 98.3 L 98.3 112.9 "
                "L 93.9 116.6 L 93.9 118.7 L 98.8 116.8 C 99.1 117 99.7 117.5 99.7 117.5 C 99.7 117.5 100.4 117 100.7 "
                "116.8 L 105.6 118.7 L 105.6 116.6 L 101.1 112.9 L 101.3 98.3 L 120.2 109.4 L 120.9 107.4 L 101.5 90.7 L "
                "101.3 83.4 C 101.3 83.4 101.6 81.1 100 80.8 C 99.8 80.8 99.6 80.8 99.4 80.8 Z"}};
        case PlatformKind::Helicopter: // 01 110200 Rotary-wing
            return {{3, Fill::Ink,
                "M 60 85 L 100 100 L 140 85 L 140 115 L 100 100 L 60 115 Z"}};
        case PlatformKind::Drone: // 01 110300 Unmanned aircraft
            return {{0, Fill::Ink,
                "M 60 84 L 100 104 L 140 84 L 140 92 L 100 117 L 60 92 Z"}};
        case PlatformKind::Missile: // 02 110000 Missile
            return {{3, Fill::Yellow,
                "M 87 135 L 87 124 L 93 119 L 93 65 L 100 55 L 107 65 L 107 119 L 113 124 L 113 135 L 100 125 Z"}};
        case PlatformKind::Airfield: // 20 121301 Airport / air base
            return {{3, Fill::Open,
                "M 119 100 C 118.93 105 116.79 109.74 113.09 113.14 C 109.39 116.54 104.44 118.3 99.4 118 C 89.42 117.84 "
                "81.36 109.88 81.2 100 C 81.25 90.05 89.34 81.96 99.4 81.8 C 104.48 81.5 109.45 83.28 113.16 86.73 C "
                "116.87 90.17 118.98 94.97 119 100 Z M 100 81.9 L 100 118 M 82.9 91.2 L 117 108 M 82.9 108 L 117 91.2"},
                    {3, Fill::Open,
                "M 80 70 L 120 70 M 80 80 L 105 55 M 100 80 L 100 120 M 81 90.5 L 119 109.5 M 81 109.5 L 119 90.5"},
                    {3, Fill::Open,
                "M 80 100 C 80 111.05 88.95 120 100 120 C 111.05 120 120 111.05 120 100 C 120 88.95 111.05 80 100 80 C "
                "88.95 80 80 88.95 80 100 Z"}};
        default: return {}; // Kind not known: the frame alone.
    }
}
}

inline QPainterPath contact2525Frame(ContactAffiliation affiliation, PlatformDomain domain) {
    return symbol2525::path(symbol2525::frame(affiliation, domain));
}

// r: half the width of the widest frame. unfilled: the standard's symbol without fill, its lines in the color
// of the affiliation. The map uses it where only the direction is known.
inline void draw2525ContactSymbol(QPainter& p, const QPointF& center, double r,
                                  const QColor& color, ContactAffiliation affiliation,
                                  PlatformDomain domain, PlatformKind kind = PlatformKind::Unknown, bool unfilled = false) {
    using symbol2525::Fill;
    p.save();
    QColor ink = unfilled ? color : QColor(Qt::black);
    ink.setAlpha(color.alpha()); // Historical contacts stay translucent.
    const double scale = r / 72.0;
    QTransform place;
    place.translate(center.x(), center.y());
    place.scale(scale, scale);
    const auto pen = [&](double width) { return QPen(ink, std::max(1.4, width * scale), Qt::SolidLine, Qt::FlatCap, Qt::MiterJoin); };
    const QPainterPath frame = place.map(contact2525Frame(affiliation, domain));
    QColor inside = color;
    if (unfilled) { // Only dims the map and the bearing line behind it.
        inside = QColor(6, 14, 19);
        inside.setAlpha(color.alpha() * 7 / 10);
    }
    p.setPen(pen(4.0));
    p.setBrush(inside);
    p.drawPath(frame);
    if (domain == PlatformDomain::Land) {
        p.setBrush(ink);
        p.drawPath(place.map(symbol2525::path(symbol2525::installation(affiliation))));
    }
    if (domain == PlatformDomain::Unknown) { // The standard's question mark: not known what it is.
        QFont font(QStringLiteral("Arial"));
        font.setBold(true);
        font.setPixelSize(80);
        QPainterPath mark;
        mark.addText(0.0, 0.0, font, QStringLiteral("?"));
        mark.translate(-mark.boundingRect().center());
        p.fillPath(place.map(mark), ink);
    } else {
        for (const auto& part : symbol2525::icon(kind)) {
            QColor fill = part.fill == Fill::Ink ? ink : part.fill == Fill::White ? QColor(239, 239, 239) : QColor(255, 255, 128);
            fill.setAlpha(ink.alpha());
            p.setPen(part.pen > 0.0 ? pen(part.pen) : QPen(Qt::NoPen));
            p.setBrush(part.fill == Fill::Open || (unfilled && part.fill != Fill::Ink) ? QBrush(Qt::NoBrush) : QBrush(fill));
            p.drawPath(place.map(symbol2525::path(part.outline)));
        }
    }
    p.restore();
}
