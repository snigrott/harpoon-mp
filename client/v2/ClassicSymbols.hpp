#pragma once
#include "protocol.hpp"
#include <QPainter>
#include <QPainterPath>
#include <string_view>

// Small dark silhouettes for the Harpoon Classic theme (GR-005). Drawn for this game: plain
// outlines of a ship, a boat, an aircraft and so on, not copies of anybody's icons.
namespace classic_symbols {

enum class Shape { Ship, Submarine, Aircraft, Helicopter, Missile, Torpedo, Base, Unknown };

inline Shape shape_of(PlatformDomain domain, std::string_view code, bool weapon, bool under_water) {
    if (weapon) return under_water ? Shape::Torpedo : Shape::Missile;
    switch (domain) {
        case PlatformDomain::Surface: return Shape::Ship;
        case PlatformDomain::Subsurface: return Shape::Submarine;
        case PlatformDomain::Air:
            if (code.starts_with("02")) return Shape::Missile; // MIL-STD-2525D, symbol set 02.
            return code.starts_with("011102") ? Shape::Helicopter : Shape::Aircraft; // Rotary wing.
        case PlatformDomain::Land: return Shape::Base;
        case PlatformDomain::Unknown: break;
    }
    return Shape::Unknown;
}

inline void draw(QPainter& p, const QPointF& at, const QColor& ink, PlatformDomain domain, std::string_view code, bool weapon, bool under_water, double heading_deg) {
    const Shape shape = shape_of(domain, code, weapon, under_water);
    p.save();
    p.translate(at);
    p.setPen(Qt::NoPen);
    p.setBrush(ink);
    const auto turn = [&] { p.rotate(heading_deg); }; // Up is north.
    switch (shape) {
        case Shape::Ship:
            p.drawPolygon(QPolygonF({{-11, 1}, {11, 1}, {7, 5.5}, {-9, 5.5}}));
            p.drawRect(QRectF(-5, -2.5, 9, 4));
            p.drawRect(QRectF(-1.5, -6.5, 2.5, 4.5));
            p.drawRect(QRectF(5.5, -0.5, 3, 2));
            break;
        case Shape::Submarine:
            p.drawRoundedRect(QRectF(-11, 0, 22, 5), 2.5, 2.5);
            p.drawRect(QRectF(-1, -4.5, 5, 5));
            p.drawRect(QRectF(-11, -2, 2, 4));
            break;
        case Shape::Aircraft:
            turn();
            p.drawPolygon(QPolygonF({{0, -10}, {1.7, -3}, {10, 3}, {10, 5}, {1.7, 2.5}, {1.4, 7}, {4.5, 9.5}, {-4.5, 9.5}, {-1.4, 7}, {-1.7, 2.5}, {-10, 5}, {-10, 3}, {-1.7, -3}}));
            break;
        case Shape::Helicopter:
            p.drawEllipse(QRectF(-7, -3, 10, 7));
            p.drawRect(QRectF(1, -1, 9, 1.8));
            p.drawRect(QRectF(8.5, -4, 1.8, 5));
            p.drawRect(QRectF(-11, -6.5, 18, 1.5));
            p.drawRect(QRectF(-2.8, -6, 1.6, 3.5));
            break;
        case Shape::Missile:
            turn();
            p.drawPolygon(QPolygonF({{0, -7}, {1.6, -3}, {1.6, 4}, {4, 7}, {-4, 7}, {-1.6, 4}, {-1.6, -3}}));
            break;
        case Shape::Torpedo:
            turn();
            p.drawRoundedRect(QRectF(-1.6, -7, 3.2, 12), 1.6, 1.6);
            p.drawRect(QRectF(-3.5, 5, 7, 2));
            break;
        case Shape::Base:
            p.drawRect(QRectF(-8, -8, 16, 16));
            p.setBrush(QColor(255, 255, 255, ink.alpha()));
            p.drawRect(QRectF(-1.5, -6, 3, 12));
            p.drawRect(QRectF(-6, -1.5, 12, 3));
            break;
        case Shape::Unknown: {
            p.setPen(QPen(ink, 1.8));
            p.setBrush(Qt::NoBrush);
            p.drawPolygon(QPolygonF({{0, -9}, {9, 0}, {0, 9}, {-9, 0}}));
            QFont font = p.font();
            font.setBold(true);
            font.setPixelSize(11);
            p.setFont(font);
            p.drawText(QRectF(-8, -8, 16, 16), Qt::AlignCenter, "?");
            break;
        }
    }
    p.restore();
}

} // namespace classic_symbols
