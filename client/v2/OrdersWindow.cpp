#include "OrdersWindow.hpp"
#include "ScenarioEditor.hpp"
#include "naming.hpp"

#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QRandomGenerator>
#include <QScrollArea>
#include <QTabWidget>
#include <QVBoxLayout>

namespace {
constexpr int SCOPE_ROLE = Qt::UserRole, ID_ROLE = Qt::UserRole + 1;
bool same(const Mission& a, const Mission& b) { return a.id == b.id && std::string(a.name) == b.name && a.orders == b.orders; }
}

OrdersWindow::OrdersWindow(QWidget* parent) : QDialog(parent) {
    setWindowTitle("Missions and Rules of Engagement");
    resize(820, 720);
    auto* layout = new QVBoxLayout(this);
    tabs_ = new QTabWidget(this);
    layout->addWidget(tabs_);

    auto* page = new QWidget(tabs_);
    auto* split = new QHBoxLayout(page);
    auto* left = new QVBoxLayout;
    missions_ = new QListWidget(page);
    missions_->setMaximumWidth(230);
    missions_->setToolTip("The side's own doctrine, for every unit without a mission, and then its missions");
    left->addWidget(missions_, 1);
    auto* leftButtons = new QHBoxLayout;
    new_ = new QPushButton("New Mission", page);
    end_ = new QPushButton("End", page);
    end_->setToolTip("Ends the mission. Its units go back to the side's own doctrine.");
    leftButtons->addWidget(new_);
    leftButtons->addWidget(end_);
    left->addLayout(leftButtons);
    split->addLayout(left);
    auto* right = new QWidget;
    auto* form = new QVBoxLayout(right);
    about_ = new QLabel(right);
    about_->setWordWrap(true);
    about_->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);
    form->addWidget(about_);
    auto* nameRow = new QHBoxLayout;
    nameLabel_ = new QLabel("Name", right);
    name_ = new QLineEdit(right);
    name_->setMaxLength(30);
    nameRow->addWidget(nameLabel_);
    nameRow->addWidget(name_, 1);
    suggest_ = new QPushButton("Suggest Another", right);
    connect(suggest_, &QPushButton::clicked, this, [this] {
        std::string problem;
        try {
            const auto all = naming::load(ScenarioEditor::dataRoot(), problem);
            std::vector<std::string> used;
            for (const auto& m : known_) used.emplace_back(m.name);
            name_->setText(QString::fromStdString(naming::suggest_mission(all, naming::tradition_of(all, countries_, side_), used, QRandomGenerator::global()->generate64())));
            compare();
        } catch (const std::exception&) {} // The name in the field stays.
    });
    nameRow->addWidget(suggest_);
    form->addLayout(nameRow);
    strategy_ = new StrategyPanel(right);
    strategy_->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);
    form->addWidget(strategy_);
    state_ = new QLabel(right);
    state_->setWordWrap(true);
    form->addWidget(state_);
    auto* buttons = new QHBoxLayout;
    order_ = new QPushButton("Order Changes", right);
    revert_ = new QPushButton("Undo Changes", right);
    buttons->addStretch(1);
    buttons->addWidget(revert_);
    buttons->addWidget(order_);
    form->addLayout(buttons);
    unitsLabel_ = new QLabel("<b>Units</b> on this mission. A tick takes effect at once.", right);
    form->addWidget(unitsLabel_);
    units_ = new QListWidget(right);
    units_->setMinimumHeight(units_->fontMetrics().height() * 7);
    units_->setSelectionMode(QAbstractItemView::NoSelection);
    form->addWidget(units_, 1);
    form->addStretch(1); // Takes the room when there is no list of units.
    auto* pageScroll = new QScrollArea(page);
    pageScroll->setWidgetResizable(true);
    pageScroll->setFrameShape(QFrame::NoFrame);
    pageScroll->setWidget(right);
    split->addWidget(pageScroll, 1);
    tabs_->addTab(page, "Missions");
    for (auto* button : {new_, end_, order_, revert_}) button->setAutoDefault(false);

    auto* engagement = new QWidget(tabs_);
    auto* rulesSplit = new QHBoxLayout(engagement);
    scope_ = new QListWidget(engagement);
    scope_->setMaximumWidth(250);
    scope_->setToolTip("Each setting is looked up in the unit first, then in its mission, then in the side. A dot marks those with settings of their own.");
    rulesSplit->addWidget(scope_);
    rules_ = new RulesPanel;
    auto* scroll = new QScrollArea(engagement);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidget(rules_);
    rulesSplit->addWidget(scroll, 1);
    tabs_->addTab(engagement, "Rules of Engagement");

    connect(missions_, &QListWidget::currentItemChanged, this, [this](QListWidgetItem* item) { if (item) choose(static_cast<uint8_t>(item->data(ID_ROLE).toUInt())); });
    connect(new_, &QPushButton::clicked, this, [this] { newMission(); });
    connect(end_, &QPushButton::clicked, this, [this] {
        if (!current_.id || QMessageBox::question(this, windowTitle(), QString("End the mission \"%1\"? Its units go back to the side's own doctrine.").arg(QString::fromUtf8(current_.name))) != QMessageBox::Yes) return;
        StrategyPacket order;
        order.order = MissionOrder::Delete;
        order.mission = current_.id;
        draft_ = false;
        emit ordered(order);
    });
    connect(name_, &QLineEdit::textEdited, this, [this] { compare(); });
    connect(strategy_, &StrategyPanel::edited, this, [this] { compare(); });
    connect(strategy_, &StrategyPanel::pickRequested, this, [this](int which) {
        emit pickRequested(which, StrategyPanel::pointName(strategy_->strategy().style.shape, which));
    });
    connect(order_, &QPushButton::clicked, this, [this] {
        StrategyPacket order;
        order.mission = current_.id;
        order.strategy = strategy_->strategy();
        game_strategy::set_text(order.name, name().toStdString());
        current_.orders = order.strategy;
        game_strategy::set_text(current_.name, order.name);
        draft_ = false;
        ordered_.start();
        emit ordered(order);
        emit previewChanged(current_.id, current_.orders, false);
        refreshButtons();
    });
    connect(revert_, &QPushButton::clicked, this, [this] {
        strategy_->display(current_.orders);
        name_->setText(QString::fromUtf8(current_.name));
        compare();
    });
    connect(units_, &QListWidget::itemChanged, this, [this](QListWidgetItem* item) {
        if (!canCommand_ || !current_.id) return;
        StrategyPacket order;
        order.order = MissionOrder::Assign;
        order.unit = item->data(ID_ROLE).toUInt();
        order.mission = item->checkState() == Qt::Checked ? current_.id : 0;
        assigned_.start();
        emit ordered(order);
    });
    connect(rules_, &RulesPanel::edited, this, [this](uint32_t set, uint32_t reset) {
        const auto* item = scope_->currentItem();
        if (!item || !canCommand_) return;
        rulesEdited_.start();
        emit rulesOrdered(static_cast<DoctrineScope>(item->data(SCOPE_ROLE).toInt()), item->data(ID_ROLE).toUInt(), set, reset, rules_->values());
    });
    connect(scope_, &QListWidget::currentItemChanged, this, [this] { rulesEdited_.invalidate(); });
    known_ = {Mission{}};
    refreshButtons();
}

QString OrdersWindow::name() const { return name_->text().trimmed(); }

void OrdersWindow::restart() {
    draft_ = awaitNew_ = false;
    joinNew_ = 0;
    known_ = {Mission{}};
    current_ = {};
    strategy_->display({});
    missions_->clear();
    scope_->clear();
    units_->clear();
    refreshButtons();
}

void OrdersWindow::showMissions() { tabs_->setCurrentIndex(0); show(); raise(); activateWindow(); }

void OrdersWindow::showRules(DoctrineScope scope, uint32_t id) {
    tabs_->setCurrentIndex(1);
    for (int i = 0; i < scope_->count(); ++i)
        if (scope_->item(i)->data(SCOPE_ROLE).toInt() == static_cast<int>(scope) && scope_->item(i)->data(ID_ROLE).toUInt() == id) scope_->setCurrentRow(i);
    show(); raise(); activateWindow();
}

// It exists at once, doing nothing in particular, so that units can be put on it.
void OrdersWindow::newMission() {
    if (!canCommand_ || draft_) { joinNew_ = 0; return; }
    StrategyPacket order;
    order.mission = NEW_MISSION;
    // Without a name: the server gives it one that the side has not used (GR-111).
    awaitNew_ = true;
    emit ordered(order);
}

void OrdersWindow::choose(uint8_t mission) {
    for (const auto& m : known_) if (m.id == mission) current_ = m;
    draft_ = false;
    strategy_->display(current_.orders);
    name_->setText(QString::fromUtf8(current_.name));
    units_->clear();
    refreshButtons();
}

void OrdersWindow::compare() {
    draft_ = !(strategy_->strategy() == current_.orders) || (current_.id && name() != QString::fromUtf8(current_.name));
    emit previewChanged(current_.id, strategy_->strategy(), draft_);
    refreshButtons();
}

void OrdersWindow::refreshButtons() {
    const bool mission = current_.id != 0;
    const std::string problem = mission && name().isEmpty() ? "the mission needs a name" : game_strategy::problem(strategy_->strategy());
    order_->setEnabled(draft_ && canCommand_ && problem.empty());
    revert_->setEnabled(draft_);
    state_->setText(!problem.empty() ? QString("Not possible yet: %1.").arg(QString::fromStdString(problem))
        : draft_ ? "Changed, but not ordered yet. Order or undo it before going on to another mission." : QString());
    // One thing at a time: a half-made change is never lost by a click elsewhere.
    missions_->setEnabled(!draft_);
    new_->setEnabled(canCommand_ && !draft_ && known_.size() <= MAX_MISSIONS);
    end_->setEnabled(canCommand_ && !draft_ && mission);
    strategy_->setEnabled(canCommand_);
    name_->setEnabled(canCommand_);
    suggest_->setEnabled(canCommand_);
    for (QWidget* part : {static_cast<QWidget*>(nameLabel_), static_cast<QWidget*>(name_), static_cast<QWidget*>(suggest_), static_cast<QWidget*>(unitsLabel_), static_cast<QWidget*>(units_)}) part->setVisible(mission);
    about_->setText(QString(mission ? "What this mission is to do." : "What units without a mission are to do.") +
        " The computer follows it whenever it commands your side; while you command, ships wait for your orders, but the rules of engagement, "
        "radar and sonar that come with it count for them too.");
}

void OrdersWindow::refreshMissions(const SnapshotPacket& picture) {
    std::vector<Mission> now{Mission{}};
    countries_.clear();
    for (size_t i = 0; i < picture.track_count; ++i) if (const auto& t = picture.tracks[i]; t.tactical[0]) { countries_.emplace_back(t.nationality); side_ = t.side; }
    now.front().orders = picture.side_strategy;
    now.insert(now.end(), picture.missions.begin(), picture.missions.end());
    uint8_t wanted = current_.id;
    if (awaitNew_ && now.size() > known_.size()) {
        awaitNew_ = false;
        wanted = now.back().id;
        if (joinNew_) {
            StrategyPacket join;
            join.order = MissionOrder::Assign; join.unit = std::exchange(joinNew_, 0); join.mission = wanted;
            emit ordered(join);
        }
    }
    if (std::none_of(now.begin(), now.end(), [&](const Mission& m) { return m.id == wanted; })) wanted = 0;
    known_ = std::move(now);
    // An order just given takes a moment to come back.
    const bool waiting = ordered_.isValid() && ordered_.elapsed() < 1500;
    const Mission& fresh = *std::find_if(known_.begin(), known_.end(), [&](const Mission& m) { return m.id == wanted; });
    if (wanted != current_.id) choose(wanted);
    else if (!waiting && !same(fresh, current_)) {
        const bool rules = !(fresh.orders.rules == current_.orders.rules) || fresh.orders.rules_set != current_.orders.rules_set;
        current_ = fresh;
        if (!draft_) { strategy_->display(current_.orders); name_->setText(QString::fromUtf8(current_.name)); }
        else { if (rules) strategy_->takeRules(current_.orders); compare(); }
    }
    const QSignalBlocker quiet(missions_);
    while (missions_->count() > static_cast<int>(known_.size())) delete missions_->takeItem(missions_->count() - 1);
    for (size_t i = 0; i < known_.size(); ++i) {
        const Mission& m = known_[i];
        const QString doctrine = QString::fromUtf8(m.orders.style.name), text = m.id ? QString::fromUtf8(m.name) + "\n     " + doctrine : "Units without a mission\n     " + doctrine;
        auto* item = i < static_cast<size_t>(missions_->count()) ? missions_->item(static_cast<int>(i)) : new QListWidgetItem(missions_);
        if (item->text() != text) item->setText(text);
        item->setData(ID_ROLE, m.id);
        if (m.id == current_.id && missions_->currentRow() != static_cast<int>(i)) missions_->setCurrentRow(static_cast<int>(i));
    }
}

void OrdersWindow::refreshUnits(const SnapshotPacket& picture) {
    if (!current_.id || (assigned_.isValid() && assigned_.elapsed() < 1000)) return;
    const QSignalBlocker quiet(units_);
    int row = 0;
    for (size_t i = 0; i < picture.track_count; ++i) {
        const auto& t = picture.tracks[i];
        if (t.solution != ContactSolution::Exact || t.is_missile) continue;
        auto* item = row < units_->count() ? units_->item(row) : new QListWidgetItem(units_);
        ++row;
        QString text = QString::fromUtf8(t.label);
        for (const auto& m : known_) if (m.id && m.id == t.mission && m.id != current_.id) text += "   (now on " + QString::fromUtf8(m.name) + ")";
        if (item->text() != text) item->setText(text);
        item->setData(ID_ROLE, static_cast<uint32_t>(t.id));
        item->setFlags(canCommand_ ? Qt::ItemIsEnabled | Qt::ItemIsUserCheckable : Qt::NoItemFlags);
        const auto state = t.mission == current_.id ? Qt::Checked : Qt::Unchecked;
        if (item->data(Qt::CheckStateRole).isNull() || item->checkState() != state) item->setCheckState(state);
    }
    while (units_->count() > row) delete units_->takeItem(units_->count() - 1);
}

void OrdersWindow::update(const SnapshotPacket& picture, bool canCommand) {
    canCommand_ = canCommand;
    refreshMissions(picture);
    refreshButtons();
    if (!isVisible()) return;
    refreshUnits(picture);

    // The side, its missions with the units on them, and the units without one.
    struct Line { DoctrineScope scope; uint32_t id; QString text; };
    std::vector<Line> wanted{{DoctrineScope::Side, 0, "Whole side"}};
    const auto units_of = [&](uint8_t mission) {
        for (size_t i = 0; i < picture.track_count; ++i) {
            const auto& t = picture.tracks[i];
            if (t.solution == ContactSolution::Exact && !t.is_missile && t.mission == mission)
                wanted.push_back({DoctrineScope::Unit, static_cast<uint32_t>(t.id), QString(t.doctrine_own ? "      • " : "         ") + QString::fromUtf8(t.label)});
        }
    };
    for (size_t i = 1; i < known_.size(); ++i) {
        wanted.push_back({DoctrineScope::Mission, known_[i].id, QString(known_[i].orders.rules_set ? "• " : "   ") + "Mission: " + QString::fromUtf8(known_[i].name)});
        units_of(known_[i].id);
    }
    wanted.push_back({DoctrineScope::Mission, 0, QString(known_[0].orders.rules_set ? "• " : "   ") + "Without a mission: " + QString::fromUtf8(known_[0].orders.style.name)});
    units_of(0);
    const auto is = [](const QListWidgetItem* item, const Line& line) { return item->data(SCOPE_ROLE).toInt() == static_cast<int>(line.scope) && item->data(ID_ROLE).toUInt() == line.id; };
    bool as_before = scope_->count() == static_cast<int>(wanted.size());
    for (size_t i = 0; as_before && i < wanted.size(); ++i) as_before = is(scope_->item(static_cast<int>(i)), wanted[i]);
    if (!as_before) {
        Line chosen{DoctrineScope::Side, 0, {}};
        if (const auto* item = scope_->currentItem()) chosen = {static_cast<DoctrineScope>(item->data(SCOPE_ROLE).toInt()), item->data(ID_ROLE).toUInt(), {}};
        scope_->clear();
        for (const auto& line : wanted) {
            auto* item = new QListWidgetItem(line.text, scope_);
            item->setData(SCOPE_ROLE, static_cast<int>(line.scope));
            item->setData(ID_ROLE, line.id);
            if (is(item, chosen)) scope_->setCurrentItem(item);
        }
        if (!scope_->currentItem()) scope_->setCurrentRow(0);
    }
    for (size_t i = 0; i < wanted.size(); ++i)
        if (scope_->item(static_cast<int>(i))->text() != wanted[i].text) scope_->item(static_cast<int>(i))->setText(wanted[i].text);

    rules_->setEnabled(canCommand);
    if (rulesEdited_.isValid() && rulesEdited_.elapsed() < 1000) return; // Leave a fresh change alone until the server has answered.
    const auto* item = scope_->currentItem();
    const auto scope = item ? static_cast<DoctrineScope>(item->data(SCOPE_ROLE).toInt()) : DoctrineScope::Side;
    const uint32_t id = item ? item->data(ID_ROLE).toUInt() : 0;
    if (scope == DoctrineScope::Side) rules_->displaySide(picture.side_doctrine);
    else if (scope == DoctrineScope::Mission) rules_->displayMission(picture.orders_of(static_cast<uint8_t>(id)), picture.side_doctrine);
    else for (size_t i = 0; i < picture.track_count; ++i) {
        const auto& t = picture.tracks[i];
        if (t.solution != ContactSolution::Exact || t.id != id) continue;
        QString mission;
        for (const auto& m : picture.missions) if (m.id == t.mission) mission = QString::fromUtf8(m.name);
        rules_->displayUnit(t.doctrine, t.doctrine_own, picture.orders_of(t.mission), mission);
    }
}
