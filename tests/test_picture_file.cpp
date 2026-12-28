// GR-074: a WebP picture is read, a broken one is not.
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
    return read_picture(write("broken.webp", 10)).isNull() ? 0 : 1;
}
