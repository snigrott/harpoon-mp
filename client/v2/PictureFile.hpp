#pragma once

// GR-077. Reads a contact picture: WebP with libwebp, everything else with Qt.
#include <QFile>
#include <QImage>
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
