#include "DoctrineEditor.hpp"
#include "OrderPanels.hpp"
#include "ScenarioEditor.hpp"
#include "Theme.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QVBoxLayout>

DoctrineStore& DoctrineStore::instance() { static DoctrineStore store; return store; }

DoctrineStore::DoctrineStore() {
    try { catalog_ = game_strategy::Catalog::load(ScenarioEditor::dataRoot()); }
    catch (const std::exception& problem) { catalog_.list = {game_strategy::Definition{}}; catalog_.user_problem = problem.what(); }
}

void DoctrineStore::store(game_strategy::Catalog next) {
    // Saving would replace a file that somebody may still want to repair.
    if (!catalog_.user_problem.empty()) throw std::runtime_error("config/doctrines_user.json cannot be read (" + catalog_.user_problem + "). Repair or remove it, then start again.");
    next.save_user(ScenarioEditor::dataRoot());
    catalog_ = std::move(next);
}

void DoctrineStore::save(const game_strategy::Definition& definition) {
    if (const std::string wrong = game_strategy::problem(definition.style); !wrong.empty()) throw std::runtime_error(wrong);
    auto next = catalog_;
    std::optional<DoctrineStyle> before;
    for (auto& known : next.list)
        if (std::string(known.style.key) == definition.style.key) {
            if (!known.user) throw std::runtime_error("this doctrine comes with the game");
            before = known.style;
            known = definition;
        }
    if (!before) next.list.push_back(definition);
    store(std::move(next));
    emit changed();
    if (before && !(*before == definition.style)) emit replaced(*before, definition.style);
}

void DoctrineStore::remove(const std::string& key) {
    auto next = catalog_;
    std::erase_if(next.list, [&](const auto& d) { return d.user && key == d.style.key; });
    store(std::move(next));
    emit changed();
}

std::string DoctrineStore::newKey(const std::string& name) const {
    std::string base;
    for (const char c : name) {
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) base += c;
        else if (c >= 'A' && c <= 'Z') base += static_cast<char>(c + 32);
        else if (!base.empty() && base.back() != '_') base += '_';
    }
    base = base.substr(0, 18);
    while (!base.empty() && base.back() == '_') base.pop_back();
    if (base.empty()) base = "doctrine";
    std::string key = base;
    for (int n = 2; catalog_.find(key); ++n) key = base + "_" + std::to_string(n);
    return key;
}

DoctrineEditor::DoctrineEditor(const std::string& key, QWidget* parent) : QDialog(parent) {
    setWindowTitle("Define Doctrines");
    resize(860, 700);
    auto* layout = new QVBoxLayout(this);
    auto* split = new QHBoxLayout;
    auto* left = new QVBoxLayout;
    list_ = new QListWidget(this);
    list_->setMaximumWidth(240);
    left->addWidget(list_, 1);
    auto* leftButtons = new QHBoxLayout;
    auto* fresh = new QPushButton("New", this);
    copy_ = new QPushButton("Copy", this);
    delete_ = new QPushButton("Delete", this);
    for (auto* button : {fresh, copy_, delete_}) { button->setAutoDefault(false); leftButtons->addWidget(button); }
    left->addLayout(leftButtons);
    split->addLayout(left);

    form_ = new QWidget;
    rows_ = new QFormLayout(form_);
    const auto choices = [this](const auto& options) {
        auto* box = new QComboBox(form_);
        for (const auto& option : options) box->addItem(option.label);
        connect(box, qOverload<int>(&QComboBox::activated), this, [this] { read(); });
        return box;
    };
    const auto number = [this](double low, double high, const QString& unit, const QString& zero = {}) {
        auto* box = new QDoubleSpinBox(form_);
        box->setRange(low, high); box->setDecimals(0); box->setSuffix(unit); box->setSpecialValueText(zero);
        connect(box, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this] { read(); });
        return box;
    };
    const auto check = [this](const QString& text) {
        auto* box = new QCheckBox(text, form_);
        connect(box, &QCheckBox::toggled, this, [this] { read(); });
        return box;
    };
    const auto heading = [this](const QString& text) { rows_->addRow(new QLabel("<b>" + text + "</b>", form_)); };
    name_ = new QLineEdit(form_);
    name_->setMaxLength(30);
    connect(name_, &QLineEdit::textEdited, this, [this] { read(); });
    summary_ = new QPlainTextEdit(form_);
    summary_->setTabChangesFocus(true);
    summary_->setFixedHeight(summary_->fontMetrics().height() * 4);
    connect(summary_, &QPlainTextEdit::textChanged, this, [this] { read(); });
    rows_->addRow("Name", name_);
    rows_->addRow("What it is for", summary_);
    heading("Where");
    rows_->addRow("Area", shape_ = choices(game_strategy::SHAPES));
    rows_->addRow("Line reaches to each side", arc_ = number(5, 180, " °"));
    rows_->addRow("", travel_ = check("Go straight there first, looking for nobody on the way"));
    rows_->addRow("", supply_ = check("Supply ships come along"));
    rows_->addRow("Radius or width to start with", radius_ = number(game_strategy::MIN_RADIUS_NM, game_strategy::MAX_RADIUS_NM, " nm"));
    rows_->addRow("Follow contacts beyond it", pursuit_ = number(0, game_strategy::MAX_PURSUIT_NM, " nm"));
    heading("Whom it is about");
    rows_->addRow("Looks for and goes after", targets_ = choices(game_strategy::TARGETS));
    targets_->setToolTip("The rules of engagement say whom it may fire at. This is about where it goes.");
    heading("Unknown contacts");
    rows_->addRow("Looks at first", look_ = choices(game_strategy::LOOKS));
    rows_->addRow("How close", inspect_ = number(1, 50, " nm"));
    rows_->addRow("", onHold_ = check("Look even when the rules let it attack nobody"));
    heading("Known enemies");
    rows_->addRow("Ships", enemy_ = choices(game_strategy::ENEMIES));
    rows_->addRow("Distance kept", keep_ = number(0, 200, " nm", "As its weapons suggest"));
    heading("How");
    rows_->addRow("Patrol speed, ships", patrol_ = number(0, 60, " kt", "As in the scenario, 12 kt or more"));
    rows_->addRow("Patrol speed, submarines", submarine_ = number(0, 60, " kt", "As in the scenario, 5 to 10 kt"));
    submarine_->setToolTip("A submarine never goes so fast that its propeller is heard");
    heading("Rules of engagement it starts with");
    rulesText_ = new QLabel(form_);
    rulesText_->setWordWrap(true);
    rules_ = new QPushButton("Change…", form_);
    rules_->setAutoDefault(false);
    rows_->addRow(rulesText_);
    rows_->addRow("", rules_);
    connect(rules_, &QPushButton::clicked, this, [this] { editRules(); });
    auto* scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setWidget(form_);
    auto* right = new QVBoxLayout;
    right->addWidget(scroll, 1);
    words_ = new QLabel(this);
    words_->setWordWrap(true);
    words_->setMinimumHeight(words_->fontMetrics().height() * 5);
    words_->setAlignment(Qt::AlignTop);
    right->addWidget(words_);
    split->addLayout(right, 1);
    layout->addLayout(split, 1);
    auto* bottom = new QHBoxLayout;
    state_ = new QLabel(this);
    state_->setWordWrap(true);
    bottom->addWidget(state_, 1);
    save_ = new QPushButton("Save", this);
    auto* close = new QPushButton("Close", this);
    for (auto* button : {save_, close}) { button->setAutoDefault(false); bottom->addWidget(button); }
    layout->addLayout(bottom);

    connect(list_, &QListWidget::itemClicked, this, [this](QListWidgetItem* item) {
        const std::string wanted = item->data(Qt::UserRole).toString().toStdString();
        if (wanted == shown_.style.key && !isNew_) return;
        if (!maySwitch()) { fillList(shown_.style.key); return; }
        if (const auto* known = DoctrineStore::instance().catalog().find(wanted)) { isNew_ = false; display(*known); }
        fillList(wanted);
    });
    connect(fresh, &QPushButton::clicked, this, [this] {
        if (!maySwitch()) return;
        game_strategy::Definition blank;
        blank.style.shape = DoctrineShape::Circle;
        startCopy(blank, "New doctrine");
    });
    connect(copy_, &QPushButton::clicked, this, [this] {
        const auto from = shown_;
        if (maySwitch()) startCopy(from, QString::fromUtf8(from.style.name) + " (copy)");
    });
    connect(delete_, &QPushButton::clicked, this, [this] {
        if (!isNew_) {
            if (QMessageBox::question(this, windowTitle(), QString("Delete \"%1\"? Scenarios that use it keep their own copy.").arg(QString::fromUtf8(shown_.style.name))) != QMessageBox::Yes) return;
            try { DoctrineStore::instance().remove(shown_.style.key); }
            catch (const std::exception& problem) { QMessageBox::warning(this, windowTitle(), QString::fromUtf8(problem.what())); return; }
        }
        isNew_ = dirty_ = false;
        display(DoctrineStore::instance().catalog().list.front());
        fillList(shown_.style.key);
    });
    connect(save_, &QPushButton::clicked, this, [this] { save(); });
    connect(close, &QPushButton::clicked, this, &DoctrineEditor::reject);
    const auto& catalog = DoctrineStore::instance().catalog();
    const auto* first = catalog.find(key);
    display(first ? *first : catalog.list.front());
    fillList(shown_.style.key);
}

void DoctrineEditor::reject() { if (maySwitch()) QDialog::reject(); }

void DoctrineEditor::startCopy(game_strategy::Definition from, const QString& name) {
    from.user = true;
    game_strategy::set_text(from.style.name, name.toStdString());
    game_strategy::set_text(from.style.key, DoctrineStore::instance().newKey(name.toStdString()));
    isNew_ = true;
    display(from);
    dirty_ = true;
    refresh();
    fillList({});
    name_->setFocus();
    name_->selectAll();
}

void DoctrineEditor::fillList(const std::string& key) {
    list_->clear();
    const auto& catalog = DoctrineStore::instance().catalog();
    for (const bool user : {false, true}) {
        auto* title = new QListWidgetItem(user ? "My doctrines" : "Supplied", list_);
        QFont bold = list_->font();
        bold.setBold(true);
        title->setFont(bold);
        title->setFlags(Qt::NoItemFlags);
        for (const auto& d : catalog.list) {
            if (d.user != user) continue;
            auto* item = new QListWidgetItem("   " + QString::fromUtf8(d.style.name), list_);
            item->setData(Qt::UserRole, QString(d.style.key));
            if (key == d.style.key) list_->setCurrentItem(item);
        }
        if (user && isNew_) {
            auto* item = new QListWidgetItem("   " + QString::fromUtf8(shown_.style.name) + " *", list_);
            item->setData(Qt::UserRole, QString(shown_.style.key));
            list_->setCurrentItem(item);
        }
    }
}

void DoctrineEditor::display(const game_strategy::Definition& definition) {
    filling_ = true;
    shown_ = definition;
    dirty_ = false;
    const auto& d = definition.style;
    name_->setText(QString::fromUtf8(d.name));
    summary_->setPlainText(QString::fromStdString(definition.summary));
    shape_->setCurrentIndex(static_cast<int>(d.shape)); look_->setCurrentIndex(static_cast<int>(d.look_first));
    enemy_->setCurrentIndex(static_cast<int>(d.enemy)); targets_->setCurrentIndex(static_cast<int>(d.targets));
    travel_->setChecked(d.travel_first); onHold_->setChecked(d.look_on_hold); supply_->setChecked(d.supply_ships);
    arc_->setValue(d.arc_deg); inspect_->setValue(d.inspect_nm); keep_->setValue(d.keep_nm);
    patrol_->setValue(d.patrol_kts); submarine_->setValue(d.submarine_kts);
    radius_->setValue(definition.radius_nm); pursuit_->setValue(definition.pursuit_nm);
    filling_ = false;
    refresh();
}

void DoctrineEditor::read() {
    if (filling_ || !shown_.user) return;
    auto& d = shown_.style;
    game_strategy::set_text(d.name, name_->text().trimmed().toStdString());
    shown_.summary = summary_->toPlainText().toStdString();
    d.shape = static_cast<DoctrineShape>(shape_->currentIndex()); d.look_first = static_cast<LookFirst>(look_->currentIndex());
    d.enemy = static_cast<EnemyAction>(enemy_->currentIndex()); d.targets = static_cast<TargetChoice>(targets_->currentIndex());
    const bool somewhere = d.shape != DoctrineShape::Anywhere;
    d.travel_first = somewhere && travel_->isChecked(); d.supply_ships = somewhere && supply_->isChecked();
    d.look_on_hold = onHold_->isChecked();
    d.arc_deg = static_cast<float>(arc_->value()); d.inspect_nm = static_cast<float>(inspect_->value()); d.keep_nm = static_cast<float>(keep_->value());
    d.patrol_kts = static_cast<float>(patrol_->value()); d.submarine_kts = static_cast<float>(submarine_->value());
    shown_.radius_nm = static_cast<float>(radius_->value()); shown_.pursuit_nm = static_cast<float>(pursuit_->value());
    dirty_ = true;
    if (auto* item = list_->currentItem()) item->setText("   " + QString::fromUtf8(d.name) + " *");
    refresh();
}

void DoctrineEditor::editRules() {
    QDialog dialog(this);
    dialog.setWindowTitle("Rules of Engagement — " + QString::fromUtf8(shown_.style.name));
    dialog.resize(480, 640);
    auto* layout = new QVBoxLayout(&dialog);
    auto* about = new QLabel("A mission with this doctrine starts with the settings marked Own. The others follow the side.", &dialog);
    about->setWordWrap(true);
    layout->addWidget(about);
    auto* panel = new RulesPanel;
    auto* scroll = new QScrollArea(&dialog);
    scroll->setWidgetResizable(true);
    scroll->setWidget(panel);
    layout->addWidget(scroll);
    auto* close = new QPushButton("Close", &dialog);
    connect(close, &QPushButton::clicked, &dialog, &QDialog::accept);
    layout->addWidget(close, 0, Qt::AlignRight);
    const auto show = [&] { panel->display(shown_.rules, shown_.rules_set, [](DoctrineField) { return QString("from side"); }, "Follow the Side in Everything"); };
    connect(panel, &RulesPanel::edited, &dialog, [&](uint32_t set, uint32_t reset) {
        const Doctrine values = panel->values();
        for (size_t i = 0; i < DOCTRINE_FIELDS; ++i) {
            if (set >> i & 1u) { shown_.rules.value[i] = values.value[i]; shown_.rules_set |= 1u << i; }
            if (reset >> i & 1u) { shown_.rules.value[i] = Doctrine{}.value[i]; shown_.rules_set &= ~(1u << i); }
        }
        read();
        show();
    });
    show();
    dialog.exec();
}

void DoctrineEditor::refresh() {
    const auto& d = shown_.style;
    form_->setEnabled(shown_.user);
    const bool somewhere = d.shape != DoctrineShape::Anywhere;
    travel_->setEnabled(somewhere); supply_->setEnabled(somewhere); pursuit_->setEnabled(somewhere);
    arc_->setEnabled(d.shape == DoctrineShape::Line);
    radius_->setEnabled(somewhere && d.shape != DoctrineShape::Line);
    const bool goes = d.targets != TargetChoice::Aircraft;
    look_->setEnabled(goes); enemy_->setEnabled(goes);
    inspect_->setEnabled(goes && d.look_first != LookFirst::Nobody); onHold_->setEnabled(goes && d.look_first != LookFirst::Nobody);
    keep_->setEnabled(goes && d.enemy != EnemyAction::Ignore);
    const std::string rules = game_strategy::explain_rules(shown_.rules, shown_.rules_set);
    rulesText_->setText(rules.empty() ? "None: units follow their side." : QString::fromStdString(rules));
    words_->setText("<b>In words:</b> " + QString::fromStdString(game_strategy::explain(d)).toHtmlEscaped());
    const std::string wrong = game_strategy::problem(d);
    save_->setEnabled(shown_.user && dirty_ && wrong.empty());
    delete_->setEnabled(shown_.user);
    const auto& broken = DoctrineStore::instance().catalog().user_problem;
    state_->setText(!broken.empty() ? "Your own doctrines could not be read: " + QString::fromStdString(broken)
        : !shown_.user ? "This one comes with the game. Press Copy to make a version of your own."
        : !wrong.empty() ? "Not possible yet: " + QString::fromStdString(wrong) + "." : dirty_ ? "Not saved yet." : "Saved.");
}

bool DoctrineEditor::save() {
    if (isNew_) game_strategy::set_text(shown_.style.key, DoctrineStore::instance().newKey(shown_.style.name)); // From the final name.
    try { DoctrineStore::instance().save(shown_); }
    catch (const std::exception& problem) {
        QMessageBox::warning(this, windowTitle(), QString("The doctrine was not saved.\n\n%1").arg(QString::fromUtf8(problem.what())));
        return false;
    }
    isNew_ = dirty_ = false;
    fillList(shown_.style.key);
    refresh();
    return true;
}

bool DoctrineEditor::maySwitch() {
    if (!dirty_) return true;
    const auto answer = QMessageBox::question(this, windowTitle(), QString("Save \"%1\"?").arg(QString::fromUtf8(shown_.style.name)),
        QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::Save);
    if (answer == QMessageBox::Save) return save();
    if (answer == QMessageBox::Discard) isNew_ = dirty_ = false;
    return answer == QMessageBox::Discard;
}
