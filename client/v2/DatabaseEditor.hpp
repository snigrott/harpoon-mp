#pragma once

#include "database_catalog.hpp"
#include "MediaCues.hpp"
#include <QMainWindow>
#include <QSet>
#include <QStyledItemDelegate>
#include <functional>
#include <memory>

class ContactPicture;
class QAction;
class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QSplitter;
class QTableView;
class QTabWidget;
class QTreeWidget;
class QTreeWidgetItem;
class RecordTable;

// Shows and changes the game's database: a table of many records and a form for
// one. What a field may hold comes from database/schemas, so a new field there
// needs no code here. It is the same window in harpoon_database and in the game.
class DatabaseEditor : public QMainWindow {
    Q_OBJECT
public:
    // Throws when the schemas cannot be read.
    explicit DatabaseEditor(const std::filesystem::path& root, QWidget* parent = nullptr, database::Scope scope = database::Scope::Player);
    ~DatabaseEditor() override;
    void bringUp(); // Shows it, with the files as they are now unless there are changes.

    // Texts for people: "Max speed, kt" for max_speed_kts.
    static QString title(const database::Pointer& where, bool whole);

signals:
    void saved();
    void picturesChanged();

protected:
    void closeEvent(QCloseEvent* event) override;

private:
    friend class RecordTable;
    void buildActions();
    QWidget* buildList();
    QWidget* buildForm();
    void fillGroups();
    void fillTable(database::Record* wanted = nullptr);
    void fillForm();
    void fillUsers();
    QWidget* buildPicture();
    void fillPicture();
    void linkPicture(const QString& path); // Empty: none of its own.
    void refresh(bool structure); // Later, when no cell is being edited any more.
    void showHelp(const database::Field* field, const QString& problem = {});
    void refuse(const QString& why);

    bool change(const std::vector<std::tuple<database::Record*, const database::Field*, QString>>& cells);
    void addToList();
    void removeField();
    void goTo();
    void select(database::Record* record);
    void createRecord();
    void duplicate();
    void removeRecord();
    void copyCells();
    void pasteCells();
    void clearCells();
    void importCsv();
    void exportCsv();
    bool save();
    bool mayDiscard();
    void readAgain();
    std::vector<QModelIndex> selectedCells() const;
    const database::Field* formField(const QTreeWidgetItem* item) const;

    std::unique_ptr<database::Catalog> catalog_;
    RecordTable* model_{nullptr};
    database::Record* current_{nullptr};
    std::vector<database::Record*> visited_;
    std::vector<database::Field> formFields_;
    QSet<QString> open_; // Groups that are unfolded in the form.
    QString wantedField_;
    bool editWanted_{false}, structure_{false}, pending_{false}, filling_{false};

    QSplitter* split_{nullptr};
    QTreeWidget *groups_{nullptr}, *form_{nullptr};
    QTableView *names_{nullptr}, *table_{nullptr};
    QLineEdit *search_{nullptr}, *fieldSearch_{nullptr};
    QComboBox *era_{nullptr}, *country_{nullptr}, *show_{nullptr};
    QCheckBox* allFields_{nullptr};
    QLabel *heading_{nullptr}, *file_{nullptr}, *help_{nullptr}, *state_{nullptr}, *shown_{nullptr};
    QWidget* picturePage_{nullptr};
    ContactPicture* picture_{nullptr};
    QLineEdit* picturePath_{nullptr};
    QLabel* pictureNote_{nullptr};
    QPushButton *pictureChoose_{nullptr}, *pictureDefault_{nullptr};
    std::filesystem::path gameImages_; // Come with the game, never changed here.
    std::filesystem::path images_; // GR-077: the pictures and which record has which.
    media::PictureLibrary library_;
    QListWidget *problems_{nullptr}, *users_{nullptr};
    QTabWidget* tabs_{nullptr};
    QPushButton *add_{nullptr}, *remove_{nullptr}, *goTo_{nullptr}, *back_{nullptr};
    QAction *save_{nullptr}, *undo_{nullptr}, *redo_{nullptr}, *duplicate_{nullptr}, *delete_{nullptr}, *restore_{nullptr};
};
