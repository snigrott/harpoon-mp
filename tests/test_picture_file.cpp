// GR-077: a WebP picture is read, a broken one is not.
#include "PictureFile.hpp"
#include <QTemporaryDir>
#include <cstdio>

int main() {
    static const unsigned char red[]{82,73,70,70,28,0,0,0,87,69,66,80,86,80,56,76,15,0,0,0,47,2,64,0,0,7,16,253,143,254,7,34,162,255,1,0};
    QTemporaryDir folder;
    const auto write = [&](const char* name, qint64 length) {
        QFile file(folder.filePath(name));
        if (file.open(QIODevice::WriteOnly)) file.write(reinterpret_cast<const char*>(red), length);
        return file.fileName();
    };
    const QImage image = read_picture(write("red.WEBP", sizeof(red)));
    if (image.width() != 3 || image.height() != 2 || image.pixelColor(2, 1) != QColor(255, 0, 0)) { std::fputs("not read\n", stderr); return 1; }
    // Small or large, wide or tall: always the same frame, with the whole picture in the middle.
    for (const QSize size : {QSize(3, 2), QSize(4000, 500), QSize(200, 900)}) {
        QImage any(size, QImage::Format_RGB32);
        any.fill(Qt::red);
        const QImage frame = framed_picture(any, 2.0);
        if (frame.size() != PICTURE_FRAME * 2 || frame.deviceIndependentSize().toSize() != PICTURE_FRAME ||
            frame.pixelColor(frame.width() / 2, frame.height() / 2) != QColor(255, 0, 0)) { std::fputs("not framed\n", stderr); return 1; }
    }
    // The rest of the frame continues the picture instead of being black.
    {
        QImage tall(200, 900, QImage::Format_RGB32);
        tall.fill(QColor(200, 210, 220));
        const QImage frame = framed_picture(tall);
        for (int x = 0; x < frame.width(); ++x) // No seam where the picture ends.
            if (std::abs(frame.pixelColor(x, 90).green() - 210) > 6) { std::fputs("seam\n", stderr); return 1; }
        const QColor corner = frame.pixelColor(2, 90);
        if (std::abs(corner.red() - 200) > 6 || std::abs(corner.blue() - 220) > 6) { std::fputs("bars left\n", stderr); return 1; }
    }
    // Bars in the file go, on both sides only; a dark side and a dark picture stay.
    {
        QImage barred(400, 200, QImage::Format_RGB32);
        barred.fill(Qt::black);
        if (without_bars(barred).size() != barred.size()) { std::fputs("black picture cut\n", stderr); return 1; }
        QPainter(&barred).fillRect(100, 0, 300, 200, Qt::white);
        if (without_bars(barred).size() != barred.size()) { std::fputs("dark side cut\n", stderr); return 1; }
        QPainter(&barred).fillRect(300, 0, 100, 200, Qt::black);
        if (without_bars(barred).size() != QSize(196, 200)) { std::fputs("bars in the file\n", stderr); return 1; }
    }
    if (!framed_picture({}).isNull()) return 1;
    return read_picture(write("broken.webp", 10)).isNull() ? 0 : 1;
}
