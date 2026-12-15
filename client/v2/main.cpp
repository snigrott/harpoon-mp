#include "MainWindow.hpp"

#include <QApplication>
#include <QMessageBox>
#include <cstring>

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    QApplication::setApplicationName("Harpoon MP");
    QApplication::setApplicationVersion(QStringLiteral(HARPOON_MP_VERSION));

    Side side = Side::Blue;
    if (argc > 1 && std::strcmp(argv[1], "red") == 0) side = Side::Red;
    else if (argc > 1 && std::strcmp(argv[1], "neutral") == 0) side = Side::Neutral;
    const QString host = argc > 2 ? QString::fromLocal8Bit(argv[2]) : QStringLiteral("127.0.0.1");

    MainWindow window(side, host);
    window.show();
    return app.exec();
}
