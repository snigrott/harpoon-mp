#include "PlayersPanel.hpp"
#include "Theme.hpp"

#include <QApplication>
#include <QComboBox>
#include <QDateTime>
#include <QEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <cmath>

QStringList PlayersPanel::State::mates() const {
    QStringList names;
    for (const auto& player : players) if (player.side == side && player.name != you) names << player.name;
    return names;
}

PlayersPanel::State PlayersPanel::read(const nlohmann::json& list, const QString& side) {
    const auto word = [](const nlohmann::json& object, const char* key) {
        return object.is_object() && object.contains(key) && object[key].is_string() ? QString::fromStdString(player_name::tidy(object[key].get<std::string>())) : QString(); };
    const auto yes = [](const nlohmann::json& object, const char* key) { return object.is_object() && object.contains(key) && object[key].is_boolean() && object[key].get<bool>(); };
    State state;
    state.connected = true;
    state.side = side;
    state.you = word(list, "you");
    state.paused = word(list, "paused");
    state.host = yes(list, "host");
    state.lobby = yes(list, "lobby");
    state.turns = yes(list, "turns");
    if (list.contains("players") && list["players"].is_array())
        for (const auto& player : list["players"]) state.players.push_back({word(player, "name"), word(player, "side"), yes(player, "ready"), yes(player, "host")});
    if (list.contains("addresses") && list["addresses"].is_array())
        for (const auto& at : list["addresses"]) { // Not word(): a name may not have the colon of a port.
            const auto part = [&](const char* key) { return at.is_object() && at.contains(key) && at[key].is_string() ? QString::fromStdString(chat::tidy(at[key].get<std::string>())) : QString(); };
            state.addresses << part("address") + "  from " + part("from");
        }
    return state;
}

PlayersPanel::PlayersPanel(QWidget* parent) : QWidget(parent) {
    auto* column = new QVBoxLayout(this);
    status_ = new QLabel(this);
    status_->setWordWrap(true);
    status_->setTextFormat(Qt::PlainText);
    column->addWidget(status_);
    styles_ = new QLabel(this);
    styles_->setTextFormat(Qt::PlainText);
    styles_->setToolTip("How each side plays. The host chooses it with the scenario");
    styles_->hide();
    column->addWidget(styles_);
    addresses_ = new QLabel(this);
    addresses_->setWordWrap(true);
    addresses_->setTextFormat(Qt::PlainText);
    addresses_->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
    addresses_->setToolTip("Give one of these to the other players. From the internet, the router must forward this UDP port to the server.");
    column->addWidget(addresses_);
    list_ = new QTreeWidget(this);
    list_->setHeaderLabels({"Player", "Side", ""});
    list_->setRootIsDecorated(false);
    list_->setAccessibleName("Players");
    list_->setMinimumHeight(92);
    column->addWidget(list_, 2);
    auto* row = new QHBoxLayout;
    const auto button = [&](const QString& text, const QString& tip, auto&& slot) {
        auto* made = new QPushButton(text, this);
        made->setToolTip(tip);
        connect(made, &QPushButton::clicked, this, slot);
        row->addWidget(made);
        return made;
    };
    ready_ = button("Ready", "Tells the host that you are ready to begin", [this](bool on) { act(on ? LobbyAction::Ready : LobbyAction::NotReady, {}); });
    ready_->setCheckable(true);
    start_ = button("Start Game", "Time begins to run for everybody", [this] { act(LobbyAction::Start, {}); });
    pause_ = button("Pause", "Stops the time for everybody. Any player can pause, and any player can go on.",
        [this] { act(state_.paused.isEmpty() ? LobbyAction::Pause : LobbyAction::Resume, {}); });
    scenario_ = button("Scenario…", "Choose another scenario for everybody", [this] { chooseScenario(); });
    remove_ = button("Remove", "Disconnects the player chosen in the list", [this] { if (!chosen().isEmpty()) act(LobbyAction::Remove, chosen()); });
    row->addStretch(1);
    column->addLayout(row);
    history_ = new QPlainTextEdit(this);
    history_->setReadOnly(true);
    history_->setMaximumBlockCount(500);
    history_->setAccessibleName("Chat");
    column->addWidget(history_, 5);
    auto* bottom = new QHBoxLayout;
    to_ = new QComboBox(this);
    to_->addItems({"To my side", "To everyone"});
    to_->setAccessibleName("Who reads it");
    line_ = new QLineEdit(this);
    line_->setPlaceholderText("Write a message, then Enter");
    line_->setMaxLength(static_cast<int>(chat::MAX_BYTES));
    bottom->addWidget(to_);
    bottom->addWidget(line_, 1);
    column->addLayout(bottom);
    connect(line_, &QLineEdit::returnPressed, this, &PlayersPanel::send);
    connect(list_, &QTreeWidget::itemSelectionChanged, this, [this] { remove_->setEnabled(state_.host && !chosen().isEmpty()); });
    show(State{});
}

void PlayersPanel::setStyles(const QString& styles) {
    styles_->setText("Play styles: " + styles);
    styles_->setVisible(!styles.isEmpty());
}

QString PlayersPanel::chosen() const {
    const auto rows = list_->selectedItems();
    const QString name = rows.isEmpty() ? QString() : rows.first()->data(0, Qt::UserRole).toString();
    return name == state_.you ? QString() : name;
}

void PlayersPanel::send() {
    // The server refuses what is too long in bytes by cutting it, so say it here first.
    const QByteArray text = line_->text().trimmed().toUtf8();
    if (text.isEmpty() || !state_.connected) return;
    if (text.size() > static_cast<qsizetype>(chat::MAX_BYTES)) { status_->setText("This message is too long. Send it in parts."); return; }
    say(QString::fromUtf8(text), to_->currentIndex() == 1);
    line_->clear();
}

void PlayersPanel::show(const State& state) {
    const QString selected = chosen();
    state_ = state;
    list_->clear();
    for (const auto& player : state.players) {
        QStringList notes;
        if (player.host) notes << "host";
        if (state.lobby && !player.host) notes << (player.ready ? "ready" : "not ready");
        auto* row = new QTreeWidgetItem(list_, {player.name + (player.name == state.you ? " (you)" : ""), player.side, notes.join(", ")});
        row->setData(0, Qt::UserRole, player.name);
        row->setForeground(1, player.side == "BLUE" ? theme::current().listFriendly : player.side == "RED" ? theme::current().listHostile : theme::current().listNeutral);
        if (player.name == selected) row->setSelected(true);
        if (player.name == state.you) ready_->setChecked(player.ready);
    }
    for (int i = 0; i < 2; ++i) list_->resizeColumnToContents(i);
    status_->setText(!state.connected ? "Not connected"
        : state.lobby ? state.host ? "Time stands still until you start the game." : "Time stands still until the host starts the game."
        : !state.paused.isEmpty() ? state.paused + " has paused the game." : "The game is running.");
    addresses_->setText("Others join at:\n" + state.addresses.join("\n"));
    addresses_->setVisible(!state.addresses.isEmpty());
    ready_->setVisible(state.lobby && !state.host);
    start_->setVisible(state.lobby && state.host);
    pause_->setVisible(state.connected && !state.lobby && (!state.turns || !state.paused.isEmpty()));
    pause_->setText(state.paused.isEmpty() ? "Pause" : "Go On");
    scenario_->setVisible(state.host);
    remove_->setVisible(state.host && state.players.size() > 1);
    remove_->setEnabled(!chosen().isEmpty());
    line_->setEnabled(state.connected);
}

void PlayersPanel::add(const chat::Line& line) {
    history_->appendPlainText(QDateTime::currentDateTime().toString("HH:mm") + (line.to_all ? "  [all] " : "  ") +
        QString::fromStdString(line.from) + ": " + QString::fromStdString(line.text));
}

void PlayersPanel::clearChat() { history_->clear(); }
void PlayersPanel::write() { line_->setFocus(); }

TakeoverRequest::TakeoverRequest(QWidget* map, std::function<void(uint32_t, bool)> answer) : QFrame(map), answer_(std::move(answer)) {
    setObjectName("TakeoverRequest");
    setAttribute(Qt::WA_StyledBackground);
    auto* column = new QVBoxLayout(this);
    column->setContentsMargins(16, 12, 16, 12);
    text_ = new QLabel(this);
    text_->setTextFormat(Qt::RichText);
    text_->setWordWrap(true);
    column->addWidget(text_);
    auto* row = new QHBoxLayout;
    yes_ = new QPushButton("Hand Over", this);
    no_ = new QPushButton("Keep", this);
    row->addStretch(1);
    for (auto* button : {yes_, no_}) {
        button->setFocusPolicy(Qt::NoFocus);
        row->addWidget(button);
    }
    column->addLayout(row);
    connect(yes_, &QPushButton::clicked, this, [this] { reply(true); });
    connect(no_, &QPushButton::clicked, this, [this] { reply(false); });
    clock_.setInterval(200);
    connect(&clock_, &QTimer::timeout, this, &TakeoverRequest::refresh);
    map->installEventFilter(this);
    refreshTheme();
    hide();
}

void TakeoverRequest::refreshTheme() {
    setStyleSheet(theme::styled("#TakeoverRequest { background: @window; border: 2px solid @accent; border-radius: 4px; }"
        "QLabel { color: @text; }"
        "QPushButton { background: @raised; color: @text; border: 1px solid @border; padding: 5px 16px; }"
        "QPushButton:hover { border-color: @accent; }"));
}

void TakeoverRequest::show(const std::vector<Ask>& asks) {
    const uint32_t before = open_.empty() ? 0 : open_.front().ask.id;
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    open_.clear();
    for (const auto& ask : asks) open_.push_back({ask, now + static_cast<qint64>(ask.left * 1000.0)});
    if (!open_.empty() && open_.front().ask.id != before) QApplication::beep();
    refresh();
}

// The server decides when the time is up. This only counts along.
void TakeoverRequest::refresh() {
    if (open_.empty()) { clock_.stop(); hide(); return; }
    const auto& [ask, until] = open_.front();
    const auto left = std::max<qint64>(0, (until - QDateTime::currentMSecsSinceEpoch() + 999) / 1000);
    text_->setText(QString("<b>%1</b> asks for command of <b>%2</b>.<br>Without an answer, %1 gets command in %3 s.")
        .arg(ask.from.toHtmlEscaped(), ask.units.toHtmlEscaped()).arg(left));
    clock_.start();
    place();
    QFrame::show();
    raise();
}

void TakeoverRequest::place() {
    const int width = std::min(440, std::max(260, parentWidget()->width() - 40));
    const int height = layout()->hasHeightForWidth() ? layout()->totalHeightForWidth(width) + 8 : sizeHint().height();
    setGeometry((parentWidget()->width() - width) / 2, std::max(10, parentWidget()->height() / 3 - height / 2), width, height);
}

void TakeoverRequest::reply(bool yes) {
    if (open_.empty()) return;
    const uint32_t id = open_.front().ask.id;
    open_.pop_front();
    answer_(id, yes);
    refresh();
}

bool TakeoverRequest::eventFilter(QObject* watched, QEvent* event) {
    if (watched == parentWidget() && event->type() == QEvent::Resize && isVisible()) place();
    return QFrame::eventFilter(watched, event);
}
