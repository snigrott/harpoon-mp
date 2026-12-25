#include "ClientLog.hpp"
#include "MainWindow.hpp"
#include "Theme.hpp"
#include "harpoon_version.hpp"

#include <QApplication>
#include <QSettings>
#include <QMessageBox>
#include <cstdio>

int main(int argc, char** argv) {
    // Read application-specific arguments before Qt processes argv.
    Side side = Side::Blue;
    if (argc > 1 && !parse_player_side(argv[1], side)) {
        std::fprintf(stderr, "Invalid player side: %s. Use blue, red or neutral.\n", argv[1]);
        return 1;
    }
    const QString host = argc > 2 ? QString::fromLocal8Bit(argv[2]) : QStringLiteral("127.0.0.1");
    client_log::open(side);
    std::fprintf(stderr, "Harpoon MP requested player side: %s\n", player_side_name(side));
    QApplication app(argc, argv);
    QApplication::setApplicationName("Harpoon MP");
    QApplication::setApplicationVersion(QStringLiteral(HARPOON_MP_VERSION));

    theme::apply(app, theme::find(QSettings("Harpoon MP", "Client").value("theme").toString()));

    MainWindow window(side, host);
    window.show();
    return app.exec();
}
