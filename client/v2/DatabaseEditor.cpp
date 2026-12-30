#include "DatabaseEditor.hpp"
#include "ContactPicture.hpp"
#include "ClientSettings.hpp"
#include "game_era.hpp"

#include "Theme.hpp"

#include <QAbstractTableModel>
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QCloseEvent>
#include <QComboBox>
#include <QCompleter>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollBar>
#include <QSplitter>
#include <QStatusBar>
#include <QTableView>
#include <QTableWidget>
#include <QTabWidget>
#include <QTimer>
#include <QToolBar>
#include <QTreeWidget>
#include <QVBoxLayout>

using database::Field;
using database::Json;
using database::Pointer;
using database::Record;

namespace {
QString qt(const std::string& text) { return QString::fromStdString(text); }
constexpr int FIELD = Qt::UserRole, PLACE = Qt::UserRole + 1, LIST = Qt::UserRole + 2;

QString name_of(const database::Catalog& catalog, int kind, const Json& id) {
    if (!id.is_number_integer()) return {};
    const auto* record = catalog.find(kind, id.get<int64_t>());
    return record ? qt(record->name()) : QString("not in the database");
}
bool within(const Pointer& inner, const Pointer& outer) {
    const auto a = inner.to_string(), b = outer.to_string();
    return a == b || a.rfind(b + "/", 0) == 0;
}
int reference(const Pointer& where) {
    if (where.empty() || where.parent_pointer().empty()) return -1;
    return database::refers_to(where.back());
}

// Opens the right kind of input for a field: a choice, another record, or text.
class FieldDelegate : public QStyledItemDelegate {
public:
    std::function<const Field*(const QModelIndex&)> field;
    std::function<QString(const QModelIndex&)> text;
    std::function<void(const QModelIndex&, const QString&)> commit;
    const database::Catalog* catalog = nullptr;

    explicit FieldDelegate(QObject* parent) : QStyledItemDelegate(parent) {}

    QWidget* createEditor(QWidget* parent, const QStyleOptionViewItem&, const QModelIndex& index) const override {
        const Field* f = field(index);
        if (!f) return nullptr;
        QStringList choices;
        const int other = f->schema.is_object() && json_schema::allows(f->schema, "array") ? -1 : reference(f->where);
        if (f->schema.contains("enum")) { for (const auto& choice : f->schema["enum"]) if (!choice.is_null()) choices << qt(database::to_text(&choice)); }
        else if (json_schema::types(f->schema).size() && json_schema::allows(f->schema, "boolean") && !json_schema::allows(f->schema, "string")) choices << "true" << "false";
        if (choices.isEmpty() && other < 0) return new QLineEdit(parent);
        auto* box = new QComboBox(parent);
        box->addItem("", ""); // Takes the value away.
        if (other >= 0) {
            QStringList names;
            for (const auto& record : catalog->records()) if (record->kind == other && record->data.is_object()) names << QString("%1  (%2)").arg(qt(record->name())).arg(record->id());
            names.sort(Qt::CaseInsensitive);
            for (const auto& name : names) box->addItem(name, name.section('(', -1).chopped(1));
            box->setEditable(true);
            box->setInsertPolicy(QComboBox::NoInsert);
            box->completer()->setFilterMode(Qt::MatchContains);
            box->completer()->setCompletionMode(QCompleter::PopupCompletion);
        } else for (const auto& choice : choices) box->addItem(choice, choice);
        box->setMaxVisibleItems(20);
        connect(box, &QComboBox::activated, this, [this, box] {
            auto* self = const_cast<FieldDelegate*>(this);
            emit self->commitData(box);
            emit self->closeEditor(box);
        });
        return box;
    }
    void setEditorData(QWidget* editor, const QModelIndex& index) const override {
        const QString now = text(index);
        if (auto* box = qobject_cast<QComboBox*>(editor)) { const int at = box->findData(now); if (at >= 0) box->setCurrentIndex(at); else box->setEditText(now); if (box->lineEdit()) box->lineEdit()->selectAll(); }
        else static_cast<QLineEdit*>(editor)->setText(now);
    }
    void setModelData(QWidget* editor, QAbstractItemModel*, const QModelIndex& index) const override {
        QString now;
        if (auto* box = qobject_cast<QComboBox*>(editor)) {
            const QString typed = box->currentText();
            const int at = box->findText(typed, Qt::MatchFixedString);
            now = at >= 0 ? box->itemData(at).toString() : typed;
        } else now = static_cast<QLineEdit*>(editor)->text();
        if (now != text(index)) commit(index, now);
    }
    void updateEditorGeometry(QWidget* editor, const QStyleOptionViewItem& option, const QModelIndex&) const override {
        QRect box = option.rect;
        box.setWidth(std::max(box.width(), qobject_cast<QComboBox*>(editor) ? std::min(editor->sizeHint().width(), 420) : 90));
        editor->setGeometry(box);
    }
};
}

QString DatabaseEditor::title(const Pointer& where, bool whole) {
    static const std::map<QString, QString> units{{"kts", "kt"}, {"nm", "nm"}, {"m", "m"}, {"t", "t"}, {"kg", "kg"}, {"l", "l"}, {"cm", "cm"}, {"mm", "mm"},
        {"sec", "s"}, {"deg", "°"}, {"ft", "ft"}, {"pct", "%"}, {"hz", "Hz"}, {"db", "dB"}, {"us", "µs"}, {"w", "W"}, {"mps", "m/s"}, {"dp", "points"}};
    static const QStringList capitals{"id", "esm", "aa", "ciws", "rf", "eccm", "aip", "url", "ooda", "cic", "prf", "vlf", "lf", "lmf", "mf", "hf", "cmo", "tnt", "uav", "v"};
    QStringList steps;
    for (Pointer at = where; !at.empty(); at.pop_back()) steps.prepend(qt(at.back()));
    if (!whole) steps = {steps.last()};
    else if (steps.size() > 1 && (steps.first() == "game_attributes" || steps.first() == "characteristics")) steps.removeFirst();
    QStringList words;
    QString unit;
    for (const auto& step : steps) {
        bool number = false;
        if (const int at = step.toInt(&number); number) { words << QString::number(at + 1); continue; }
        auto parts = step.split('_', Qt::SkipEmptyParts);
        if (parts.size() > 1 && units.count(parts.last())) { unit = units.at(parts.last()); parts.removeLast(); }
        for (auto& part : parts) if (capitals.contains(part.toLower())) part = part.toUpper();
        words << parts.join(' ');
    }
    QString text = words.join(": ");
    if (!text.isEmpty()) text[0] = text[0].toUpper();
    return unit.isEmpty() ? text : text + ", " + unit;
}

// The records of one group. The columns are fields of the schema.
class RecordTable : public QAbstractTableModel {
public:
    explicit RecordTable(DatabaseEditor* editor) : QAbstractTableModel(editor), editor_(editor) {}

    int kind = 0;
    std::vector<Record*> rows;
    std::vector<Field> columns;

    void show(int which, std::vector<Record*> records, std::vector<Field> fields) {
        beginResetModel();
        if (which != kind || !fields.size()) sorted_ = 0, down_ = false;
        const std::string by = which == kind && sorted_ < static_cast<int>(columns.size()) ? columns[static_cast<size_t>(sorted_)].where.to_string() : "/name";
        kind = which; rows = std::move(records); columns = std::move(fields);
        sorted_ = 0;
        for (size_t i = 0; i < columns.size(); ++i) if (columns[i].where.to_string() == by) sorted_ = static_cast<int>(i);
        order();
        endResetModel();
    }
    void sortBy(int column) {
        beginResetModel();
        down_ = column == sorted_ && !down_;
        sorted_ = column;
        order();
        endResetModel();
    }
    int sorted() const { return sorted_; }
    Qt::SortOrder direction() const { return down_ ? Qt::DescendingOrder : Qt::AscendingOrder; }
    void renew() { if (!rows.empty()) emit dataChanged(index(0, 0), index(rowCount({}) - 1, columnCount({}) - 1)); }

    int rowCount(const QModelIndex& parent) const override { return parent.isValid() ? 0 : static_cast<int>(rows.size()); }
    int columnCount(const QModelIndex& parent) const override { return parent.isValid() ? 0 : static_cast<int>(columns.size()); }
    const Field& field(const QModelIndex& at) const { return columns[static_cast<size_t>(at.column())]; }
    Record& record(const QModelIndex& at) const { return *rows[static_cast<size_t>(at.row())]; }
    bool canEdit(const QModelIndex& at) const { const auto& f = field(at); return record(at).data.is_object() && !f.list && f.where.to_string() != std::string("/") + record(at).about().id_key; }

    QVariant headerData(int section, Qt::Orientation orientation, int role) const override {
        if (orientation != Qt::Horizontal || section >= static_cast<int>(columns.size())) return {};
        const auto& f = columns[static_cast<size_t>(section)];
        if (role == Qt::DisplayRole) return DatabaseEditor::title(f.where, true);
        if (role == Qt::ToolTipRole) return qt(database::label(f.where));
        if (role == Qt::TextAlignmentRole) return static_cast<int>(Qt::AlignLeft | Qt::AlignVCenter);
        return {};
    }
    Qt::ItemFlags flags(const QModelIndex& at) const override {
        return at.isValid() ? Qt::ItemIsEnabled | Qt::ItemIsSelectable | (canEdit(at) ? Qt::ItemIsEditable : Qt::NoItemFlags) : Qt::NoItemFlags;
    }
    QVariant data(const QModelIndex& at, int role) const override {
        if (!at.isValid()) return {};
        const auto& r = record(at);
        const auto& f = field(at);
        const auto* value = r.data.is_object() ? database::get(r.data, f.where) : nullptr;
        if (role == Qt::DisplayRole) {
            if (!r.broken.empty()) return at.column() == 0 ? qt(r.name()) + "  (cannot be read)" : QString();
            if (value && value->is_array() && f.list) return QString(value->size() == 1 ? "%1 entry" : "%1 entries").arg(value->size());
            if (value && value->is_array() && value->empty()) return "none";
            const QString text = qt(database::to_text(value));
            if (value && reference(f.where) >= 0 && value->is_number()) return name_of(*editor_->catalog_, reference(f.where), *value) + " (" + text + ")";
            return text.size() > 200 ? text.left(200) + "…" : text;
        }
        if (role == Qt::EditRole) return qt(database::to_text(value));
        if (role == Qt::TextAlignmentRole) return static_cast<int>((value && value->is_number() ? Qt::AlignRight : Qt::AlignLeft) | Qt::AlignVCenter);
        const auto wrong = std::find_if(r.problems.begin(), r.problems.end(), [&](const auto& p) { return p.where.empty() ? at.column() == 0 : within(p.where, f.where); });
        const bool bad = wrong != r.problems.end() || !r.broken.empty() || (at.column() == 0 && !r.problems.empty());
        if (role == Qt::BackgroundRole && bad) { QColor c = theme::current().warning; c.setAlpha(60); return c; }
        if (role == Qt::ToolTipRole) {
            if (!r.broken.empty()) return qt(r.broken);
            if (wrong != r.problems.end()) return qt(database::describe(*wrong));
            if (at.column() == 0 && !r.problems.empty()) return qt(database::describe(r.problems.front()));
        }
        const bool fresh = r.changed() && (at.column() == 0 || !(r.saved.is_object() && (value ? database::get(r.saved, f.where) && *database::get(r.saved, f.where) == *value : !database::get(r.saved, f.where))));
        if (role == Qt::FontRole && fresh) { QFont font; font.setBold(true); return font; }
        if (role == Qt::ForegroundRole && fresh) return theme::current().listFriendly;
        const bool mine = at.column() == 0 && editor_->catalog_->scope() == database::Scope::Player && (r.mine() || r.differs());
        if (role == Qt::FontRole && mine) { QFont font; font.setItalic(true); return font; }
        if (role == Qt::ToolTipRole && mine) return QString(r.original.is_null() ? "Your own record" : "Your version of a record of the game");
        return {};
    }

private:
    void order() {
        if (columns.empty()) return;
        const auto& where = columns[static_cast<size_t>(sorted_)].where;
        std::stable_sort(rows.begin(), rows.end(), [&](const Record* a, const Record* b) {
            const auto* x = a->data.is_object() ? database::get(a->data, where) : nullptr;
            const auto* y = b->data.is_object() ? database::get(b->data, where) : nullptr;
            const bool has_x = x && !x->is_null(), has_y = y && !y->is_null();
            if (has_x != has_y) return has_x; // Empty ones last, whichever way.
            if (!has_x) return false;
            const int way = x->is_number() && y->is_number() ? (x->get<double>() < y->get<double>() ? -1 : x->get<double>() > y->get<double>() ? 1 : 0)
                : x->is_array() && y->is_array() ? static_cast<int>(x->size()) - static_cast<int>(y->size())
                : QString::compare(qt(database::to_text(x)), qt(database::to_text(y)), Qt::CaseInsensitive);
            return down_ ? way > 0 : way < 0;
        });
    }
    DatabaseEditor* editor_;
    int sorted_ = 0;
    bool down_ = false;
};

DatabaseEditor::DatabaseEditor(const std::filesystem::path& root, QWidget* parent, database::Scope scope)
    : QMainWindow(parent), catalog_(std::make_unique<database::Catalog>(root, scope)) {
    setWindowTitle(scope == database::Scope::Game ? "Database Editor: the files that come with the game[*]" : "Database Editor[*]");
    resize(1400, 820);
    images_ = player_folder::of(root) / "images";
    gameImages_ = root / "database" / "images";
    library_.load(images_, gameImages_);
    open_.insert("/game_attributes");
    model_ = new RecordTable(this);
    buildActions();
    split_ = new QSplitter(this);
    split_->setChildrenCollapsible(false);
    groups_ = new QTreeWidget(split_);
    groups_->setColumnCount(2);
    groups_->setHeaderLabels({"Database", ""});
    groups_->header()->setStretchLastSection(false);
    groups_->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    groups_->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    groups_->setMinimumWidth(170);
    split_->addWidget(groups_);
    split_->addWidget(buildList());
    split_->addWidget(buildForm());
    split_->setStretchFactor(1, 1);
    split_->setSizes({260, 700, 440});
    setCentralWidget(split_);
    state_ = new QLabel(this);
    statusBar()->addPermanentWidget(state_);
    ClientSettings settings;
    restoreGeometry(settings.value("database/geometry").toByteArray());
    split_->restoreState(settings.value("database/split").toByteArray());
    connect(groups_, &QTreeWidget::currentItemChanged, this, [this] { if (!filling_) { country_->setCurrentIndex(0); fillTable(); } });
    fillGroups();
    fillTable();
}
DatabaseEditor::~DatabaseEditor() = default;

void DatabaseEditor::bringUp() {
    if (!isVisible() && !catalog_->unsaved()) {
        try { visited_.clear(); current_ = nullptr; model_->show(0, {}, {}); catalog_->reload(); fillGroups(); fillTable(); }
        catch (const std::exception& problem) { QMessageBox::warning(this, "Database Editor", qt(problem.what())); }
    }
    show(); raise(); activateWindow();
}

void DatabaseEditor::buildActions() {
    auto* bar = addToolBar("Main");
    bar->setMovable(false);
    bar->setContextMenuPolicy(Qt::PreventContextMenu);
    bar->setToolButtonStyle(Qt::ToolButtonTextOnly);
    const auto act = [this](QMenu* menu, const QString& text, const QKeySequence& key, auto use) {
        auto* action = menu->addAction(text);
        action->setShortcut(key);
        connect(action, &QAction::triggered, this, use);
        return action;
    };
    auto* file = menuBar()->addMenu("&File");
    save_ = act(file, "Save", QKeySequence::Save, [this] { save(); });
    file->addSeparator();
    auto* in = act(file, "Import CSV…", QKeySequence("Ctrl+I"), [this] { importCsv(); });
    auto* out = act(file, "Export Table as CSV…", QKeySequence("Ctrl+E"), [this] { exportCsv(); });
    file->addSeparator();
    act(file, "Read Again", QKeySequence("F5"), [this] { readAgain(); });
    act(file, "Close", QKeySequence::Close, [this] { close(); });
    auto* edit = menuBar()->addMenu("&Edit");
    const auto step = [this](bool back) {
        auto* record = back ? catalog_->undo() : catalog_->redo();
        if (record && record->exists()) { if (record->kind == model_->kind) current_ = record; else select(record); }
        refresh(true);
    };
    undo_ = act(edit, "Undo", QKeySequence::Undo, [step] { step(true); });
    redo_ = act(edit, "Redo", QKeySequence::Redo, [step] { step(false); });
    edit->addSeparator();
    // These act on the table only, so that they do not take the keys of a text field.
    auto* copy = act(edit, "Copy Cells", QKeySequence::Copy, [this] { copyCells(); });
    auto* paste = act(edit, "Paste into Cells", QKeySequence::Paste, [this] { pasteCells(); });
    auto* clear = act(edit, "Clear Cells", QKeySequence::Delete, [this] { clearCells(); });
    for (auto* action : {copy, paste, clear}) action->setObjectName("cells");
    auto* record = menuBar()->addMenu("&Record");
    auto* fresh = act(record, "New…", QKeySequence::New, [this] { createRecord(); });
    duplicate_ = act(record, "Duplicate…", QKeySequence("Ctrl+D"), [this] { duplicate(); });
    duplicate_->setToolTip("Make one or more copies with other names or years, for example the ships of a class");
    delete_ = act(record, "Delete", {}, [this] { removeRecord(); });
    restore_ = act(record, "Restore Original", {}, [this] {
        if (!current_ || !current_->differs()) return;
        catalog_->edit({{current_, current_->original}});
        statusBar()->showMessage("Back to the version that comes with the game. Save to keep it.", 8000);
        refresh(false);
    });
    restore_->setToolTip("Give up your version of this record and use the one that comes with the game");
    restore_->setVisible(catalog_->scope() == database::Scope::Player);
    for (auto* action : {save_, undo_, redo_, fresh, duplicate_, delete_, in, out}) {
        if (action == undo_ || action == fresh || action == in) bar->addSeparator();
        bar->addAction(action);
    }
}

QWidget* DatabaseEditor::buildList() {
    auto* side = new QWidget(this);
    auto* column = new QVBoxLayout(side);
    column->setContentsMargins(4, 4, 4, 0);
    auto* row = new QHBoxLayout;
    search_ = new QLineEdit(side);
    search_->setObjectName("search");
    search_->setPlaceholderText("Search name, class, hull number, country, year or ID");
    search_->setClearButtonEnabled(true);
    era_ = new QComboBox(side);
    era_->setObjectName("era");
    era_->setToolTip("The period of a ship or aircraft. Records without one are always shown.");
    era_->addItem("All eras");
    for (const auto& era : game_era::ERAS) era_->addItem(era.name);
    country_ = new QComboBox(side);
    show_ = new QComboBox(side);
    show_->addItems({"All records", "Not saved", "With problems"});
    if (catalog_->scope() == database::Scope::Player) show_->addItem("My records");
    allFields_ = new QCheckBox("All fields", side);
    allFields_->setToolTip("Also show sources, notes, reference data and fields that are empty everywhere");
    row->addWidget(search_, 1);
    row->addWidget(era_);
    row->addWidget(country_);
    row->addWidget(show_);
    row->addWidget(allFields_);
    column->addLayout(row);

    // The names stay in place while the fields scroll: two views of one table.
    auto* pair = new QHBoxLayout;
    pair->setSpacing(0);
    names_ = new QTableView(side);
    table_ = new QTableView(side);
    auto* delegate = new FieldDelegate(this);
    delegate->catalog = catalog_.get();
    delegate->field = [this](const QModelIndex& at) { return model_->canEdit(at) ? &model_->field(at) : nullptr; };
    delegate->text = [this](const QModelIndex& at) { return model_->data(at, Qt::EditRole).toString(); };
    delegate->commit = [this](const QModelIndex& at, const QString& text) { change({{&model_->record(at), &model_->field(at), text}}); };
    for (auto* view : {names_, table_}) {
        view->setModel(model_);
        view->setItemDelegate(delegate);
        view->setAlternatingRowColors(true);
        view->setWordWrap(false);
        view->verticalHeader()->hide();
        view->verticalHeader()->setDefaultSectionSize(24);
        view->verticalHeader()->setSectionResizeMode(QHeaderView::Fixed);
        view->horizontalHeader()->setHighlightSections(false);
        view->horizontalHeader()->setSortIndicatorShown(true);
        view->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
        view->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
        view->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed | QAbstractItemView::AnyKeyPressed);
        view->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(view->horizontalHeader(), &QHeaderView::sectionClicked, this, [this](int section) { auto* keep = current_; model_->sortBy(section); fillTable(keep); });
        connect(view, &QWidget::customContextMenuRequested, this, [this, view](const QPoint& at) {
            QMenu menu(this);
            menu.addActions({duplicate_, restore_, delete_});
            menu.addSeparator();
            for (auto* action : findChildren<QAction*>("cells")) menu.addAction(action);
            menu.exec(view->viewport()->mapToGlobal(at));
        });
    }
    names_->setSelectionModel(table_->selectionModel());
    names_->setFixedWidth(270);
    names_->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    names_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOn); // As tall as the other, so that the rows line up.
    table_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOn);
    names_->horizontalHeader()->setStretchLastSection(true);
    names_->setFrameShape(QFrame::NoFrame);
    table_->setFrameShape(QFrame::NoFrame);
    connect(table_->verticalScrollBar(), &QScrollBar::valueChanged, names_->verticalScrollBar(), &QScrollBar::setValue);
    connect(names_->verticalScrollBar(), &QScrollBar::valueChanged, table_->verticalScrollBar(), &QScrollBar::setValue);
    connect(table_->selectionModel(), &QItemSelectionModel::currentChanged, this, [this](const QModelIndex& now) {
        if (filling_ || !now.isValid()) return;
        auto* record = &model_->record(now);
        const bool other = record != current_;
        current_ = record;
        wantedField_ = qt(model_->field(now).where.to_string());
        if (other) fillForm();
        else if (auto items = form_->findItems("*", Qt::MatchWildcard | Qt::MatchRecursive); !items.isEmpty())
            for (auto* item : items) if (item->data(0, PLACE).toString() == wantedField_) { form_->setCurrentItem(item); break; }
        showHelp(&model_->field(now));
    });
    pair->addWidget(names_);
    pair->addWidget(table_, 1);
    column->addLayout(pair, 1);
    shown_ = new QLabel(side);
    column->addWidget(shown_);

    connect(search_, &QLineEdit::textChanged, this, [this] { fillTable(current_); });
    for (auto* box : {era_, country_}) connect(box, &QComboBox::currentIndexChanged, this, [this] { if (!filling_) fillTable(current_); });
    connect(show_, &QComboBox::currentIndexChanged, this, [this] { fillTable(current_); });
    connect(allFields_, &QCheckBox::toggled, this, [this] { fillTable(current_); });
    return side;
}

QWidget* DatabaseEditor::buildForm() {
    auto* side = new QWidget(this);
    side->setMinimumWidth(300);
    auto* column = new QVBoxLayout(side);
    column->setContentsMargins(4, 4, 4, 0);
    auto* top = new QHBoxLayout;
    heading_ = new QLabel(side);
    heading_->setTextFormat(Qt::PlainText);
    heading_->setWordWrap(true);
    heading_->setStyleSheet("font-size: 15px; font-weight: bold;");
    back_ = new QPushButton("Back", side);
    back_->setToolTip("To the record you came from");
    top->addWidget(heading_, 1);
    top->addWidget(back_);
    column->addLayout(top);
    file_ = new QLabel(side);
    file_->setTextFormat(Qt::PlainText);
    file_->setWordWrap(true);
    file_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    column->addWidget(file_);
    problems_ = new QListWidget(side);
    problems_->setWordWrap(true);
    problems_->setMaximumHeight(96);
    problems_->setStyleSheet(theme::styled("color: @warning;"));
    column->addWidget(problems_);

    tabs_ = new QTabWidget(side);
    auto* page = new QWidget(tabs_);
    auto* inner = new QVBoxLayout(page);
    inner->setContentsMargins(0, 4, 0, 0);
    fieldSearch_ = new QLineEdit(page);
    fieldSearch_->setPlaceholderText("Find a field");
    fieldSearch_->setClearButtonEnabled(true);
    inner->addWidget(fieldSearch_);
    form_ = new QTreeWidget(page);
    form_->setColumnCount(2);
    form_->setHeaderLabels({"Field", "Value"});
    form_->setAlternatingRowColors(true);
    form_->setColumnWidth(0, 210);
    form_->setEditTriggers(QAbstractItemView::NoEditTriggers); // Only the value: see below.
    auto* delegate = new FieldDelegate(this);
    delegate->catalog = catalog_.get();
    const auto item = [this](const QModelIndex& at) {
        auto* found = form_->topLevelItem(0);
        QList<int> way;
        for (auto i = at; i.isValid(); i = i.parent()) way.prepend(i.row());
        for (int n = 0; n < way.size(); ++n) found = n ? found->child(way[n]) : form_->topLevelItem(way[n]);
        return found;
    };
    delegate->field = [this, item](const QModelIndex& at) { return at.column() == 1 ? formField(item(at)) : nullptr; };
    delegate->text = [this, item](const QModelIndex& at) { const auto* f = formField(item(at)); return f && current_ ? qt(database::to_text(database::get(current_->data, f->where))) : QString(); };
    delegate->commit = [this, item](const QModelIndex& at, const QString& text) { if (const auto* f = formField(item(at)); f && current_) change({{current_, f, text}}); };
    form_->setItemDelegate(delegate);
    inner->addWidget(form_, 1);
    auto* row = new QHBoxLayout;
    add_ = new QPushButton("Add Entry", page);
    remove_ = new QPushButton("Remove", page);
    goTo_ = new QPushButton("Go To", page);
    goTo_->setToolTip("Open the weapon, sensor or aircraft that this entry names");
    for (auto* button : {add_, remove_, goTo_}) row->addWidget(button);
    row->addStretch(1);
    inner->addLayout(row);
    tabs_->addTab(page, "Fields");
    users_ = new QListWidget(tabs_);
    tabs_->addTab(picturePage_ = buildPicture(), "Picture");
    tabs_->addTab(users_, "Used By");
    column->addWidget(tabs_, 1);
    help_ = new QLabel(side);
    help_->setWordWrap(true);
    help_->setTextFormat(Qt::PlainText);
    help_->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    help_->setMinimumHeight(74);
    column->addWidget(help_);

    connect(form_, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem* at, int) { if (formField(at)) form_->editItem(at, 1); });
    connect(form_, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem* at, int) { if (formField(at) && form_->hasFocus()) form_->editItem(at, 1); });
    connect(form_, &QTreeWidget::itemExpanded, this, [this](QTreeWidgetItem* at) { if (!filling_) open_.insert(at->data(0, PLACE).toString()); });
    connect(form_, &QTreeWidget::itemCollapsed, this, [this](QTreeWidgetItem* at) { if (!filling_) open_.remove(at->data(0, PLACE).toString()); });
    connect(form_, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem* at) {
        if (filling_) return;
        const auto* f = at ? formField(at) : nullptr;
        if (at) wantedField_ = at->data(0, PLACE).toString();
        const Json* rules = at && current_ ? catalog_->rules_at(current_->kind, Pointer(wantedField_.toStdString())) : nullptr;
        const bool list = at && at->data(0, LIST).toBool();
        add_->setEnabled(list || (at && at->parent() && at->parent()->data(0, LIST).toBool()));
        remove_->setEnabled(at && current_ && current_->data.is_object() && database::get(current_->data, Pointer(wantedField_.toStdString())) &&
            !(f && f->where.to_string() == std::string("/") + current_->about().id_key));
        const Field group{Pointer(wantedField_.toStdString()), rules ? *rules : Json::object(), rules != nullptr};
        if (at) showHelp(f ? f : &group);
        goTo_->setEnabled(false);
        if (at && current_ && current_->data.is_object())
            if (const auto* value = database::get(current_->data, Pointer(wantedField_.toStdString())))
                database::each_reference(at->parent() ? *value : Json(nullptr), Pointer("/x"), [&](int, const Json&, const Pointer&) { goTo_->setEnabled(!list); });
        if (f && reference(f->where) >= 0) goTo_->setEnabled(true);
    });
    connect(fieldSearch_, &QLineEdit::textChanged, this, [this] { fillForm(); });
    connect(add_, &QPushButton::clicked, this, [this] { addToList(); });
    connect(remove_, &QPushButton::clicked, this, [this] { removeField(); });
    connect(goTo_, &QPushButton::clicked, this, [this] { goTo(); });
    connect(back_, &QPushButton::clicked, this, [this] {
        while (!visited_.empty()) { auto* last = visited_.back(); visited_.pop_back(); if (last->exists()) { select(last); break; } }
    });
    connect(problems_, &QListWidget::itemClicked, this, [this](QListWidgetItem* at) {
        fieldSearch_->clear();
        wantedField_ = at->data(Qt::UserRole).toString();
        for (Pointer up(wantedField_.toStdString()); !up.empty(); up.pop_back()) open_.insert(qt(up.to_string()));
        fillForm();
        form_->setFocus();
    });
    connect(users_, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem* at) {
        if (auto* record = static_cast<Record*>(at->data(Qt::UserRole).value<void*>())) { visited_.push_back(current_); select(record); }
    });
    connect(tabs_, &QTabWidget::currentChanged, this, [this] { fillUsers(); fillPicture(); });
    return side;
}

// ---- Filling the window ----

// Item data: the kind, whether submarines or not, and the group.
void DatabaseEditor::fillGroups() {
    filling_ = true;
    const auto* now = groups_->currentItem();
    const QString wanted = now ? now->data(0, PLACE).toString() : QString("0|ship|");
    groups_->clear();
    struct Part { const char* title; int kind; const char* key; };
    for (const Part& part : {Part{"Ships", 0, "ship"}, Part{"Submarines", 0, "sub"}, Part{"Aircraft", 1, "all"}, Part{"Weapons", 2, "all"}, Part{"Sensors", 3, "all"}, Part{"Land Bases", 4, "all"}}) {
        std::map<QString, std::pair<int, int>> counts; // How many, how many of them bad.
        int total = 0, bad = 0;
        for (const auto& record : catalog_->records()) {
            if (record->kind != part.kind || !record->exists() || (part.kind == 0 && record->submarine() != (std::string(part.key) == "sub"))) continue;
            const bool wrong = !record->broken.empty() || !record->problems.empty();
            ++total; bad += wrong;
            if (!record->group().empty()) { auto& count = counts[qt(record->group())]; ++count.first; count.second += wrong; }
        }
        const auto make = [&](QTreeWidgetItem* item, const QString& title, const QString& group, int count, int wrong) {
            item->setText(0, title);
            item->setToolTip(0, title);
            item->setText(1, QString::number(count));
            item->setTextAlignment(1, Qt::AlignRight | Qt::AlignVCenter);
            const QString place = QString("%1|%2|%3").arg(part.kind).arg(part.key, group);
            item->setData(0, PLACE, place);
            if (wrong) for (int c : {0, 1}) { item->setForeground(c, theme::current().warning); item->setToolTip(c, QString("%1 with problems").arg(wrong)); }
            if (place == wanted) groups_->setCurrentItem(item);
        };
        auto* top = new QTreeWidgetItem(groups_);
        make(top, part.title, {}, total, bad);
        QFont font = groups_->font(); font.setBold(true); top->setFont(0, font);
        if (counts.size() > 1)
            for (const auto& [group, count] : counts) { make(new QTreeWidgetItem(top), title(Pointer("/" + group.toStdString()), false), group, count.first, count.second); }
        top->setExpanded(true);
    }
    if (!groups_->currentItem()) groups_->setCurrentItem(groups_->topLevelItem(0));
    filling_ = false;
}

void DatabaseEditor::fillTable(Record* wanted) {
    filling_ = true;
    const auto place = groups_->currentItem()->data(0, PLACE).toString().split('|');
    const int kind = place[0].toInt();
    const bool dated = kind <= 1; // Ships and aircraft.
    era_->setVisible(dated);
    const std::string era = dated && era_->currentIndex() > 0 ? era_->currentText().toStdString() : std::string();
    const QString country = country_->currentIndex() > 0 ? country_->currentText() : QString();
    const auto words = search_->text().simplified().split(' ', Qt::SkipEmptyParts);
    std::vector<Record*> rows;
    std::set<QString> countries;
    int total = 0;
    for (const auto& record : catalog_->records()) {
        if (record->kind != kind || !record->exists()) continue;
        if (kind == 0 && record->submarine() != (place[1] == "sub")) continue;
        if (!place[2].isEmpty() && qt(record->group()) != place[2]) continue;
        ++total;
        const std::string period = game_era::of(record->data);
        if (!game_era::shows(era, period)) continue;
        const QString from = qt(database::text_at(record->data, "/operator_country"));
        if (!from.isEmpty()) countries.insert(from);
        if (!country.isEmpty() && from != country) continue;
        if (show_->currentIndex() == 1 && !record->changed()) continue;
        if (show_->currentIndex() == 3 && !record->mine() && !record->differs()) continue;
        if (show_->currentIndex() == 2 && record->problems.empty() && record->broken.empty()) continue;
        QString text = qt(record->name()) + '\n' + QString::number(record->id()) + '\n' + from + '\n' + qt(record->group()) + '\n' + qt(database::utf8(record->file.filename())) + '\n' + qt(period) + '\n' + qt(database::to_text(database::get(record->data, Pointer("/year"))));
        for (const char* key : {"/class_name", "/hull_number", "/national_designation"}) text += '\n' + qt(database::text_at(record->data, key));
        if (std::all_of(words.begin(), words.end(), [&](const QString& word) { return text.contains(word, Qt::CaseInsensitive); })) rows.push_back(record.get());
    }
    country_->clear();
    country_->addItem("All countries");
    for (const auto& name : countries) country_->addItem(name);
    country_->setCurrentIndex(std::max(0, country_->findText(country)));
    country_->setVisible(countries.size() > 1 || !country.isEmpty());

    // The name in front, then the general fields, then the others.
    auto fields = catalog_->fields(kind);
    std::stable_sort(fields.begin(), fields.end(), [](const Field& a, const Field& b) {
        const auto order = [](const Field& f) { const auto text = f.where.to_string(); return text == "/name" ? 0 : std::count(text.begin(), text.end(), '/') == 1 && !f.list ? 1 : text.rfind("/game_attributes", 0) == 0 ? 2 : text.rfind("/characteristics", 0) == 0 ? 3 : 4; };
        return order(a) < order(b);
    });
    if (!allFields_->isChecked()) {
        static const std::set<std::string> background{"source", "notes", "description", "harpoon_v", "source_parameters", "derived_attributes", "equipment_fit", "references"};
        fields.erase(std::remove_if(fields.begin(), fields.end(), [&](const Field& f) {
            auto first = f.where;
            while (!first.parent_pointer().empty()) first.pop_back();
            if (f.where.to_string() == "/name") return false;
            return background.count(first.back()) || f.where.back() == "notes" || f.list || std::none_of(rows.begin(), rows.end(), [&](const Record* r) {
                const auto* value = r->data.is_object() ? database::get(r->data, f.where) : nullptr; return value && !value->is_null(); });
        }), fields.end());
    }
    shown_->setText(static_cast<int>(rows.size()) == total ? QString("%1 records").arg(total) : QString("%1 of %2 records").arg(rows.size()).arg(total));
    const int across = table_->horizontalScrollBar()->value(), downwards = table_->verticalScrollBar()->value();
    const bool same = kind == model_->kind && !model_->rows.empty();
    model_->show(kind, std::move(rows), std::move(fields));
    for (int c = 0; c < model_->columnCount({}); ++c) { names_->setColumnHidden(c, c != 0); table_->setColumnHidden(c, c == 0); }
    table_->resizeColumnsToContents();
    for (int c = 1; c < model_->columnCount({}); ++c) table_->setColumnWidth(c, std::clamp(table_->columnWidth(c), 60, 240));
    for (auto* view : {names_, table_}) view->horizontalHeader()->setSortIndicator(model_->sorted(), model_->direction());
    if (same) { table_->horizontalScrollBar()->setValue(across); table_->verticalScrollBar()->setValue(downwards); }

    const auto at = std::find(model_->rows.begin(), model_->rows.end(), wanted);
    current_ = at != model_->rows.end() ? *at : model_->rows.empty() ? nullptr : model_->rows.front();
    if (current_) {
        const auto index = model_->index(static_cast<int>(std::max<std::ptrdiff_t>(0, at == model_->rows.end() ? 0 : at - model_->rows.begin())), 0);
        table_->selectionModel()->setCurrentIndex(index, QItemSelectionModel::ClearAndSelect);
        names_->scrollTo(index);
    }
    filling_ = false;
    fillForm();
}

const Field* DatabaseEditor::formField(const QTreeWidgetItem* item) const {
    const int at = item ? item->data(0, FIELD).toInt() - 1 : -1;
    return at >= 0 && at < static_cast<int>(formFields_.size()) ? &formFields_[static_cast<size_t>(at)] : nullptr;
}

void DatabaseEditor::fillForm() {
    filling_ = true;
    const int downwards = form_->verticalScrollBar()->value();
    const bool same = form_->property("record").value<void*>() == static_cast<void*>(current_);
    form_->setProperty("record", QVariant::fromValue(static_cast<void*>(current_)));
    form_->clear();
    formFields_.clear();
    problems_->clear();
    const Theme& t = theme::current();
    const bool any = current_ && current_->exists();
    heading_->setText(any ? qt(current_->name()) : "No record");
    const QString place = any ? (current_->own ? "player/database/" : "database/") + QString(current_->about().folder) + "/" + qt(database::utf8(current_->file.filename())) : QString();
    const bool game = any && !current_->original.is_null();
    file_->setText(!any ? QString() : current_->file.empty() ? "Not saved yet" : !game ? place
        : current_->own ? "Your version of a record of the game: " + place : "Comes with the game. Your changes are saved as your own version.");
    file_->setToolTip(place);
    if (any && !current_->broken.empty()) problems_->addItem("This file cannot be read, so the game leaves it out. Repair it in a text editor or delete it, then use File > Read Again.\n" + qt(current_->broken));
    if (any) for (const auto& problem : current_->problems) {
        auto* item = new QListWidgetItem(title(problem.where.empty() ? Pointer("/record") : problem.where, true) + ": " + qt(problem.what), problems_);
        item->setData(Qt::UserRole, qt(problem.where.to_string()));
    }
    problems_->setVisible(problems_->count() > 0);
    QTreeWidgetItem* chosen = nullptr;
    const QString search = fieldSearch_->text().trimmed();

    // Returns whether anything of the group is shown.
    const std::function<bool(QTreeWidgetItem*, const Json*, const Pointer&, const Json*, bool)> fill =
        [&](QTreeWidgetItem* parent, const Json* rules, const Pointer& at, const Json* group, bool all) {
        bool shown = false;
        for (const auto& key : catalog_->keys(current_->kind, rules, group)) {
            const Pointer where = at / key;
            const Json* part = catalog_->rules_at(current_->kind, where);
            const Json* value = group && group->is_object() && group->contains(key) ? &(*group)[key] : nullptr;
            const QString name = title(where, false);
            const bool match = all || search.isEmpty() || name.contains(search, Qt::CaseInsensitive) || qt(key).contains(search, Qt::CaseInsensitive);
            auto* item = new QTreeWidgetItem(parent);
            item->setText(0, name);
            item->setData(0, PLACE, qt(where.to_string()));
            item->setToolTip(0, qt(database::label(where)));
            const bool wrong = std::any_of(current_->problems.begin(), current_->problems.end(), [&](const auto& p) { return within(p.where, where); });
            const auto kinds = part ? json_schema::types(*part) : std::vector<std::string>{};
            const auto is = [&](const char* type) { return std::find(kinds.begin(), kinds.end(), type) != kinds.end(); };
            bool inside = false;
            const bool lists = (part && part->contains("items") && json_schema::types(catalog_->schema(current_->kind).resolve((*part)["items"])) == std::vector<std::string>{"object"})
                || (value && value->is_array() && std::any_of(value->begin(), value->end(), [](const Json& v) { return v.is_structured(); }));
            if (lists) {
                item->setData(0, LIST, true);
                const size_t size = value && value->is_array() ? value->size() : 0;
                item->setText(1, value ? QString(size == 1 ? "%1 entry" : "%1 entries").arg(size) : "none");
                for (size_t i = 0; i < size; ++i) {
                    const auto& entry = (*value)[i];
                    const Pointer spot = where / i;
                    auto* child = new QTreeWidgetItem(item);
                    child->setData(0, PLACE, qt(spot.to_string()));
                    child->setText(0, QString::number(i + 1));
                    // Named after the record it stands for, or its own first text.
                    QString text;
                    if (entry.is_object()) {
                        for (const auto& [k, v] : entry.items()) if (text.isEmpty() && database::refers_to(k) >= 0) text = name_of(*catalog_, database::refers_to(k), v);
                        for (const auto& [k, v] : entry.items()) if (text.isEmpty() && v.is_string()) text = qt(v.get<std::string>());
                        if (text.isEmpty()) for (const auto& [k, v] : entry.items()) if (v.is_number()) text += (text.isEmpty() ? "" : ", ") + title(Pointer("/" + k), false) + " " + qt(database::to_text(&v));
                        if (entry.contains("quantity") && entry["quantity"].is_number()) text += " × " + qt(entry["quantity"].dump());
                        const bool found = !search.isEmpty() && text.contains(search, Qt::CaseInsensitive);
                        const bool below = fill(child, part && part->contains("items") ? &(*part)["items"] : nullptr, spot, &entry, match || found);
                        inside |= below || found;
                        child->setHidden(!match && !below && !found);
                    } else text = qt(database::to_text(&entry));
                    child->setText(1, text);
                    if (std::any_of(current_->problems.begin(), current_->problems.end(), [&](const auto& p) { return within(p.where, spot); })) for (int c : {0, 1}) child->setForeground(c, t.warning);
                    child->setExpanded(open_.contains(qt(spot.to_string())));
                    if (qt(spot.to_string()) == wantedField_) chosen = child;
                }
            } else if (is("object") || (value && value->is_object())) {
                if (!value) item->setText(1, "none");
                inside = fill(item, part, where, value, match && !search.isEmpty());
            } else {
                Field f{where, part ? *part : Json::object(), part != nullptr};
                if (!part && value) f.schema = Json{{"type", Json::array({value->is_string() ? "string" : value->is_boolean() ? "boolean" : value->is_array() ? "array" : value->is_number() ? "number" : "string", "null"})}};
                f.required = rules && catalog_->schema(current_->kind).resolve(*rules).contains("required") && catalog_->is_required(catalog_->schema(current_->kind).root(), where);
                QString text = value && value->is_array() && value->empty() ? QString("none") : qt(database::to_text(value)).replace('\n', ' ');
                if (value && reference(where) >= 0 && value->is_number()) text = name_of(*catalog_, reference(where), *value) + "  (" + text + ")";
                item->setText(1, text);
                if (text.size() > 40) item->setToolTip(1, "<p>" + qt(database::to_text(value)).toHtmlEscaped() + "</p>");
                formFields_.push_back(std::move(f));
                const bool number = where.to_string() == std::string("/") + current_->about().id_key;
                if (!number) { item->setData(0, FIELD, static_cast<int>(formFields_.size())); item->setFlags(item->flags() | Qt::ItemIsEditable); }
            }
            const Json* old = current_->saved.is_object() ? database::get(current_->saved, where) : nullptr;
            const bool fresh = current_->saved.is_object() && (value ? !old || *old != *value : old != nullptr);
            for (int c : {0, 1}) item->setForeground(c, wrong ? t.warning : fresh ? t.listFriendly : value && !value->is_null() ? t.text : t.quiet);
            if (fresh) { QFont font = form_->font(); font.setBold(true); for (int c : {0, 1}) item->setFont(c, font); }
            const QString spot = qt(where.to_string());
            item->setExpanded(!search.isEmpty() ? inside : open_.contains(spot));
            item->setHidden(!match && !inside);
            shown |= match || inside;
            if (spot == wantedField_) chosen = item;
        }
        return shown;
    };
    if (any && current_->data.is_object()) fill(form_->invisibleRootItem(), &catalog_->schema(current_->kind).root(), Pointer(), &current_->data, false);
    for (auto* button : {add_, remove_, goTo_}) button->setEnabled(false);
    back_->setVisible(!visited_.empty());
    duplicate_->setEnabled(any && current_->data.is_object());
    delete_->setEnabled(any && (current_->own || catalog_->scope() == database::Scope::Game || current_->file.empty()) && !game);
    restore_->setEnabled(any && current_->differs());
    if (same) form_->verticalScrollBar()->setValue(downwards);
    filling_ = false;
    if (chosen) { form_->setCurrentItem(chosen); form_->scrollToItem(chosen); }
    else showHelp(nullptr);
    if (editWanted_ && chosen && chosen->childCount()) {
        chosen->setExpanded(true);
        form_->setCurrentItem(chosen->child(0));
        form_->editItem(chosen->child(0), 1);
    }
    editWanted_ = false;
    fillUsers();
    fillPicture();

    const int unsaved = catalog_->unsaved();
    int bad = 0;
    for (const auto& record : catalog_->records()) bad += !record->broken.empty() || !record->problems.empty();
    state_->setText((unsaved ? QString("%1 not saved").arg(unsaved) : QString("Everything is saved")) + (bad ? QString("   |   %1 with problems").arg(bad) : QString()));
    setWindowModified(unsaved > 0);
    save_->setEnabled(unsaved > 0);
    undo_->setEnabled(catalog_->can_undo());
    redo_->setEnabled(catalog_->can_redo());
}

// GR-077. The picture in the Contact Report. It is kept beside the record, not in it: so a
// picture for a record of the game needs no version of one's own.
namespace {
struct Pictured { std::string kind; PlatformDomain domain; bool weapon; };
std::optional<Pictured> pictured(const Record& record) {
    const std::string kind = record.about().folder;
    const bool weapon = kind == "weapons";
    if (kind == "sensors") return std::nullopt;
    const auto domain = kind == "aircraft" ? PlatformDomain::Air : kind == "facilities" ? PlatformDomain::Land
        : record.submarine() ? PlatformDomain::Subsurface : PlatformDomain::Surface;
    return Pictured{media::PictureLibrary::kind_name(domain, weapon), domain, weapon};
}
}

QWidget* DatabaseEditor::buildPicture() {
    auto* page = new QWidget(tabs_);
    auto* column = new QVBoxLayout(page);
    picture_ = new ContactPicture(page);
    column->addWidget(picture_, 0, Qt::AlignHCenter);
    column->addWidget(new QLabel("Image path", page));
    picturePath_ = new QLineEdit(page);
    picturePath_->setObjectName("picturePath");
    picturePath_->setPlaceholderText("No Image Available");
    column->addWidget(picturePath_);
    auto* row = new QHBoxLayout;
    pictureChoose_ = new QPushButton("Choose...", page);
    pictureDefault_ = new QPushButton("Use Default", page);
    pictureDefault_->setObjectName("pictureDefault");
    pictureDefault_->setToolTip("Gives up your choice and finds the picture by its file name again");
    row->addWidget(pictureChoose_);
    row->addWidget(pictureDefault_);
    row->addStretch(1);
    column->addLayout(row);
    pictureNote_ = new QLabel(page);
    pictureNote_->setWordWrap(true);
    pictureNote_->setTextFormat(Qt::PlainText);
    column->addWidget(pictureNote_);
    column->addStretch(1);
    connect(picturePath_, &QLineEdit::editingFinished, this, [this] {
        if (!picturePath_->isModified()) return;
        picturePath_->setModified(false);
        linkPicture(picturePath_->text().trimmed());
    });
    connect(pictureChoose_, &QPushButton::clicked, this, [this] {
        const QString now = picture_->file();
        const QString path = QFileDialog::getOpenFileName(this, "Choose a Picture", now.isEmpty() ? qt(media::utf8(images_)) : now, "Pictures (*.png *.jpg *.jpeg *.webp)");
        if (!path.isEmpty()) linkPicture(path);
    });
    connect(pictureDefault_, &QPushButton::clicked, this, [this] { linkPicture({}); });
    return page;
}

void DatabaseEditor::fillPicture() {
    const bool any = current_ && current_->data.is_object();
    const auto what = any ? pictured(*current_) : std::nullopt;
    tabs_->setTabVisible(tabs_->indexOf(picturePage_), !any || what.has_value());
    if (tabs_->currentWidget() != picturePage_) return;
    const auto id = any ? static_cast<uint32_t>(current_->id()) : 0;
    const bool ready = what && id && !current_->file.empty(); // A number is certain only once the record is saved.
    QString path;
    bool game = false;
    if (ready) {
        auto name = database::text_at(current_->data, "/class_name");
        if (name.empty()) name = current_->name();
        if (const auto entry = library_.find(id, what->domain, name.substr(0, name.find(" [")), what->weapon)) {
            path = qt(media::utf8(entry->picture));
            game = entry->game;
        }
    }
    const bool own = ready && media::PictureLibrary::linked(images_, what->kind, id);
    if (any) picture_->showPicture(path); else picture_->showNothing();
    picturePath_->setText(QDir::toNativeSeparators(path));
    picturePath_->setModified(false);
    picturePath_->setEnabled(ready);
    pictureChoose_->setEnabled(ready);
    pictureDefault_->setEnabled(own);
    pictureNote_->setText(!any ? QString() : !ready ? QString("Save the record first. Then it can have a picture.")
        : own && (path.isEmpty() || game) ? QString("The chosen file is no longer there.")
        : (own ? QString("Chosen for this record.") : game ? QString("Comes with the game.") : path.isEmpty() ? QString("No file is named after this record.") : QString("Found by its file name."))
            + " A change here is kept at once, in player/images/index.csv. The file stays where it is.");
}

void DatabaseEditor::linkPicture(const QString& path) {
    const auto what = current_ && current_->data.is_object() ? pictured(*current_) : std::nullopt;
    if (!what || !current_->id() || current_->file.empty()) return;
    std::filesystem::path file;
    if (!path.isEmpty()) {
        file = images_ / media::from_utf8(QDir::fromNativeSeparators(path).toStdString()); // An absolute path stays as it is.
        std::error_code error;
        const bool found = std::filesystem::is_regular_file(file, error);
        if (!found || !media::is_picture(file) || read_picture(qt(media::utf8(file))).isNull()) {
            fillPicture();
            pictureNote_->setText(!found ? "Not changed. There is no such file: " + path : "Not changed. This is not a picture that can be shown (PNG, JPG or WebP): " + path);
            return;
        }
    }
    const auto problem = media::PictureLibrary::link(images_, what->kind, static_cast<uint32_t>(current_->id()), file);
    library_.load(images_, gameImages_);
    fillPicture();
    if (!problem.empty()) { pictureNote_->setText("Not changed. " + qt(problem)); return; }
    emit picturesChanged();
}

void DatabaseEditor::fillUsers() {
    if (tabs_->currentWidget() != users_) return;
    users_->clear();
    if (!current_ || !current_->data.is_object()) return;
    for (auto* record : catalog_->used_by(*current_)) {
        auto* item = new QListWidgetItem(qt(record->name()), users_);
        item->setData(Qt::UserRole, QVariant::fromValue(static_cast<void*>(record)));
        item->setToolTip("Double-click to open it");
    }
    for (const auto& scenario : catalog_->scenarios_with(*current_)) users_->addItem("Scenario " + qt(scenario));
    if (!users_->count()) users_->addItem("Nothing uses this record.");
}

void DatabaseEditor::refresh(bool structure) {
    structure_ |= structure;
    if (pending_) return;
    pending_ = true;
    QTimer::singleShot(0, this, [this] {
        pending_ = false;
        const bool all = structure_;
        structure_ = false;
        fillGroups();
        if (all) fillTable(current_);
        else { model_->renew(); fillForm(); }
    });
}

void DatabaseEditor::showHelp(const Field* f, const QString& problem) {
    help_->setStyleSheet(theme::styled(problem.isEmpty() ? "color: @text;" : "color: @warning; font-weight: bold;"));
    if (!problem.isEmpty()) { help_->setText(problem); return; }
    if (!f || f->where.empty()) { help_->setText("Double-click a value to change it. Blue values are not saved yet."); return; }
    QStringList rules;
    const auto& s = f->schema;
    if (s.contains("enum")) {
        QStringList names;
        for (const auto& choice : s["enum"]) if (!choice.is_null()) names << qt(database::to_text(&choice));
        rules << "One of: " + (names.size() > 12 ? names.mid(0, 12).join(", ") + ", …" : names.join(", ")) + ".";
    } else {
        QStringList kinds;
        for (const auto& type : json_schema::types(s)) if (type != "null") kinds << json_schema::type_words(type);
        if (!kinds.isEmpty()) { QString text = kinds.join(" or "); text[0] = text[0].toUpper(); rules << text + "."; }
        if (s.contains("items") && !f->list && s.contains("type") && kinds.contains("a list")) {
            const auto& items = catalog_->schema(model_->kind).resolve(s["items"]);
            rules << "Separate the values with semicolons.";
            if (items.contains("enum")) { QStringList names; for (const auto& choice : items["enum"]) names << qt(database::to_text(&choice)); rules << "Allowed: " + names.join(", ") + "."; }
        }
    }
    const std::pair<const char*, const char*> limits[] = {{"minimum", "At least"}, {"exclusiveMinimum", "More than"}, {"maximum", "At most"}, {"exclusiveMaximum", "Less than"}};
    for (const auto& [key, word] : limits) if (s.contains(key)) rules << QString("%1 %2.").arg(word, qt(database::to_text(&s[key])));
    if (f->required) rules << "Required.";
    if (!f->described) rules << "Extra data that no schema describes.";
    if (current_ && current_->differs()) {
        const auto* now = database::get(current_->data, f->where);
        const auto* was = database::get(current_->original, f->where);
        if (f->list ? false : database::to_text(now) != database::to_text(was)) rules << "The game's own value: " + (was ? qt(database::to_text(was)).left(80) : QString("none")) + ".";
    }
    help_->setText(title(f->where, true) + "  [" + qt(database::label(f->where)) + "]\n" + rules.join(" ") +
        (s.contains("description") ? "\n" + qt(s["description"].get<std::string>()) : QString()));
}

void DatabaseEditor::refuse(const QString& why) {
    QApplication::beep();
    showHelp(nullptr, "Not changed. " + why);
    statusBar()->showMessage("Not changed. " + why, 8000);
}

// ---- Changing records ----

// All or nothing, as one step to undo.
bool DatabaseEditor::change(const std::vector<std::tuple<Record*, const Field*, QString>>& cells) {
    std::map<Record*, Json> next;
    for (const auto& [record, field, text] : cells) {
        auto parsed = database::parse(catalog_->schema(record->kind), field->schema, text.toStdString());
        if (!parsed.problem.empty()) { refuse(title(field->where, true) + " " + qt(parsed.problem) + "."); return false; }
        auto& data = next.try_emplace(record, record->data).first->second;
        if (!parsed.value) parsed.value = catalog_->empty_value(record->kind, data, field->where);
        const auto* now = database::get(data, field->where);
        if (now && parsed.value && *now == *parsed.value) continue; // 27 for 27.0 is no change.
        database::Catalog::set(data, catalog_->schema(record->kind).root(), field->where, parsed.value);
    }
    std::vector<database::Catalog::Edit> edits(next.begin(), next.end());
    catalog_->edit(std::move(edits));
    refresh(false);
    return true;
}

void DatabaseEditor::addToList() {
    auto* item = form_->currentItem();
    if (item && !item->data(0, LIST).toBool()) item = item->parent();
    if (!item || !current_) return;
    const Pointer where(item->data(0, PLACE).toString().toStdString());
    const Json* rules = catalog_->rules_at(current_->kind, where);
    Json entry = rules && rules->contains("items") ? catalog_->skeleton(current_->kind, (*rules)["items"]) : Json::object();
    const auto* now = database::get(current_->data, where);
    if (!rules && now && now->is_array() && !now->empty()) entry = now->back(); // Like the last one.
    Json list = now && now->is_array() ? *now : Json::array(), data = current_->data;
    list.push_back(std::move(entry));
    wantedField_ = qt((where / (list.size() - 1)).to_string());
    open_.insert(qt(where.to_string()));
    open_.insert(wantedField_);
    database::Catalog::set(data, catalog_->schema(current_->kind).root(), where, std::move(list));
    editWanted_ = rules != nullptr;
    catalog_->edit({{current_, std::move(data)}});
    refresh(false);
}

void DatabaseEditor::removeField() {
    if (!current_ || !form_->currentItem()) return;
    const Pointer where(form_->currentItem()->data(0, PLACE).toString().toStdString());
    Json data = current_->data;
    const bool entry = !where.empty() && database::get(data, where.parent_pointer()) && database::get(data, where.parent_pointer())->is_array();
    database::Catalog::set(data, catalog_->schema(current_->kind).root(), where, entry ? std::nullopt : catalog_->empty_value(current_->kind, data, where));
    catalog_->edit({{current_, std::move(data)}});
    refresh(false);
}

void DatabaseEditor::goTo() {
    if (!current_ || !form_->currentItem()) return;
    const Pointer where(form_->currentItem()->data(0, PLACE).toString().toStdString());
    const auto* value = database::get(current_->data, where);
    if (!value) return;
    Record* found = nullptr;
    if (const int kind = reference(where); kind >= 0 && value->is_number_integer()) found = catalog_->find(kind, value->get<int64_t>());
    else database::each_reference(*value, where, [&](int other, const Json& id, const Pointer&) { if (!found && id.is_number_integer()) found = catalog_->find(other, id.get<int64_t>()); });
    if (found) { visited_.push_back(current_); select(found); }
}

void DatabaseEditor::select(Record* record) {
    filling_ = true;
    search_->clear(); show_->setCurrentIndex(0); era_->setCurrentIndex(0); country_->setCurrentIndex(0); fieldSearch_->clear();
    const QString key = record->kind == 0 ? (record->submarine() ? "sub" : "ship") : "all";
    for (int i = 0; i < groups_->topLevelItemCount(); ++i)
        if (groups_->topLevelItem(i)->data(0, PLACE).toString() == QString("%1|%2|").arg(record->kind).arg(key)) groups_->setCurrentItem(groups_->topLevelItem(i));
    filling_ = false;
    fillTable(record);
}

void DatabaseEditor::createRecord() {
    const int kind = model_->kind;
    bool fine = false;
    const QString what = QString(database::KINDS[static_cast<size_t>(kind)].title);
    const QString name = QInputDialog::getText(this, "New Record", what + ": name of the new record.\nIt starts empty. To start from an existing one, use Duplicate.", QLineEdit::Normal, {}, &fine).simplified();
    if (!fine || name.isEmpty()) return;
    try {
        const auto place = groups_->currentItem()->data(0, PLACE).toString().split('|');
        std::vector<std::pair<std::string, std::string>> given; // What the chosen group says already.
        if (kind == 0) given.emplace_back("contact_type", place[1] == "sub" ? "subsurface" : "surface");
        if (!place[2].isEmpty()) given.emplace_back(database::KINDS[static_cast<size_t>(kind)].group, place[2].toStdString());
        Record* made = catalog_->create(kind, name.toStdString(), given);
        fillGroups();
        select(made);
    } catch (const std::exception& problem) { QMessageBox::warning(this, "New Record", qt(problem.what())); }
}

// One line for each copy. Lines are filled with the values of the original.
void DatabaseEditor::duplicate() {
    if (!current_ || !current_->data.is_object()) return;
    Record& source = *current_;
    std::vector<Field> fields;
    const auto all = catalog_->fields(source.kind);
    for (const char* where : {"/name", "/hull_number", "/class_name", "/operator_country", "/year", "/era", "/characteristics/year_commissioned", "/game_attributes/in_service_year"})
        for (const auto& f : all) if (f.where.to_string() == where && (source.kind == 0 || f.where.parent_pointer().empty())) fields.push_back(f);

    QDialog dialog(this);
    dialog.setWindowTitle("Duplicate " + qt(source.name()));
    dialog.resize(source.kind == 0 ? 900 : 560, 340);
    auto* column = new QVBoxLayout(&dialog);
    auto* note = new QLabel("Each line becomes a record of its own, in its own file, equal to the original except for these fields. "
        "For the ships of a class, add a line for each ship.", &dialog);
    note->setWordWrap(true);
    column->addWidget(note);
    auto* lines = new QTableWidget(0, static_cast<int>(fields.size()), &dialog);
    QStringList titles;
    for (const auto& f : fields) titles << title(f.where, true);
    lines->setHorizontalHeaderLabels(titles);
    lines->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    lines->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    lines->setEditTriggers(QAbstractItemView::AllEditTriggers);
    column->addWidget(lines, 1);
    const auto more = [&] {
        const int row = lines->rowCount();
        lines->insertRow(row);
        for (size_t c = 0; c < fields.size(); ++c) {
            QString text = qt(database::to_text(database::get(source.data, fields[c].where)));
            if (c == 0) text += row ? QString(" (copy %1)").arg(row + 1) : QString(" (copy)");
            lines->setItem(row, static_cast<int>(c), new QTableWidgetItem(text));
        }
        lines->setCurrentCell(row, 0);
    };
    more();
    auto* problem = new QLabel(&dialog);
    problem->setWordWrap(true);
    problem->setStyleSheet(theme::styled("color: @warning;"));
    column->addWidget(problem);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, &dialog);
    auto* add = buttons->addButton("Add Line", QDialogButtonBox::ActionRole);
    auto* less = buttons->addButton("Remove Line", QDialogButtonBox::ActionRole);
    auto* make = buttons->addButton("Duplicate", QDialogButtonBox::AcceptRole);
    make->setDefault(true);
    column->addWidget(buttons);
    connect(add, &QPushButton::clicked, &dialog, more);
    connect(less, &QPushButton::clicked, &dialog, [&] { if (lines->rowCount() > 1) lines->removeRow(std::max(0, lines->currentRow())); });
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    std::vector<std::vector<std::pair<Pointer, Json>>> copies;
    connect(buttons, &QDialogButtonBox::accepted, &dialog, [&] {
        lines->setFocus(); // Ends the editing of a cell.
        copies.clear();
        for (int row = 0; row < lines->rowCount(); ++row) {
            auto& copy = copies.emplace_back();
            for (size_t c = 0; c < fields.size(); ++c) {
                const auto parsed = database::parse(catalog_->schema(source.kind), fields[c].schema, lines->item(row, static_cast<int>(c))->text().toStdString());
                const QString why = !parsed.problem.empty() ? qt(parsed.problem) : c == 0 && !parsed.value ? "must not be empty" : QString();
                if (!why.isEmpty()) { problem->setText(QString("Line %1: %2 %3.").arg(row + 1).arg(titles[static_cast<int>(c)], why)); lines->setCurrentCell(row, static_cast<int>(c)); return; }
                const auto* old = database::get(source.data, fields[c].where);
                if (parsed.value ? !old || *old != *parsed.value : old && !old->is_null()) {
                    const auto value = parsed.value ? parsed.value : catalog_->empty_value(source.kind, source.data, fields[c].where);
                    copy.emplace_back(fields[c].where, value.value_or(Json(nullptr)));
                }
            }
        }
        dialog.accept();
    });
    if (dialog.exec() != QDialog::Accepted) return;
    try {
        const auto made = catalog_->copy(source, copies);
        fillGroups();
        select(made.front());
        statusBar()->showMessage(QString(made.size() == 1 ? "%1 copy made. Save to write it." : "%1 copies made. Save to write them.").arg(made.size()), 8000);
    } catch (const std::exception& what) { QMessageBox::warning(this, "Duplicate", qt(what.what())); }
}

// The Harpoon editor warns never to delete, because the game then crashes. Here a
// record that something needs cannot be deleted.
void DatabaseEditor::removeRecord() {
    if (!current_) return;
    if (!current_->broken.empty()) {
        if (QMessageBox::question(this, "Delete", "Delete the file " + qt(database::utf8(current_->file.filename())) + "? It cannot be read, and it cannot be brought back.") != QMessageBox::Yes) return;
        std::error_code error;
        std::filesystem::remove(current_->file, error);
        if (error) { QMessageBox::warning(this, "Delete", qt(error.message())); return; }
        current_->broken.clear();
        refresh(true);
        return;
    }
    QStringList users;
    for (const auto* record : catalog_->used_by(*current_)) users << qt(record->name());
    for (const auto& scenario : catalog_->scenarios_with(*current_)) users << "scenario " + qt(scenario);
    const auto twins = std::count_if(catalog_->records().begin(), catalog_->records().end(), [&](const auto& r) { return r->kind == current_->kind && r->id() == current_->id(); });
    if (!users.isEmpty() && twins < 2) {
        const int more = static_cast<int>(users.size()) - 12;
        QMessageBox::information(this, "Delete", qt(current_->name()) + " is still used, so it cannot be deleted. Take it out of these first:\n\n" + users.mid(0, 12).join('\n') + (more > 0 ? QString("\nand %1 more").arg(more) : QString()));
        return;
    }
    catalog_->edit({{current_, nullptr}});
    statusBar()->showMessage("Deleted. The file goes when you save; until then, Undo brings it back.", 8000);
    current_ = nullptr;
    refresh(true);
}

// ---- Cells as in a spreadsheet ----

std::vector<QModelIndex> DatabaseEditor::selectedCells() const {
    auto cells = table_->selectionModel()->selectedIndexes();
    std::sort(cells.begin(), cells.end(), [](const QModelIndex& a, const QModelIndex& b) { return a.row() != b.row() ? a.row() < b.row() : a.column() < b.column(); });
    return {cells.begin(), cells.end()};
}
void DatabaseEditor::copyCells() {
    const auto cells = selectedCells();
    QString text;
    for (size_t i = 0; i < cells.size(); ++i) {
        if (i) text += cells[i].row() == cells[i - 1].row() ? '\t' : '\n';
        QString cell = model_->data(cells[i], Qt::EditRole).toString();
        text += cell.replace('\t', ' ').replace('\n', ' ');
    }
    if (!cells.empty()) QApplication::clipboard()->setText(text);
}
void DatabaseEditor::pasteCells() {
    const auto cells = selectedCells();
    QString text = QApplication::clipboard()->text();
    text.remove('\r');
    if (text.endsWith('\n')) text.chop(1);
    if (cells.empty()) return;
    const auto lines = text.split('\n');
    std::vector<std::tuple<Record*, const Field*, QString>> changes;
    const auto put = [&](const QModelIndex& at, const QString& value) {
        if (!at.isValid() || model_->data(at, Qt::EditRole).toString() == value) return true;
        if (!model_->canEdit(at)) { refuse(title(model_->field(at).where, true) + " cannot be changed in the table."); return false; }
        changes.emplace_back(&model_->record(at), &model_->field(at), value);
        return true;
    };
    if (lines.size() == 1 && !text.contains('\t')) { for (const auto& cell : cells) if (!put(cell, text)) return; } // One value for all.
    else for (int r = 0; r < lines.size(); ++r) {
        const auto parts = lines[r].split('\t');
        for (int c = 0; c < parts.size(); ++c) if (!put(model_->index(cells.front().row() + r, cells.front().column() + c), parts[c])) return;
    }
    if (change(changes)) statusBar()->showMessage(QString(changes.size() == 1 ? "%1 value changed" : "%1 values changed").arg(changes.size()), 4000);
}
void DatabaseEditor::clearCells() {
    std::vector<std::tuple<Record*, const Field*, QString>> changes;
    for (const auto& cell : selectedCells()) if (model_->canEdit(cell)) changes.emplace_back(&model_->record(cell), &model_->field(cell), QString());
    change(changes);
}

// ---- Files ----

void DatabaseEditor::exportCsv() {
    ClientSettings settings;
    QString suggested = groups_->currentItem()->text(0).toLower().replace(' ', '_') + ".csv";
    const QString path = QFileDialog::getSaveFileName(this, "Export the records of the table, with all their fields", settings.value("database/csv").toString() + "/" + suggested, "CSV (*.csv)");
    if (path.isEmpty()) return;
    settings.setValue("database/csv", QFileInfo(path).absolutePath());
    try {
        database::write_file(path.toStdU16String(), catalog_->export_csv(model_->kind, {model_->rows.begin(), model_->rows.end()}));
        statusBar()->showMessage(QString("%1 records exported to %2").arg(model_->rows.size()).arg(QFileInfo(path).fileName()), 8000);
    } catch (const std::exception& problem) { QMessageBox::warning(this, "Export CSV", qt(problem.what())); }
}

void DatabaseEditor::importCsv() {
    ClientSettings settings;
    const QString path = QFileDialog::getOpenFileName(this, "Import CSV", settings.value("database/csv").toString(), "CSV (*.csv);;All files (*)");
    if (path.isEmpty()) return;
    settings.setValue("database/csv", QFileInfo(path).absolutePath());
    try {
        const auto result = catalog_->import_csv(database::read_file(path.toStdU16String()));
        fillGroups();
        const int touched = result.changed + result.added;
        if (touched) {
            for (int i = 0; i < groups_->topLevelItemCount(); ++i) // The table that shows them.
                if (const auto place = groups_->topLevelItem(i)->data(0, PLACE).toString().split('|'); place[0].toInt() == result.kind) { groups_->setCurrentItem(groups_->topLevelItem(i)); break; }
            fillTable();
        }
        QDialog dialog(this);
        dialog.setWindowTitle("Import CSV");
        dialog.resize(680, 420);
        auto* column = new QVBoxLayout(&dialog);
        auto* summary = new QLabel(QString("%1 records changed, %2 new, %3 unchanged%4.\n%5").arg(result.changed).arg(result.added).arg(result.unchanged)
            .arg(result.problems.empty() ? QString() : QString(", %1 problems").arg(result.problems.size()),
                 touched ? "Nothing is written yet: look at the blue values, then Save. Undo takes the whole import back." : "Nothing was taken from the file."), &dialog);
        summary->setWordWrap(true);
        column->addWidget(summary);
        QStringList text;
        if (!result.problems.empty()) { text << "PROBLEMS (these lines were left out)"; for (const auto& line : result.problems) text << qt(line); text << QString(); }
        if (!result.changes.empty()) { text << "CHANGES"; for (const auto& line : result.changes) text << qt(line); }
        auto* details = new QPlainTextEdit(text.join('\n'), &dialog);
        details->setReadOnly(true);
        column->addWidget(details, 1);
        auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok, &dialog);
        connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
        column->addWidget(buttons);
        dialog.exec();
    } catch (const std::exception& problem) { QMessageBox::warning(this, "Import CSV", qt(problem.what())); }
}

bool DatabaseEditor::save() {
    if (auto* cell = focusWidget(); cell && (names_->isAncestorOf(cell) || table_->isAncestorOf(cell) || form_->isAncestorOf(cell))) setFocus(); // Takes in what is being typed.
    const int before = catalog_->unsaved();
    std::vector<std::string> kept;
    try { kept = catalog_->save(); } catch (const std::exception& problem) { kept.push_back(problem.what()); }
    const int written = before - catalog_->unsaved();
    refresh(true);
    if (written) {
        emit saved();
        statusBar()->showMessage(QString(written == 1 ? "%1 record saved. Games started from now on use it." : "%1 records saved. Games started from now on use them.").arg(written), 8000);
    }
    if (kept.empty()) return true;
    QStringList text;
    for (const auto& line : kept) text << qt(line);
    QMessageBox::warning(this, "Not everything was saved", QString("%1 saved. These were kept back:\n\n").arg(written) + text.mid(0, 15).join("\n\n") + (text.size() > 15 ? QString("\n\nand %1 more").arg(text.size() - 15) : QString()));
    return false;
}

bool DatabaseEditor::mayDiscard() {
    const int unsaved = catalog_->unsaved();
    if (!unsaved) return true;
    const auto answer = QMessageBox::question(this, "Database Editor", QString(unsaved == 1 ? "Save the change to %1 record?" : "Save the changes to %1 records?").arg(unsaved),
        QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::Save);
    return answer == QMessageBox::Save ? save() : answer == QMessageBox::Discard;
}

void DatabaseEditor::readAgain() {
    if (!mayDiscard()) return;
    const int kind = current_ ? current_->kind : 0;
    const int64_t id = current_ ? current_->id() : 0;
    try {
        current_ = nullptr; visited_.clear();
        model_->show(model_->kind, {}, {});
        catalog_->reload();
        library_.load(images_, gameImages_);
        fillGroups();
        fillTable(catalog_->find(kind, id));
    } catch (const std::exception& problem) { QMessageBox::warning(this, "Read Again", qt(problem.what())); }
}

void DatabaseEditor::closeEvent(QCloseEvent* event) {
    if (!mayDiscard()) { event->ignore(); return; }
    ClientSettings settings;
    settings.setValue("database/geometry", saveGeometry());
    settings.setValue("database/split", split_->saveState());
    if (catalog_->unsaved()) { // Dropped. In the game this window is opened again.
        current_ = nullptr; visited_.clear();
        model_->show(model_->kind, {}, {});
        try { catalog_->reload(); fillGroups(); fillTable(); } catch (const std::exception&) {}
    }
    QMainWindow::closeEvent(event);
}
