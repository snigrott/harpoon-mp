#pragma once
#include "protocol.hpp"
#include <QFont>
#include <QPainter>
#include <QPainterPath>
#include <QStringList>
#include <QTransform>
#include <algorithm>
#include <map>
#include <string>
#include <vector>

// MIL-STD-2525D symbols (GR-005). The outlines are the standard's, as drawn by milsymbol 3.0.7;
// do not reshape them or add your own. Symbols2525.inc is generated; see tools/map_symbols.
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
// A line or area, or letters centred on x, y.
struct Part { double pen; Fill fill; const char* outline; const char* text = nullptr; double x = 0.0, y = 0.0, size = 0.0; };

#include "Symbols2525.inc"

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

inline QPainterPath letters(const QString& text, const QPointF& centre, double size) {
    QFont font(QStringLiteral("Arial"));
    font.setBold(true);
    font.setPixelSize(static_cast<int>(size));
    QPainterPath shape;
    shape.addText(0.0, 0.0, font, text);
    return shape.translated(centre - shape.boundingRect().center());
}

inline int who(ContactAffiliation affiliation) {
    return affiliation == ContactAffiliation::Friendly ? 0 : affiliation == ContactAffiliation::Hostile ? 1 :
        affiliation == ContactAffiliation::Neutral ? 2 : 3;
}

// Closed for the surface and land, open below for the air, open above under water.
inline const char* frame(ContactAffiliation affiliation, PlatformDomain domain) {
    const int i = who(affiliation);
    return domain == PlatformDomain::Air ? AIR[i] : domain == PlatformDomain::Subsurface ? SUBSURFACE[i] :
        domain == PlatformDomain::Land ? LAND[i] : SURFACE[i];
}

// The parts of a code. Entities go from general to exact in pairs of digits, so one that
// is not known here falls back on the more general one above it.
inline std::vector<Part> icon(const std::string& code) {
    if (code.size() < 8) return {};
    std::vector<Part> parts;
    std::string entity = code.substr(0, 8);
    for (size_t pair = 6; pair >= 2; pair -= 2) {
        if (const auto found = ICONS.find(entity); found != ICONS.end()) { parts = found->second; break; }
        entity.replace(pair, 2, "00");
    }
    if (code.size() == 12)
        for (int sector = 1; sector <= 2; ++sector)
            if (const auto found = ICONS.find(code.substr(0, 2) + "/" + std::to_string(sector) + "/" + code.substr(6 + 2 * static_cast<size_t>(sector), 2)); found != ICONS.end())
                parts.insert(parts.end(), found->second.begin(), found->second.end());
    return parts;
}
}

inline QPainterPath contact2525Frame(ContactAffiliation affiliation, PlatformDomain domain) {
    return symbol2525::path(symbol2525::frame(affiliation, domain));
}

// The standard's light fills, for charts on which the lines are dark: black shows on all of them.
inline QColor fill2525(ContactAffiliation affiliation, int alpha = 255) {
    static const QColor fills[] = {{128, 224, 255}, {255, 128, 128}, {170, 255, 170}, {255, 255, 128}};
    QColor fill = fills[symbol2525::who(affiliation)];
    fill.setAlpha(alpha);
    return fill;
}

// r: half the width of the widest frame. code: see game_map_symbol.hpp. lines: the standard's symbol
// without fill, drawn in the color of the affiliation.
inline void draw2525ContactSymbol(QPainter& p, const QPointF& center, double r,
                                  const QColor& color, ContactAffiliation affiliation,
                                  PlatformDomain domain, const std::string& code = {}, bool lines = false) {
    using symbol2525::Fill;
    p.save();
    QColor ink = lines ? color : QColor(Qt::black);
    ink.setAlpha(color.alpha()); // Historical contacts stay translucent.
    const double scale = r / 72.0;
    QTransform place;
    place.translate(center.x(), center.y());
    place.scale(scale, scale);
    const auto pen = [&](double width) { return QPen(ink, std::max(1.4, width * scale), Qt::SolidLine, Qt::FlatCap, Qt::MiterJoin); };
    QColor inside = color;
    if (lines) { // Only sets it off from the map behind it: dark behind light lines, light behind dark ones.
        const bool dark = 0.299 * color.redF() + 0.587 * color.greenF() + 0.114 * color.blueF() < 0.45;
        inside = dark ? QColor(255, 255, 255) : QColor(6, 14, 19);
        inside.setAlpha(color.alpha() * 7 / 10);
    }
    p.setPen(pen(4.0));
    p.setBrush(inside);
    p.drawPath(place.map(contact2525Frame(affiliation, domain)));
    if (domain == PlatformDomain::Land) {
        p.setBrush(ink);
        p.drawPath(place.map(symbol2525::path(symbol2525::INSTALLATION[symbol2525::who(affiliation)])));
    }
    if (domain == PlatformDomain::Unknown) // The standard's question mark: not known what it is.
        p.fillPath(place.map(symbol2525::letters(QStringLiteral("?"), {0.0, 0.0}, 80.0)), ink);
    else for (const auto& part : symbol2525::icon(code)) {
        if (part.text) { // The standard gives the middle of the line; capitals sit a little above it.
            p.fillPath(place.map(symbol2525::letters(QString::fromLatin1(part.text), {part.x - 100.0, part.y - 100.0 - 0.1 * part.size}, part.size)), ink);
            continue;
        }
        QColor fill = part.fill == Fill::Ink ? ink : part.fill == Fill::White ? QColor(239, 239, 239) : QColor(255, 255, 128);
        fill.setAlpha(ink.alpha());
        p.setPen(part.pen > 0.0 ? pen(part.pen) : QPen(Qt::NoPen));
        p.setBrush(part.fill == Fill::Open || (lines && part.fill != Fill::Ink) ? QBrush(Qt::NoBrush) : QBrush(fill));
        p.drawPath(place.map(symbol2525::path(part.outline)));
    }
    p.restore();
}

// The standard's mark for destroyed: a cross over the whole symbol.
inline void draw2525Destroyed(QPainter& p, const QPointF& center, double r, const QColor& color) {
    const double arm = r * 0.9;
    p.save();
    const bool dark = 0.299 * color.redF() + 0.587 * color.greenF() + 0.114 * color.blueF() < 0.45;
    for (const auto& [ink, width] : {std::pair{dark ? QColor(255, 255, 255) : QColor(6, 14, 19), 5.5}, std::pair{color, 2.8}}) { // The edge first.
        p.setPen(QPen(ink, width, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(center + QPointF(-arm, -arm), center + QPointF(arm, arm));
        p.drawLine(center + QPointF(-arm, arm), center + QPointF(arm, -arm));
    }
    p.restore();
}
