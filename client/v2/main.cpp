#include "start_game.hpp"
#include "ClientSettings.hpp"
#include "ClientLog.hpp"
#include "DatabaseEditor.hpp"
#include "MainWindow.hpp"
#include "PlayView.hpp"
#include "StartWindow.hpp"
#include "Theme.hpp"
#include "harpoon_version.hpp"

#include <QApplication>
#include <QDir>
#include <QMessageBox>
#include <QProcess>
#include <cstdio>
#include <cstring>

namespace {
void prepare(QApplication& app) {
    QApplication::setApplicationName("Harpoon MP");
    QApplication::setApplicationVersion(QStringLiteral(HARPOON_MP_VERSION));
    ClientSettings settings;
    play_view::settle(settings);
    theme::apply(app, theme::find(settings.value("theme").toString()));
}

// Without a side: choose everything in the start window. Or only the database editor,
// which harpoon_database opens too, but on Windows with a console.
int start(int argc, char** argv, bool database, const char* join = nullptr) { // join: the address, or "".
    QApplication app(argc, argv);
    const auto path = [](const QString& text) { return scenario_files::from_utf8(text.toStdString()); };
    const QDir program(QApplication::applicationDirPath());
    const auto root = start_game::find_root({path(QDir::currentPath()), path(program.path()), path(program.absoluteFilePath("..")),
        path(QStringLiteral(HARPOON_SOURCE_DIR))});
    // Started by a double click, the current folder may be anything. Maps, scenarios
    // and logs are looked for here from now on, by the server as well.
    if (root) QDir::setCurrent(QString::fromStdString(scenario_files::utf8(*root)));
    if (root) player_folder::gather(*root);
    client_log::open("start");
    prepare(app);
    if (database) {
        try {
            if (!root) throw std::runtime_error("The game's files were not found.");
            DatabaseEditor editor(*root);
            editor.show();
            return app.exec();
        } catch (const std::exception& problem) {
            QMessageBox::critical(nullptr, "Database Editor", QString::fromUtf8(problem.what()));
            return 1;
        }
    }
    StartWindow window(root.value_or(std::filesystem::path{}));
    if (join) window.openJoin(QString::fromLocal8Bit(join));
    window.show();
    return app.exec();
}
}

int main(int argc, char** argv) {
    if (argc == 1 || (argc == 2 && std::strcmp(argv[1], "--start") == 0)) return start(argc, argv, false);
    if (argc == 2 && std::strcmp(argv[1], "--database") == 0) return start(argc, argv, true);
    // Join a Game, with the address if one is given.
    if (argc <= 3 && std::strcmp(argv[1], "--join") == 0) return start(argc, argv, false, argc == 3 ? argv[2] : "");
    // Read application-specific arguments before Qt processes argv.
    Side side = Side::Blue;
    if (!parse_player_side(argv[1], side)) {
        std::fprintf(stderr, "Invalid player side: %s. Use blue, red or neutral, or no side to choose in a window.\n", argv[1]);
        return 1;
    }
    const QString host = argc > 2 ? QString::fromLocal8Bit(argv[2]) : QStringLiteral("127.0.0.1");
    player_folder::gather(client_root());
    client_log::open(player_side_name(side));
    std::fprintf(stderr, "Harpoon MP requested player side: %s\n", player_side_name(side));
    QApplication app(argc, argv);
    prepare(app);

    MainWindow window(side, host);
    // There is no start window behind this one.
    QObject::connect(&window, &MainWindow::joinAnother, &window, [&window] {
        if (window.close()) QProcess::startDetached(QApplication::applicationFilePath(), {"--join"});
    }, Qt::QueuedConnection);
    window.show();
    return app.exec();
}
