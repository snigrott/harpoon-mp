#pragma once

// GR-077. Reads a contact picture: WebP with libwebp, everything else with Qt.
#include <QFile>
#include <QImage>
#include <QPainter>
#include <algorithm>
#include <utility>
#include <vector>
#include <webp/decode.h>

inline QImage read_picture(const QString& path) {
    if (!path.endsWith(".webp", Qt::CaseInsensitive)) return QImage(path);
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly) || file.size() > 32 * 1024 * 1024) return {};
    const QByteArray data = file.readAll();
    const auto* bytes = reinterpret_cast<const uint8_t*>(data.constData());
    int width = 0, height = 0;
    if (!WebPGetInfo(bytes, static_cast<size_t>(data.size()), &width, &height) || width > 8192 || height > 8192) return {};
    QImage image(width, height, QImage::Format_RGBA8888);
    if (image.isNull() || !WebPDecodeRGBAInto(bytes, static_cast<size_t>(data.size()), image.bits(),
            static_cast<size_t>(image.sizeInBytes()), static_cast<int>(image.bytesPerLine()))) return {};
    return image;
}

// Without the black bars that some pictures have in the file itself: dark lines on both
// opposite sides. One dark side alone belongs to the picture.
inline QImage without_bars(const QImage& picture) {
    const QImage image = picture.convertToFormat(QImage::Format_ARGB32_Premultiplied); // Transparent counts as black.
    const int w = image.width(), h = image.height();
    std::vector<int> column(static_cast<size_t>(w)), row(static_cast<size_t>(h)); // How many points are not black.
    for (int y = 0; y < h; ++y) {
        const auto* line = reinterpret_cast<const QRgb*>(image.constScanLine(y));
        for (int x = 0; x < w; ++x)
            if (std::max({qRed(line[x]), qGreen(line[x]), qBlue(line[x])}) > 24) { ++column[static_cast<size_t>(x)]; ++row[static_cast<size_t>(y)]; }
    }
    // A few bright points are noise of the compression.
    const auto bars = [](const std::vector<int>& bright, int across) {
        const int size = static_cast<int>(bright.size());
        const auto black = [&](int i) { return bright[static_cast<size_t>(i)] * 200 <= across * 3; };
        int first = 0, last = 0;
        while (first < size / 2 && black(first)) ++first;
        while (last < size / 2 && black(size - 1 - last)) ++last;
        if (std::min(first, last) * 50 < size || (size - first - last) * 4 < size) return std::pair{0, 0};
        return std::pair{first + 2, last + 2}; // The edge of a bar is blurred.
    };
    const auto [left, right] = bars(column, h);
    const auto [top, bottom] = bars(row, w);
    return left || top ? picture.copy(left, top, w - left - right, h - top - bottom) : picture;
}

// Every contact picture is shown in the same frame, so that the report below it does
// not jump. The whole picture is kept in its own shape, enlarged or reduced to fit. What
// is left of the frame continues its edges: mirrored, blurred and blended in, so that sea
// and sky go on. The scale is that of the screen, for sharp pictures on a Mac.
inline constexpr QSize PICTURE_FRAME{320, 180};
inline QImage framed_picture(const QImage& picture, qreal scale = 1.0) {
    if (picture.isNull()) return {};
    const QSize size = (QSizeF(PICTURE_FRAME) * scale).toSize();
    const QImage whole = without_bars(picture);
    QImage fitted(whole.size().scaled(size, Qt::KeepAspectRatio).expandedTo({1, 1}), QImage::Format_RGB32);
    if (fitted.isNull()) return {};
    fitted.fill(QColor(24, 26, 28)); // Behind a transparent picture.
    {
        QPainter painter(&fitted);
        painter.drawImage(0, 0, whole.scaled(fitted.size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation));
    }
    const int w = fitted.width(), h = fitted.height(), x = (size.width() - w) / 2, y = (size.height() - h) / 2;
    const bool beside = x > 0, above = y > 0;
    QImage frame(size, QImage::Format_RGB32);
    frame.fill(QColor(24, 26, 28));
    if (beside || above) {
        const QImage mirror = fitted.transformed(beside ? QTransform::fromScale(-1, 1) : QTransform::fromScale(1, -1));
        QPainter painter(&frame);
        const int tiles = beside ? x / w + 1 : y / h + 1;
        for (int i = -tiles; i <= tiles; ++i)
            painter.drawImage(beside ? x + i * w : x, beside ? y : y + i * h, i % 2 ? mirror : fitted);
        painter.end();
        // Reduced and enlarged again in steps: a wide, smooth blur that costs next to nothing.
        QList<QSize> steps;
        for (QSize s = size; s.width() > PICTURE_FRAME.width() / 24; s /= 2) steps.prepend(s);
        for (auto step = steps.rbegin(); step != steps.rend(); ++step) frame = frame.scaled(*step, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        for (const QSize& step : steps) frame = frame.scaled(step, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        frame = frame.convertToFormat(QImage::Format_RGB32);
    }
    // The picture on it. Where it meets the rest of the frame, its edges fade into that.
    const int along = beside ? w : h, soft = std::max(1, std::min(along / 12, qRound(12 * scale)));
    for (int row = 0; row < h; ++row) {
        const auto* from = reinterpret_cast<const QRgb*>(fitted.constScanLine(row));
        auto* to = reinterpret_cast<QRgb*>(frame.scanLine(y + row)) + x;
        for (int column = 0; column < w; ++column) {
            const int at = beside ? column : row, edge = std::min(at, along - 1 - at) + 1;
            const int part = (beside || above) && edge < soft ? edge * 256 / soft : 256;
            const auto mix = [part](int over, int under) { return (over * part + under * (256 - part)) / 256; };
            to[column] = qRgb(mix(qRed(from[column]), qRed(to[column])), mix(qGreen(from[column]), qGreen(to[column])), mix(qBlue(from[column]), qBlue(to[column])));
        }
    }
    frame.setDevicePixelRatio(scale);
    return frame;
}
