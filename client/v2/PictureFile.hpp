#pragma once

// GR-077. Reads a contact picture: WebP with libwebp, everything else with Qt.
#include <QFile>
#include <QImage>
#include <QPainter>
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

// Every contact picture is shown in the same frame, so that the report below it does
// not jump. The whole picture is kept: enlarged or reduced to fit, with bars where its
// shape differs. The scale is that of the screen, for sharp pictures on a Mac.
inline constexpr QSize PICTURE_FRAME{320, 180};
inline QImage framed_picture(const QImage& picture, qreal scale = 1.0) {
    if (picture.isNull()) return {};
    QImage frame(PICTURE_FRAME * scale, QImage::Format_RGB32);
    frame.fill(QColor(24, 26, 28));
    const QImage fitted = picture.scaled(frame.size(), Qt::KeepAspectRatio, Qt::SmoothTransformation);
    QPainter painter(&frame);
    painter.drawImage((frame.width() - fitted.width()) / 2, (frame.height() - fitted.height()) / 2, fitted);
    painter.end();
    frame.setDevicePixelRatio(scale);
    return frame;
}
