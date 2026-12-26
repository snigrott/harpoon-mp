#include "OrdersWindow.hpp"

#include <QListWidget>
#include <QScrollArea>
#include <QTabWidget>
#include <QVBoxLayout>

OrdersWindow::OrdersWindow(QWidget* parent) : QDialog(parent) {
    setWindowTitle("Doctrine and Rules of Engagement");
    resize(620, 640);
    auto* layout = new QVBoxLayout(this);
    tabs_ = new QTabWidget(this);
    layout->addWidget(tabs_);

    auto* doctrine = new QWidget(tabs_);
    auto* doctrineLayout = new QVBoxLayout(doctrine);
    auto* about = new QLabel("What your side is trying to do. The area is shown on the map. The computer follows this whenever "
                             "it commands your side; while you command, the ships wait for your orders.", doctrine);
    about->setWordWrap(true);
    doctrineLayout->addWidget(about);
    strategy_ = new StrategyPanel(doctrine);
    doctrineLayout->addWidget(strategy_);
    state_ = new QLabel(doctrine);
    state_->setWordWrap(true);
    doctrineLayout->addWidget(state_);
    auto* buttons = new QHBoxLayout;
    order_ = new QPushButton("Set Doctrine", doctrine);
    revert_ = new QPushButton("Undo Changes", doctrine);
    buttons->addStretch(1);
    buttons->addWidget(revert_);
    buttons->addWidget(order_);
    doctrineLayout->addLayout(buttons);
    doctrineLayout->addStretch(1);
    tabs_->addTab(doctrine, "Doctrine");

    auto* engagement = new QWidget(tabs_);
    auto* split = new QHBoxLayout(engagement);
    scope_ = new QListWidget(engagement);
    scope_->setMaximumWidth(210);
    scope_->setToolTip("The whole side, or one unit. Units with settings of their own are marked with a dot.");
    split->addWidget(scope_);
    rules_ = new RulesPanel;
    auto* scroll = new QScrollArea(engagement);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidget(rules_);
    split->addWidget(scroll, 1);
    tabs_->addTab(engagement, "Rules of Engagement");

    connect(strategy_, &StrategyPanel::edited, this, [this] {
        draft_ = !(strategy_->strategy() == current_);
        emit previewChanged(strategy_->strategy(), draft_);
        refreshButtons();
    });
    connect(strategy_, &StrategyPanel::pickRequested, this, [this](int which) {
        emit pickRequested(which, StrategyPanel::pointName(strategy_->strategy().style.shape, which));
    });
    connect(order_, &QPushButton::clicked, this, [this] {
        current_ = strategy_->strategy();
        draft_ = false;
        ordered_.start();
        emit strategyOrdered(current_);
        emit previewChanged(current_, false);
        refreshButtons();
    });
    connect(revert_, &QPushButton::clicked, this, [this] {
        strategy_->display(current_);
        draft_ = false;
        emit previewChanged(current_, false);
        refreshButtons();
    });
    connect(rules_, &RulesPanel::edited, this, [this](uint32_t set, uint32_t reset) {
        const auto* item = scope_->currentItem();
        if (!item || !canCommand_) return;
        rulesEdited_.start();
        emit rulesOrdered(item->data(Qt::UserRole).toUInt(), set, reset, rules_->values());
    });
    connect(scope_, &QListWidget::currentItemChanged, this, [this] { rulesEdited_.invalidate(); });
    refreshButtons();
}

void OrdersWindow::restart() {
    draft_ = false;
    current_ = {};
    strategy_->display({});
    scope_->clear();
    refreshButtons();
}

void OrdersWindow::showDoctrine() { tabs_->setCurrentIndex(0); show(); raise(); activateWindow(); }

void OrdersWindow::showRules(uint32_t unit) {
    tabs_->setCurrentIndex(1);
    for (int i = 0; i < scope_->count(); ++i)
        if (scope_->item(i)->data(Qt::UserRole).toUInt() == unit) scope_->setCurrentRow(i);
    show(); raise(); activateWindow();
}

void OrdersWindow::refreshButtons() {
    const std::string problem = game_strategy::problem(strategy_->strategy());
    order_->setEnabled(draft_ && canCommand_ && problem.empty());
    revert_->setEnabled(draft_);
    state_->setText(!problem.empty() ? QString("Not possible yet: %1.").arg(QString::fromStdString(problem))
        : draft_ ? "Changed, but not ordered yet." : QString());
}

void OrdersWindow::update(const SnapshotPacket& picture, bool canCommand) {
    canCommand_ = canCommand;
    // An order just given takes a moment to come back.
    const bool waiting = ordered_.isValid() && ordered_.elapsed() < 1500;
    if (!waiting && !(picture.side_strategy == current_)) {
        current_ = picture.side_strategy;
        if (!draft_) strategy_->display(current_);
        else draft_ = !(strategy_->strategy() == current_);
    }
    strategy_->setEnabled(canCommand);
    refreshButtons();
    if (!isVisible()) return;

    // One line for the side and one for each unit.
    std::vector<std::pair<uint32_t, QString>> wanted{{0, "Whole side"}};
    for (size_t i = 0; i < picture.track_count; ++i) {
        const auto& t = picture.tracks[i];
        if (t.solution == ContactSolution::Exact && !t.is_missile)
            wanted.emplace_back(static_cast<uint32_t>(t.id), QString(t.doctrine_own ? "• " : "   ") + QString::fromUtf8(t.label));
    }
    bool same = scope_->count() == static_cast<int>(wanted.size());
    for (size_t i = 0; same && i < wanted.size(); ++i) same = scope_->item(static_cast<int>(i))->data(Qt::UserRole).toUInt() == wanted[i].first;
    if (!same) {
        const uint32_t chosen = scope_->currentItem() ? scope_->currentItem()->data(Qt::UserRole).toUInt() : 0;
        scope_->clear();
        for (const auto& [id, text] : wanted) {
            auto* item = new QListWidgetItem(text, scope_);
            item->setData(Qt::UserRole, id);
            if (id == chosen) scope_->setCurrentItem(item);
        }
        if (!scope_->currentItem()) scope_->setCurrentRow(0);
    }
    for (size_t i = 0; i < wanted.size(); ++i)
        if (scope_->item(static_cast<int>(i))->text() != wanted[i].second) scope_->item(static_cast<int>(i))->setText(wanted[i].second);

    rules_->setEnabled(canCommand);
    if (rulesEdited_.isValid() && rulesEdited_.elapsed() < 1000) return; // Leave a fresh change alone until the server has answered.
    const uint32_t unit = scope_->currentItem() ? scope_->currentItem()->data(Qt::UserRole).toUInt() : 0;
    if (unit == 0) { rules_->display(picture.side_doctrine, 0, false); return; }
    for (size_t i = 0; i < picture.track_count; ++i)
        if (picture.tracks[i].solution == ContactSolution::Exact && picture.tracks[i].id == unit)
            rules_->display(picture.tracks[i].doctrine, picture.tracks[i].doctrine_own, true);
}
