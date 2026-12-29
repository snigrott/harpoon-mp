#include "ReferenceMapLayer.hpp"
#include "CellField.hpp"
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <map>

namespace {
constexpr double NamesApart = 1000.0; // Pixels, at most, between two names of the same sea.
constexpr double SmallWater = 500.0;  // Pixels; up to here one name in the middle will do.

double wrapped(double degrees) {
    double value = std::fmod(degrees + 180.0, 360.0);
    if (value < 0.0) value += 360.0;
    return value - 180.0;
}

QPolygonF points(const QJsonValue& value) {
    const QJsonArray numbers = value.toArray();
    QPolygonF result;
    result.reserve(numbers.size() / 2);
    for (qsizetype i = 0; i + 1 < numbers.size(); i += 2) result.append(QPointF(numbers[i].toDouble() / 1000.0, numbers[i + 1].toDouble() / 1000.0));
    return result;
}
}

bool ReferenceMapLayer::load(const QString& path, QString& error) {
    static std::map<QString, std::weak_ptr<const Data>> shared; // One copy for every map of this program.
    data_ = shared[path].lock();
    if (data_) return true;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) { error = QStringLiteral("cannot open %1").arg(path); return false; }
    QJsonParseError problem;
    const QJsonObject root = QJsonDocument::fromJson(file.readAll(), &problem).object();
    if (root.isEmpty()) { error = QStringLiteral("%1: %2").arg(path, problem.errorString()); return false; }
    auto data = std::make_shared<Data>();
    for (const auto& value : root["towns"].toArray()) {
        const QJsonObject town = value.toObject();
        const QJsonArray at = town["at"].toArray();
        data->towns.push_back({town["name"].toString(), town["zoom"].toDouble(), town["people"].toDouble(), QPointF(at[0].toDouble() / 1000.0, at[1].toDouble() / 1000.0)});
    }
    for (const auto& value : root["seas"].toArray()) {
        const QJsonObject sea = value.toObject();
        Sea entry{sea["name"].toString(), sea["zoom"].toDouble(), {}, {}};
        for (const auto& ring : sea["rings"].toArray()) {
            entry.rings.push_back(points(ring));
            entry.bounds = entry.bounds.united(entry.rings.back().boundingRect());
        }
        data->seas.push_back(std::move(entry));
    }
    const auto shapes = [&](const char* key, std::vector<Shape>& out) {
        for (const auto& value : root[QLatin1String(key)].toArray()) {
            const QJsonObject item = value.toObject();
            for (const auto& line : item["lines"].toArray()) {
                Shape shape{item["zoom"].toDouble(), item["disputed"].toBool(), points(line), {}};
                shape.bounds = shape.points.boundingRect();
                out.push_back(std::move(shape));
            }
        }
    };
    shapes("borders", data->borders);
    shapes("rivers", data->rivers);
    shapes("lakes", data->lakes);
    shapes("towns_area", data->urban);
    data_ = std::move(data);
    shared[path] = data_;
    return true;
}

const ReferenceMapLayer::Sea* ReferenceMapLayer::find(double latitude, double longitude) const {
    if (!data_) return nullptr;
    const QPointF at(wrapped(longitude), latitude);
    const Sea* best = nullptr; // The smallest, where one lies in another.
    for (const Sea& sea : data_->seas) {
        if (!sea.bounds.contains(at) || (best && sea.bounds.width() * sea.bounds.height() >= best->bounds.width() * best->bounds.height())) continue;
        bool inside = false;
        for (const auto& ring : sea.rings) if (ring.containsPoint(at, Qt::OddEvenFill)) inside = !inside;
        if (inside) best = &sea;
    }
    return best;
}

QString ReferenceMapLayer::seaAt(double latitude, double longitude) const {
    const Sea* sea = find(latitude, longitude);
    return sea ? sea->name : QString();
}

void ReferenceMapLayer::draw(QPainter& painter, const QRectF& viewport, double centerLatitude, double centerLongitude,
                             const QPointF& panNm, double pixelsPerNm, const QPainterPath& land, const Inks& inks) const {
    const double lonNm = 60.0 * std::cos(centerLatitude * 3.14159265358979323846 / 180.0);
    if (!data_ || !std::isfinite(pixelsPerNm) || pixelsPerNm <= 0.0 || lonNm < 1.0e-6) return;
    const auto x = [&](double delta) { return viewport.center().x() + (delta * lonNm - panNm.x()) * pixelsPerNm; };
    const auto y = [&](double latitude) { return viewport.center().y() - ((latitude - centerLatitude) * 60.0 - panNm.y()) * pixelsPerNm; };
    const auto place = [&](const QPointF& at) { return QPointF(x(wrapped(at.x() - centerLongitude)), y(at.y())); };
    // The zoom of a web map with this scale, which Natural Earth's own choices are made for.
    const double zoom = std::log2(pixelsPerNm * 21600.0 / 256.0);

    const auto path = [&](const std::vector<Shape>& shapes, double sooner, bool disputed = false) {
        QPainterPath result;
        result.setFillRule(Qt::OddEvenFill);
        for (const Shape& shape : shapes) {
            if (shape.zoom > zoom + sooner || shape.disputed != disputed) continue;
            const double shift = wrapped(shape.bounds.center().x() - centerLongitude) - shape.bounds.center().x();
            const QRectF box = QRectF(QPointF(x(shape.bounds.left() + shift), y(shape.bounds.bottom())), QPointF(x(shape.bounds.right() + shift), y(shape.bounds.top())));
            if (!box.adjusted(-2, -2, 2, 2).intersects(viewport) || std::max(box.width(), box.height()) < 1.5) continue;
            QPolygonF line;
            for (const QPointF& at : shape.points) {
                const QPointF next(x(at.x() + shift), y(at.y()));
                if (line.isEmpty() || (next - line.back()).manhattanLength() >= 1.0) line.append(next);
            }
            if (shape.points.isClosed()) line.append(line.front());
            result.addPolygon(line);
        }
        return result;
    };
    painter.save();
    painter.setClipRect(viewport, Qt::IntersectClip);
    painter.save();
    painter.setClipPath(land, Qt::IntersectClip);
    painter.setBrush(Qt::NoBrush);
    painter.fillPath(path(data_->urban, 0.0), inks.urban);
    painter.strokePath(path(data_->rivers, 0.0), QPen(inks.river, 0.9));
    const QPainterPath lakes = path(data_->lakes, 0.0);
    painter.fillPath(lakes, inks.water);
    painter.strokePath(lakes, QPen(inks.river, 0.7));
    QColor band = inks.border;
    band.setAlpha(80);
    for (const bool disputed : {false, true}) {
        const QPainterPath borders = path(data_->borders, 1.0, disputed);
        painter.strokePath(borders, QPen(band, 4.0));
        QPen dash(inks.text, 1.0);
        dash.setDashPattern(disputed ? QList<qreal>{2, 4} : QList<qreal>{8, 3, 1.5, 3});
        painter.strokePath(borders, dash);
    }
    painter.restore();

    QList<QRectF> taken;
    QFont font = painter.font();
    // The largest come first and keep their place.
    for (const Town& town : data_->towns) {
        if (town.zoom > zoom - 0.7) continue;
        const QPointF at = place(town.at);
        if (!viewport.contains(at)) continue;
        const bool large = town.people > 1.0e6;
        font.setBold(large);
        font.setPointSizeF(large ? 9.5 : town.people > 1.0e5 ? 8.5 : 7.5);
        painter.setFont(font);
        const QString name = large ? town.name.toUpper() : town.name;
        if (!chart_text::take(taken, QFontMetricsF(font).boundingRect(name).translated(at + QPointF(6, 4)).adjusted(-10, -3, 8, 3))) continue;
        painter.setPen(QPen(inks.text, 1.1));
        painter.setBrush(inks.text_edge);
        painter.drawEllipse(at, 2.5, 2.5);
        chart_text::draw(painter, at + QPointF(6, 4), name, inks.text, inks.text_edge);
    }

    // Names of seas stand at fixed places on the globe, so that they stay put while the map moves. Zooming
    // out doubles the distance between them. Small waters have their name in the middle.
    font.setBold(false);
    font.setItalic(true);
    const auto letters = [&](const Sea& sea, const QPointF& middle, double size, double spacing, bool whole) {
        font.setPointSizeF(size);
        font.setLetterSpacing(QFont::AbsoluteSpacing, spacing);
        painter.setFont(font);
        const QString text = size > 10.0 ? sea.name.toUpper() : sea.name;
        const double half = QFontMetricsF(font).horizontalAdvance(text) / 2.0, tall = QFontMetricsF(font).ascent();
        if (whole) // All of it in the same water.
            for (const double part : {-1.0, -0.5, 0.0, 0.5, 1.0}) {
                const double longitude = centerLongitude + ((middle.x() + part * half - viewport.center().x()) / pixelsPerNm + panNm.x()) / lonNm;
                const double latitude = centerLatitude + (panNm.y() - (middle.y() - viewport.center().y()) / pixelsPerNm) / 60.0;
                if (const Sea* there = find(latitude, longitude); !there || there->name != sea.name) return false;
            }
        const QRectF box(middle.x() - half, middle.y() - tall / 2.0, half * 2.0, tall);
        if (!viewport.intersects(box) || !chart_text::take(taken, box.adjusted(-6, -4, 6, 4))) return false;
        chart_text::draw(painter, QPointF(box.left(), box.bottom()), text, inks.water_text, inks.water);
        return true;
    };
    double step = 64.0;
    while (step * 60.0 * pixelsPerNm > NamesApart) step /= 2.0;
    const double widest = std::min(180.0, viewport.width() / (2.0 * pixelsPerNm * lonNm)), middle = panNm.x() / lonNm;
    const double north = std::min(85.0, centerLatitude + (panNm.y() + viewport.height() / (2.0 * pixelsPerNm)) / 60.0);
    const double south = std::max(-85.0, centerLatitude + (panNm.y() - viewport.height() / (2.0 * pixelsPerNm)) / 60.0);
    const double stepLon = step * 60.0 / lonNm >= 1.5 ? step * 2.0 : step;
    for (double row = std::floor(south / step); row <= std::ceil(north / step); ++row)
        for (double column = std::floor((centerLongitude + middle - widest) / stepLon); column <= std::ceil((centerLongitude + middle + widest) / stepLon); ++column)
            for (const auto& [dx, dy] : {std::pair{0.5, 0.5}, std::pair{0.35, 0.65}, std::pair{0.65, 0.35}, std::pair{0.3, 0.3}, std::pair{0.7, 0.7}}) {
                const double longitude = (column + dx) * stepLon, latitude = (row + dy) * step;
                const Sea* sea = find(latitude, longitude);
                const QPointF at(x(longitude - centerLongitude), y(latitude));
                if (sea && viewport.contains(at) && sea->bounds.width() * lonNm * pixelsPerNm > SmallWater && letters(*sea, at, 14.0, 5.0, true)) break;
            }
    for (const Sea& sea : data_->seas) {
        const double wide = sea.bounds.width() * lonNm * pixelsPerNm;
        if (sea.zoom > zoom || wide > SmallWater || wide < 60.0) continue;
        const QPointF at = place(sea.bounds.center());
        if (viewport.contains(at) && find(sea.bounds.center().y(), sea.bounds.center().x()) == &sea) letters(sea, at, wide > 250.0 ? 10.5 : 8.0, wide > 250.0 ? 2.0 : 0.3, false);
    }
    painter.restore();
}
