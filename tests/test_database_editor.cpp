// The database editor's window: every group with every field, and a change made in it.
#include "DatabaseEditor.hpp"
#include <QAbstractItemModel>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QImage>
#include <QPushButton>
#include <QTabWidget>
#include <QKeyEvent>
#include <QLineEdit>
#include <QSettings>
#include <QTableView>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <cstdio>
#include <cstdlib>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "CHECK failed line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)
namespace fs = std::filesystem;

int main(int argc, char** argv) {
    const fs::path source = HARPOON_SOURCE_DIR, root = fs::temp_directory_path() / "harpoon_database_editor_test";
    fs::remove_all(root);
    fs::create_directories(root);
    player_folder::elsewhere() = root / "player";
    fs::copy(source / "database", root / "database", fs::copy_options::recursive);
    std::ofstream(root / "database/ships/bad.json") << "{";
    QApplication app(argc, argv);
    CHECK(DatabaseEditor::title(database::Pointer("/game_attributes/max_speed_kts"), true) == "Max speed, kt");
    CHECK(DatabaseEditor::title(database::Pointer("/sensors/0/sensor_id"), true) == "Sensors: 1: sensor ID");

    DatabaseEditor window(root);
    window.show();
    auto* table = window.findChildren<QTableView*>().back();
    QTreeWidget *groups = nullptr, *form = nullptr;
    for (auto* tree : window.findChildren<QTreeWidget*>()) (tree->headerItem()->text(0) == "Database" ? groups : form) = tree;
    CHECK(groups && form);
    int records = 0;
    for (const bool all : {false, true}) {
        window.findChild<QCheckBox*>()->setChecked(all);
        for (QTreeWidgetItemIterator at(groups); *at; ++at) {
            groups->setCurrentItem(*at);
            const auto* model = table->model();
            CHECK(model->rowCount() == (*at)->text(1).toInt() && model->columnCount() > 3);
            if (all && !(*at)->parent()) records += model->rowCount();
            for (int row = 0; row < model->rowCount(); ++row) {
                table->setCurrentIndex(model->index(row, 1));
                CHECK(form->topLevelItemCount() > 5 || model->index(row, 0).data().toString().contains("cannot be read"));
            }
            QApplication::processEvents();
        }
    }
    CHECK(records == static_cast<int>(database::Catalog(root).records().size()));

    // GR-071: the ships of one era.
    groups->setCurrentItem(groups->topLevelItem(0));
    auto* era = window.findChild<QComboBox*>("era");
    const int every = table->model()->rowCount();
    CHECK(era && !era->isHidden());
    era->setCurrentText("WWII");
    const int wartime = table->model()->rowCount();
    CHECK(wartime >= 17 && wartime < every);
    window.findChild<QLineEdit*>("search")->setText("1941");
    QApplication::processEvents();
    CHECK(table->model()->rowCount() >= 4 && table->model()->rowCount() < wartime);
    window.findChild<QLineEdit*>("search")->clear();
    era->setCurrentIndex(0);
    CHECK(table->model()->rowCount() == every);

    // GR-077: a picture of one's own, given back, and what cannot be one. The record is not changed.
    {
        groups->setCurrentItem(groups->topLevelItem(0));
        auto* tabs = window.findChild<QTabWidget*>();
        CHECK(tabs->tabText(1) == "Picture" && tabs->isTabVisible(1));
        tabs->setCurrentIndex(1);
        auto* path = window.findChild<QLineEdit*>("picturePath");
        const QString usual = path->text(); // The picture that comes with the game, or none.
        CHECK(path->isEnabled());
        QImage mine(64, 36, QImage::Format_RGB32);
        mine.fill(Qt::red);
        const auto file = root / "my, own.png"; // A comma is no trouble.
        CHECK(mine.save(QString::fromStdString(file.string())));
        int told = 0;
        QObject::connect(&window, &DatabaseEditor::picturesChanged, [&] { ++told; });
        const auto give = [&](const QString& text) {
            path->setText(text);
            path->setModified(true);
            emit path->editingFinished();
        };
        give(QString::fromStdString((root / "missing.png").string()));
        CHECK(!told && path->text() == usual);
        give(QString::fromStdString((root / "database/ships/bad.json").string()));
        CHECK(!told && path->text() == usual);
        give(QString::fromStdString(file.string()));
        CHECK(told == 1 && path->text().endsWith("my, own.png") && !window.isWindowModified());
        window.findChild<QPushButton*>("pictureDefault")->click();
        CHECK(told == 2 && path->text() == usual);
        const auto sensors = groups->findItems("Sensors", Qt::MatchExactly);
        CHECK(sensors.size() == 1);
        groups->setCurrentItem(sensors.front());
        CHECK(!tabs->isTabVisible(1));
        groups->setCurrentItem(groups->topLevelItem(0));
        tabs->setCurrentIndex(0);
    }

    // Type a new speed into the form, wrong and right.
    groups->setCurrentItem(groups->topLevelItem(0));
    const auto speed = [&] {
        for (QTreeWidgetItemIterator at(form); *at; ++at) if ((*at)->text(0) == "Max speed, kt") return *at;
        CHECK(false); return form->topLevelItem(0);
    };
    const QString before = speed()->text(1);
    const auto type = [&](const QString& text) {
        auto* item = speed();
        form->setCurrentItem(item);
        QApplication::processEvents();
        form->editItem(item, 1);
        auto* input = form->viewport()->findChild<QLineEdit*>();
        CHECK(input && input->text() == item->text(1));
        input->setText(text);
        QKeyEvent enter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
        QApplication::sendEvent(input, &enter);
        for (int i = 0; i < 5; ++i) QApplication::processEvents();
        QApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    };
    type("fast");
    CHECK(speed()->text(1) == before && !window.isWindowModified());
    type("12.5");
    CHECK(speed()->text(1) == "12.5" && window.isWindowModified());
    fs::remove_all(root);
    std::printf("database editor: ok\n");
    std::fflush(stdout);
    std::_Exit(0); // Without the question about unsaved changes, and without storing the window's place.
}
