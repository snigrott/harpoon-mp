#include "MainWindow.hpp"

#include <QApplication>
#include <QMessageBox>
#include <cstring>

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    QApplication::setApplicationName("Harpoon MP");
    QApplication::setApplicationVersion(QStringLiteral(HARPOON_MP_VERSION));

    const Side side = (argc > 1 && std::strcmp(argv[1], "red") == 0) ? Side::Red : Side::Blue;
    const QString host = argc > 2 ? QString::fromLocal8Bit(argv[2]) : QStringLiteral("127.0.0.1");

    MainWindow window(side, host);
    window.show();
    return app.exec();
}
