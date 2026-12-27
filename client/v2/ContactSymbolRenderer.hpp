#pragma once
#include "protocol.hpp"
#include <QPainter>
#include <QPainterPath>
#include <QTransform>

// Presentation only. This is a compact 2525-style frame set for the game,
// based on the identity/dimension shapes in MIL-STD-2525D Table I.
// It deliberately does not infer platform type or affiliation.
inline QPainterPath contact2525Frame(ContactAffiliation affiliation, PlatformDomain domain) {
    QPainterPath frame;
    const bool vertical = domain == PlatformDomain::Air || domain == PlatformDomain::Subsurface;
    if (affiliation == ContactAffiliation::Friendly) {
        if (vertical) {
            frame.moveTo(-1.0, 0.8);
            frame.lineTo(-1.0, 0.0);
            frame.cubicTo(-1.0, -1.15, 1.0, -1.15, 1.0, 0.0);
            frame.lineTo(1.0, 0.8);
            frame.closeSubpath();
        } else {
            frame.addEllipse(QRectF(-1.0, -1.0, 2.0, 2.0));
        }
    } else if (affiliation == ContactAffiliation::Hostile) {
        frame.moveTo(0.0, -1.0);
        if (vertical) {
            frame.lineTo(1.0, -0.05);
            frame.lineTo(1.0, 0.8);
            frame.lineTo(-1.0, 0.8);
            frame.lineTo(-1.0, -0.05);
        } else {
            frame.lineTo(1.0, 0.0);
            frame.lineTo(0.0, 1.0);
            frame.lineTo(-1.0, 0.0);
        }
        frame.closeSubpath();
    } else if (affiliation == ContactAffiliation::Neutral) {
        frame.addRect(QRectF(-0.82, -0.82, 1.64, 1.64));
    } else {
        // Four smoothly rounded lobes for surface/unknown; three for air/subsurface.
        frame.moveTo(-0.42, -0.42);
        frame.cubicTo(-0.42, -1.19, 0.42, -1.19, 0.42, -0.42);
        frame.cubicTo(1.19, -0.42, 1.19, 0.42, 0.42, 0.42);
        if (vertical) {
            frame.lineTo(0.42, 0.80);
            frame.lineTo(-0.42, 0.80);
            frame.lineTo(-0.42, 0.42);
        } else {
            frame.cubicTo(0.42, 1.19, -0.42, 1.19, -0.42, 0.42);
        }
        frame.cubicTo(-1.19, 0.42, -1.19, -0.42, -0.42, -0.42);
        frame.closeSubpath();
    }
    if (domain == PlatformDomain::Subsurface) {
        QTransform mirror;
        mirror.scale(1.0, -1.0);
        frame = mirror.map(frame);
    }
    return frame;
}

inline void draw2525ContactSymbol(QPainter& p, const QPointF& center, double r,
                                  const QColor& color, ContactAffiliation affiliation,
                                  PlatformDomain domain, bool hollow = false) {
    p.save();
    // First paint the filled frame, then the contrasting interior glyph.
    // Retain the supplied alpha for historical tracks.
    // Hollow: the frame alone, for a contact whose position is not known.
    QColor ink = hollow ? color : QColor(Qt::black);
    ink.setAlpha(color.alpha());
    QColor fill = hollow ? QColor(6, 14, 19) : color;
    if (hollow) fill.setAlpha(color.alpha() * 7 / 10);
    const QPen pen(ink, 1.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    QTransform transform;
    transform.translate(center.x(), center.y());
    transform.scale(r, r);
    const QPainterPath frame = transform.map(contact2525Frame(affiliation, domain));
    p.setPen(pen);
    p.setBrush(fill);
    p.drawPath(frame);
    p.setBrush(Qt::NoBrush);
    // Ensure the glyph remains inside the frame at small display sizes.
    p.setClipPath(frame, Qt::IntersectClip);
    p.setPen(pen);
    // Compact vector domain icons; heading/course remains a separate vector.
    if (domain == PlatformDomain::Surface) {
        p.drawLine(QPointF(center.x()-r*0.52, center.y()+r*0.18),
                   QPointF(center.x()+r*0.52, center.y()+r*0.18));
        p.drawLine(QPointF(center.x()-r*0.42, center.y()+r*0.18),
                   QPointF(center.x()-r*0.27, center.y()+r*0.43));
        p.drawLine(QPointF(center.x()-r*0.27, center.y()+r*0.43),
                   QPointF(center.x()+r*0.38, center.y()+r*0.43));
        p.drawLine(QPointF(center.x()+r*0.38, center.y()+r*0.43),
                   QPointF(center.x()+r*0.52, center.y()+r*0.18));
        p.drawLine(QPointF(center.x(), center.y()-r*0.42),
                   QPointF(center.x(), center.y()+r*0.16));
        p.drawLine(QPointF(center.x()-r*0.16, center.y()-r*0.16),
                   QPointF(center.x()+r*0.16, center.y()-r*0.16));
    } else if (domain == PlatformDomain::Air) {
        p.drawLine(QPointF(center.x(), center.y()-r*0.48),
                   QPointF(center.x(), center.y()+r*0.48));
        p.drawLine(QPointF(center.x()-r*0.58, center.y()-r*0.02),
                   QPointF(center.x()+r*0.58, center.y()-r*0.02));
        p.drawLine(QPointF(center.x()-r*0.28, center.y()+r*0.34),
                   QPointF(center.x()+r*0.28, center.y()+r*0.34));
        p.drawLine(QPointF(center.x()-r*0.28, center.y()+r*0.34),
                   QPointF(center.x(), center.y()+r*0.48));
        p.drawLine(QPointF(center.x()+r*0.28, center.y()+r*0.34),
                   QPointF(center.x(), center.y()+r*0.48));
    } else if (domain == PlatformDomain::Land) {
        // An airfield: two crossing runways.
        p.drawLine(QPointF(center.x()-r*0.55, center.y()+r*0.20), QPointF(center.x()+r*0.55, center.y()-r*0.20));
        p.drawLine(QPointF(center.x()-r*0.25, center.y()-r*0.42), QPointF(center.x()+r*0.25, center.y()+r*0.42));
    } else if (domain == PlatformDomain::Subsurface) {
        p.drawLine(QPointF(center.x()-r*0.58, center.y()),
                   QPointF(center.x()+r*0.58, center.y()));
        p.drawLine(QPointF(center.x()-r*0.58, center.y()),
                   QPointF(center.x()-r*0.40, center.y()+r*0.20));
        p.drawLine(QPointF(center.x()-r*0.40, center.y()+r*0.20),
                   QPointF(center.x()+r*0.40, center.y()+r*0.20));
        p.drawLine(QPointF(center.x()+r*0.40, center.y()+r*0.20),
                   QPointF(center.x()+r*0.58, center.y()));
        p.drawRect(QRectF(center.x()-r*0.12, center.y()-r*0.22, r*0.24, r*0.22));
    } else {
        // Unknown domain: a compact question mark, not a platform icon.
        QPainterPath question;
        question.moveTo(center.x()-r*0.23, center.y()-r*0.27);
        question.cubicTo(center.x()-r*0.23, center.y()-r*0.58,
                         center.x()+r*0.28, center.y()-r*0.58,
                         center.x()+r*0.28, center.y()-r*0.24);
        question.quadTo(center.x()+r*0.28, center.y()-r*0.04,
                        center.x(), center.y()+r*0.08);
        question.lineTo(center.x(), center.y()+r*0.19);
        p.drawPath(question);
        p.drawPoint(QPointF(center.x(), center.y()+r*0.43));
    }
    p.restore();
}
