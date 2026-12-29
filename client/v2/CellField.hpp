#pragma once
#include <QLineF>
#include <QList>
#include <QPainter>
#include <QPainterPath>
#include <QPointF>
#include <QRectF>
#include <algorithm>
#include <cmath>
#include <map>
#include <utility>
#include <vector>

// Map data is one number to a cell. This makes a smooth surface of it, for even color edges and curved lines.
class CellField final {
public:
    CellField(int width, int height) : width_(width), height_(height), values_(static_cast<size_t>(width) * static_cast<size_t>(height)) {}
    int width() const { return width_; }
    int height() const { return height_; }
    float& at(int x, int y) { return values_[static_cast<size_t>(y) * static_cast<size_t>(width_) + static_cast<size_t>(x)]; }
    float at(int x, int y) const { return values_[static_cast<size_t>(y) * static_cast<size_t>(width_) + static_cast<size_t>(x)]; }

    void blur() {
        std::vector<float> line(static_cast<size_t>(std::max(width_, height_)));
        const auto pass = [&](int count, const auto& cell) {
            if (count < 2) return;
            for (int i = 0; i < count; ++i) line[static_cast<size_t>(i)] = cell(i);
            for (int i = 0; i < count; ++i)
                cell(i) = (line[static_cast<size_t>(std::max(0, i - 1))] + 2.0f * line[static_cast<size_t>(i)] + line[static_cast<size_t>(std::min(count - 1, i + 1))]) / 4.0f;
        };
        for (int y = 0; y < height_; ++y) pass(width_, [&](int x) -> float& { return at(x, y); });
        // Columns go together, row by row, because memory is read that way.
        std::vector<float> above(static_cast<size_t>(width_)), here(static_cast<size_t>(width_));
        for (int x = 0; x < width_; ++x) above[static_cast<size_t>(x)] = height_ ? at(x, 0) : 0.0f;
        for (int y = 0; y < height_; ++y)
            for (int x = 0; x < width_; ++x) {
                const float own = at(x, y), below = at(x, std::min(height_ - 1, y + 1));
                at(x, y) = (above[static_cast<size_t>(x)] + 2.0f * own + below) / 4.0f;
                above[static_cast<size_t>(x)] = own;
            }
    }

    // Where the surface crosses a level, as short lines. `screen` turns cells into places on the screen.
    template <class Screen> QList<QLineF> contour(float level, const Screen& screen) const {
        QList<QLineF> lines;
        for (int y = 0; y + 1 < height_; ++y)
            for (int x = 0; x + 1 < width_; ++x) {
                const float a = at(x, y), b = at(x + 1, y), c = at(x + 1, y + 1), d = at(x, y + 1);
                const bool aa = a >= level, bb = b >= level, cc = c >= level, dd = d >= level;
                if (aa == bb && bb == cc && cc == dd) continue;
                const auto part = [level](float from, float to) { return static_cast<double>((level - from) / (to - from)); };
                QPointF at[4];
                int count = 0;
                if (aa != bb) at[count++] = screen(x + 0.5 + part(a, b), y + 0.5);
                if (bb != cc) at[count++] = screen(x + 1.5, y + 0.5 + part(b, c));
                if (cc != dd) at[count++] = screen(x + 0.5 + part(d, c), y + 1.5);
                if (dd != aa) at[count++] = screen(x + 0.5, y + 0.5 + part(a, d));
                lines.append(QLineF(at[0], at[1]));
                if (count == 4) lines.append(QLineF(at[2], at[3]));
            }
        return lines;
    }

private:
    int width_, height_;
    std::vector<float> values_;
};

// Reads fields at every pixel of an area, a row at a time.
class CellSampler final {
public:
    CellSampler(int pixels, int cells, double first, double perPixel) : at_(static_cast<size_t>(pixels)), cells_(cells) {
        for (int i = 0; i < pixels; ++i) {
            const double cell = std::clamp(first + i * perPixel - 0.5, 0.0, std::max(0.0, cells - 1.0));
            const int whole = std::min(static_cast<int>(cell), std::max(0, cells - 2));
            at_[static_cast<size_t>(i)] = {whole, static_cast<float>(cell - whole)};
        }
    }
    // The row of the field at a height in cells, mixed from its two neighbours.
    static void row(const CellField& field, double y, std::vector<float>& out) {
        const double cell = std::clamp(y - 0.5, 0.0, std::max(0.0, field.height() - 1.0));
        const int upper = static_cast<int>(cell), lower = std::min(upper + 1, field.height() - 1);
        const float part = static_cast<float>(cell - upper);
        out.resize(static_cast<size_t>(field.width()));
        for (int x = 0; x < field.width(); ++x) out[static_cast<size_t>(x)] = field.at(x, upper) * (1.0f - part) + field.at(x, lower) * part;
    }
    float value(const std::vector<float>& row, int pixel) const {
        const auto& [whole, part] = at_[static_cast<size_t>(pixel)];
        const auto left = static_cast<size_t>(whole);
        return cells_ < 2 ? row[0] : row[left] * (1.0f - part) + row[left + 1] * part;
    }
private:
    std::vector<std::pair<int, float>> at_;
    int cells_;
};

namespace chart_text {

// Letters with an edge, readable over lines and colors.
inline void draw(QPainter& painter, const QPointF& at, const QString& text, const QColor& ink, QColor edge) {
    QPainterPath letters;
    letters.addText(at, painter.font(), text);
    edge.setAlpha(190);
    painter.strokePath(letters, QPen(edge, 2.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter.fillPath(letters, ink);
}

// Places for the figures along a line: one to each square of the screen that it runs through.
inline QList<QPointF> along(const QList<QLineF>& lines, double apart) {
    std::map<std::pair<int, int>, std::pair<double, QPointF>> best;
    for (const QLineF& line : lines) {
        const std::pair square{static_cast<int>(std::floor(line.x1() / apart)), static_cast<int>(std::floor(line.y1() / apart))};
        const double off = std::hypot(line.x1() - (square.first + 0.5) * apart, line.y1() - (square.second + 0.5) * apart);
        const auto [it, fresh] = best.try_emplace(square, off, line.p1());
        if (!fresh && off < it->second.first) it->second = {off, line.p1()};
    }
    QList<QPointF> places;
    for (const auto& [square, found] : best) if (found.first < apart * 0.45) places.append(found.second);
    return places;
}

inline bool take(QList<QRectF>& taken, const QRectF& box) {
    if (std::any_of(taken.begin(), taken.end(), [&](const QRectF& other) { return other.intersects(box); })) return false;
    taken.append(box);
    return true;
}

} // namespace chart_text
