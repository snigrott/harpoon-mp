#include "saved_games.hpp" // Before Qt.
#include "scenario_document.hpp"
#include "scenario_hunt.hpp"
#include "StyleChoice.hpp"
#include "game_strategy.hpp"
#include "ClientSettings.hpp"
#include "start_game.hpp"
#include "StartWindow.hpp"
#include "ServerManager.hpp"
#include "player_name.hpp"
#include "MainWindow.hpp"
#include "PlayView.hpp"
#include "ScenarioEditor.hpp"
#include "DatabaseEditor.hpp"
#include "ScenarioList.hpp"
#include "Theme.hpp"
#include "harpoon_version.hpp"

#include <QApplication>
#include <QButtonGroup>
#include <QCheckBox>
#include <QClipboard>
#include <QCloseEvent>
#include <QComboBox>
#include <QDir>
#include <QFileInfo>
#include <QFormLayout>
#include <QHeaderView>
#include <QLocale>
#include <QTreeWidget>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QShortcut>
#include <QSpinBox>
#include <QSplitter>
#include <QStackedWidget>
#include <QTextBrowser>
#include <QVBoxLayout>

namespace {
constexpr Side SIDES[] = {Side::Blue, Side::Red, Side::Neutral};
constexpr int AnswerMs = 10000;

QString html(const std::string& text) { return QString::fromStdString(text).toHtmlEscaped().replace("\n", "<br>"); }
QColor colorOf(Side side) {
    const Theme& t = theme::current();
    return side == Side::Blue ? t.listFriendly : side == Side::Red ? t.listHostile : t.listNeutral;
}
Side readSide(const QString& text) {
    Side side = Side::Blue;
    parse_player_side(text.toStdString(), side);
    return side;
}
}

StartWindow::StartWindow(std::filesystem::path root, QWidget* parent) : QWidget(parent), root_(std::move(root)) {
    setWindowTitle("Harpoon MP");
    setObjectName("StartWindow");
    resize(1080, 760);
    setStyleSheet(theme::styled(
        "#StartBanner { background: @title; border-bottom: 1px solid @border; }"
        "#StartName { font-size: 24px; font-weight: bold; letter-spacing: 3px; }"
        "#StartVersion, #StartNote { color: @quiet; }"
        "#StartHeading { font-size: 15px; font-weight: bold; }"
        "#StartNav { background: @field; border-right: 1px solid @border; }"
        "#StartNav QPushButton { background: transparent; color: @text; border: 0; border-left: 4px solid transparent; padding: 12px 14px; text-align: left; font-size: 14px; }"
        "#StartNav QPushButton:hover:enabled { background: @raised; }"
        "#StartNav QPushButton:checked { border-left-color: @accent; background: @window; font-weight: bold; }"
        "#StartNav QPushButton:disabled { color: @disabled; }"
        "#StartGo { background: @accent; color: @accentText; border: 1px solid @border; border-radius: 3px; padding: 8px 26px; font-weight: bold; }"
        "#StartGo:disabled { background: @window; color: @disabled; }"
        "#StartStatus { color: @warning; }"
        "#StartStatus[busy=\"true\"] { color: @text; }"));

    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);
    auto* banner = new QWidget(this);
    banner->setObjectName("StartBanner");
    banner->setAttribute(Qt::WA_StyledBackground);
    auto* bannerRow = new QHBoxLayout(banner);
    bannerRow->setContentsMargins(18, 12, 18, 12);
    auto* name = new QLabel("HARPOON MP", banner);
    name->setObjectName("StartName");
    auto* version = new QLabel(QStringLiteral("Version ") + QStringLiteral(HARPOON_MP_VERSION), banner);
    version->setObjectName("StartVersion");
    bannerRow->addWidget(name);
    bannerRow->addStretch(1);
    bannerRow->addWidget(version);
    outer->addWidget(banner);

    auto* body = new QHBoxLayout;
    body->setSpacing(0);
    outer->addLayout(body, 1);
    auto* nav = new QWidget(this);
    nav->setObjectName("StartNav");
    nav->setAttribute(Qt::WA_StyledBackground);
    nav->setFixedWidth(180);
    auto* navColumn = new QVBoxLayout(nav);
    navColumn->setContentsMargins(0, 10, 0, 10);
    navColumn->setSpacing(2);
    auto* group = new QButtonGroup(this);
    for (const int page : {NewGame, Saved, Join}) {
        auto* button = pageButtons_[page] = new QPushButton(page == NewGame ? "New Game" : page == Saved ? "Saved Games" : "Join a Game", nav);
        button->setCheckable(true);
        group->addButton(button);
        navColumn->addWidget(button);
        connect(button, &QPushButton::clicked, this, [this, page] { showPage(page); });
    }
    auto* editor = new QPushButton("Scenario Editor", nav);
    editor->setEnabled(!root_.empty());
    navColumn->addWidget(editor);
    auto* data = new QPushButton("Database Editor", nav);
    data->setEnabled(!root_.empty());
    navColumn->addWidget(data);
    connect(data, &QPushButton::clicked, this, [this] {
        try {
            if (!database_) {
                database_ = new DatabaseEditor(root_, this);
                connect(database_, &DatabaseEditor::saved, this, [this] { if (editor_) editor_->readPlatforms(); });
            }
            database_->bringUp();
        } catch (const std::exception& problem) { QMessageBox::warning(this, "Database Editor", QString::fromUtf8(problem.what())); }
    });
    auto* manager = new QPushButton("Server Manager", nav);
    manager->setEnabled(!root_.empty());
    navColumn->addWidget(manager);
    connect(manager, &QPushButton::clicked, this, [this] {
        auto* window = dynamic_cast<ServerManager*>(findChild<QDialog*>("ServerManager", Qt::FindDirectChildrenOnly));
        if (!window) { window = new ServerManager(root_, this); window->setAttribute(Qt::WA_DeleteOnClose); }
        window->show(); window->raise(); window->activateWindow();
    });
    navColumn->addStretch(1);
    auto* controlsRow = new QWidget(nav);
    auto* controlsColumn = new QVBoxLayout(controlsRow);
    controlsColumn->setContentsMargins(14, 0, 14, 8);
    auto* controlsName = new QLabel("Controls in the game", controlsRow);
    controlsName->setObjectName("StartNote");
    controls_ = new QComboBox(controlsRow);
    controls_->addItems({"Simple", "Advanced"});
    controls_->setToolTip("Simple shows the usual orders only. Advanced shows everything, with the editors.\n"
        "The rules are the same, and you can change it at any time. Tutorials always start with Simple.");
    controlsColumn->addWidget(controlsName);
    controlsColumn->addWidget(controls_);
    navColumn->addWidget(controlsRow);
    advancedOnly_.insert(advancedOnly_.end(), {editor, data});
    connect(controls_, &QComboBox::activated, this, [this](int index) {
        ClientSettings settings;
        play_view::store(settings, index == 0);
        setSimple(index == 0);
    });
    auto* quit = new QPushButton("Quit", nav);
    navColumn->addWidget(quit);
    connect(editor, &QPushButton::clicked, this, [this] { openEditor(QString()); });
    connect(quit, &QPushButton::clicked, this, &QWidget::close);
    connect(new QShortcut(QKeySequence::Quit, this), &QShortcut::activated, this, &QWidget::close);
    body->addWidget(nav);

    auto* right = new QVBoxLayout;
    right->setContentsMargins(14, 12, 14, 12);
    body->addLayout(right, 1);
    pages_ = new QStackedWidget(this);
    pages_->addWidget(buildNewGame());
    pages_->addWidget(buildSaved());
    pages_->addWidget(buildJoin());
    pageButtons_[Saved]->setEnabled(!root_.empty());
    right->addWidget(pages_, 1);
    auto* last = new QHBoxLayout;
    status_ = new QLabel(this);
    status_->setObjectName("StartStatus");
    status_->setWordWrap(true);
    status_->setTextFormat(Qt::PlainText);
    last->addWidget(status_, 1);
    cancel_ = new QPushButton("Cancel", this);
    cancel_->hide();
    start_ = new QPushButton("Start Game", this);
    resume_ = new QPushButton("Resume Game", this);
    connect(resume_, &QPushButton::clicked, this, &StartWindow::resumeGame);
    join_ = new QPushButton("Join Game", this);
    for (auto* button : {start_, resume_, join_}) button->setObjectName("StartGo");
    for (auto* button : {cancel_, start_, resume_, join_}) last->addWidget(button);
    right->addLayout(last);
    connect(start_, &QPushButton::clicked, this, &StartWindow::startGame);
    connect(join_, &QPushButton::clicked, this, &StartWindow::joinGame);
    connect(cancel_, &QPushButton::clicked, this, [this] { giveUp({}); });

    enet_initialize(); // Windows gives no addresses without it.
    connect(&finding_, &QTimer::timeout, this, [this] {
        if (!finder_.arrived()) return;
        finding_.stop();
        local_ = finder_.local();
        showOwnAddress();
    });
    answer_.setSingleShot(true);
    connect(&answer_, &QTimer::timeout, this, [this] {
        giveUp(tried_.isEmpty() ? "The server on this computer was started but does not answer. A firewall or security program may be blocking it."
            : QString::fromStdString(start_game::no_answer(tried_.toStdString(), NetworkSettings::split(tried_.toStdString(), network_settings().port).port)));
    });
    connect(&server_, &LocalServer::ready, this, [this] {
        connectGame(side_, localEndpoint_);
    });
    connect(&server_, &LocalServer::failed, this, &StartWindow::giveUp);
    connect(&server_, &LocalServer::progress, this, [this](const QString& to) { if (busy_) status_->setText("Playing the saved game again: " + to + " so far…"); });
    connect(&server_, &LocalServer::ended, this, [this] {
        if (busy_) return giveUp("The server stopped before the game could begin.");
        QMessageBox::warning(game_.get(), "Harpoon MP", "The server of this game has stopped, so the game is over.\n\n"
            "If it crashed, details are in " + QDir::toNativeSeparators(QDir::current().filePath("logs/harpoon-crash.log")));
    });

    std::string problem;
    const NetworkSettings network = network_settings(&problem); // First: it moves older settings.
    const ClientSettings settings;
    wantedSide_ = readSide(settings.value("start/side", "BLUE").toString());
    computer_->setChecked(settings.value("start/computer", true).toBool());
    // A new window defaults to private play; host preferences do not edit
    // network.json, which is also the administrator's dedicated settings.
    others_->setChecked(settings.value("start/hostOthers", false).toBool());
    lobby_->setChecked(settings.value("start/hostLobby", network.wait_in_lobby).toBool());
    computer_->setEnabled(others_->isChecked());
    if (!others_->isChecked()) computer_->setChecked(true);
    lobby_->setEnabled(others_->isChecked());
    debug_->setChecked(settings.value("start/debug", false).toBool());
    turns_->setChecked(settings.value("start/turns", false).toBool());
    for (const auto& [box, key, usual] : {std::tuple{turnLength_, "start/turnLength", 30}, {turnDeadline_, "start/turnDeadline", 5}, {turnMissed_, "start/turnMissed", 0}}) {
        const int found = box->findData(settings.value(key, usual).toInt());
        box->setCurrentIndex(found >= 0 ? found : box->findData(usual));
    }
    name_->setText(QString::fromStdString(network.player_name));
    setAddress(QString::fromStdString(network.join_address));
    joinSide_->setCurrentText(settings.value("start/joinSide", "RED").toString());
    restoreGeometry(settings.value("start/geometry").toByteArray());
    readScenarios(settings.value("start/scenario", "tutorial_1_ships.json").toString());
    showPage(settings.value("start/onPage", "new").toString() == "join" ? Join : NewGame);
    setSimple(play_view::simple(settings));
    if (!problem.empty()) status_->setText(QString::fromStdString(problem));
    if (root_.empty())
        giveUp("The game's files (scenarios, database and maps) were not found. Start the game from its own folder. You can still join a game on another computer.");
}

StartWindow::~StartWindow() {
    game_.reset(); // Leaves the game before the server stops.
    server_.stop();
    enet_deinitialize();
}

QWidget* StartWindow::buildNewGame() {
    auto* page = new QWidget(this);
    auto* column = new QVBoxLayout(page);
    column->setContentsMargins(0, 0, 0, 8);
    auto* split = new QSplitter(page);
    column->addWidget(split, 1);

    auto* left = new QWidget(split);
    auto* leftColumn = new QVBoxLayout(left);
    leftColumn->setContentsMargins(0, 0, 6, 0);
    search_ = new QLineEdit(left);
    search_->setPlaceholderText("Search scenarios");
    search_->setClearButtonEnabled(true);
    leftColumn->addWidget(search_);
    list_ = new ScenarioList(left);
    list_->setTextElideMode(Qt::ElideRight);
    list_->setStyleSheet("QTreeView::item { padding: 3px 0; }");
    leftColumn->addWidget(list_, 1);
    auto* editRow = new QHBoxLayout;
    auto* fresh = new QPushButton("New…", left);
    fresh->setEnabled(!root_.empty());
    edit_ = new QPushButton("Edit…", left);
    editRow->addWidget(fresh);
    editRow->addWidget(edit_);
    auto* hunt = new QPushButton("Random Hunt", left);
    hunt->setToolTip("Makes a new scenario: BLUE looks for a RED warship near a shipping lane, which may hide among the merchants.\nIt is kept under My scenarios until the next one is made.");
    hunt->setEnabled(!root_.empty());
    auto* hunts = new QMenu(hunt);
    for (const auto& [text, task] : {std::pair{"Any task", scenario_hunt::Task::Any}, {"RED escorts a convoy", scenario_hunt::Task::Convoy}, {"RED runs a ferry", scenario_hunt::Task::Ferry}, {"RED patrols", scenario_hunt::Task::Patrol}})
        connect(hunts->addAction(text), &QAction::triggered, this, [this, task = static_cast<int>(task)] { makeHunt(task); });
    hunt->setMenu(hunts);
    editRow->addWidget(hunt);
    editRow->addStretch(1);
    leftColumn->addLayout(editRow);
    advancedOnly_.insert(advancedOnly_.end(), {fresh, edit_});

    auto* right = new QWidget(split);
    auto* rightColumn = new QVBoxLayout(right);
    rightColumn->setContentsMargins(6, 0, 0, 0);
    about_ = new QTextBrowser(right);
    rightColumn->addWidget(about_, 3);
    auto* sideRow = new QHBoxLayout;
    auto* heading = new QLabel("Choose your side", right);
    heading->setObjectName("StartHeading");
    sideRow->addWidget(heading);
    sideRow->addStretch(1);
    sideRow->addWidget(new QLabel("Your name", right));
    name_ = new QLineEdit(right);
    sideRow->addWidget(name_);
    rightColumn->addLayout(sideRow);
    auto* row = new QHBoxLayout;
    auto* group = new QButtonGroup(this);
    for (int i = 0; i < 3; ++i) {
        auto* button = sides_[i] = new QPushButton(right);
        button->setCheckable(true);
        button->setMinimumHeight(76); // Room for three lines.
        button->setSizePolicy(QSizePolicy::Minimum, QSizePolicy::Fixed);
        button->setStyleSheet(theme::styled(QString(
            "QPushButton { background: @field; color: @text; border: 1px solid @border; border-left: 6px solid %1; border-radius: 2px; padding: 6px 10px; text-align: left; }"
            "QPushButton:hover:enabled { border-color: @accent; border-left-color: %1; }"
            "QPushButton:checked { background: @selection; color: white; }"
            "QPushButton:disabled { color: @disabled; border-left-color: @disabled; }").arg(colorOf(SIDES[i]).name())));
        group->addButton(button);
        row->addWidget(button, 1);
        connect(button, &QPushButton::clicked, this, [this, i] { wantedSide_ = SIDES[i]; chooseSide(SIDES[i]); });
    }
    rightColumn->addLayout(row);
    auto* styleRow = new QHBoxLayout;
    styleRow->addWidget(new QLabel("Play style:", right));
    for (int i = 0; i < 2; ++i) {
        styles_[i] = new QComboBox(right);
        styles_[i]->setAccessibleName(i ? "Play style of RED" : "Play style of BLUE");
        styleRow->addSpacing(8);
        styleRow->addWidget(new QLabel(i ? "RED" : "BLUE", right));
        styleRow->addWidget(styles_[i]);
    }
    styleRow->addSpacing(16);
    styleRow->addWidget(new QLabel("Time limit", right));
    limit_ = new QComboBox(right);
    for (const auto& [text, minutes] : {std::pair{"As in the scenario", 0}, {"30 minutes", 30}, {"1 hour", 60}, {"2 hours", 120}, {"4 hours", 240}, {"8 hours", 480}, {"1 day", 1440}}) limit_->addItem(text, minutes);
    limit_->setToolTip("Game time. Then the game is over, and the side that has destroyed more wins.");
    styleRow->addWidget(limit_);
    styleRow->addStretch(1);
    rightColumn->addLayout(styleRow);
    briefingTitle_ = new QLabel(right);
    briefingTitle_->setObjectName("StartHeading");
    rightColumn->addWidget(briefingTitle_);
    briefing_ = new QTextBrowser(right);
    rightColumn->addWidget(briefing_, 2);
    computer_ = new QCheckBox(right);
    computer_->setToolTip("It takes over 20 seconds after the start, and hands over as soon as a player joins.");
    others_ = new QCheckBox("Players on other computers can join", right);
    others_->setToolTip(QString("Opens UDP port %1 of this computer. Anyone who can reach it can join any side, so switch this off on a network you do not trust.\n"
        "The port and more are in player/network.json.").arg(network_settings().port));
    lobby_ = new QCheckBox("Wait in the lobby until I start the game", right);
    lobby_->setToolTip("Time stands still while the players join and choose their sides. You start the game in the Players panel.");
    connect(others_, &QCheckBox::toggled, lobby_, &QWidget::setEnabled);
    connect(others_, &QCheckBox::toggled, this, [this](bool host) {
        computer_->setEnabled(host);
        if (!host) computer_->setChecked(true);
    });
    debug_ = new QCheckBox("Allow God Mode, a test view that shows everything (Ctrl+Shift+G)", right);
    ownHere_ = new QLabel(right);
    ownHere_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    ownHere_->setToolTip("The address of this computer in your own network, and the port. Tell it the other players.\nPlayers on the internet need the public address, which the Players panel shows during the game.");
    copyHere_ = new QPushButton("Copy", right);
    connect(copyHere_, &QPushButton::clicked, this, [this] { QApplication::clipboard()->setText(ownAddress_); });
    connect(others_, &QCheckBox::toggled, this, &StartWindow::showOwnAddress);
    auto* othersRow = new QHBoxLayout;
    othersRow->addWidget(others_);
    othersRow->addWidget(ownHere_);
    othersRow->addWidget(copyHere_);
    othersRow->addStretch(1);
    rightColumn->addWidget(computer_);
    rightColumn->addLayout(othersRow);
    for (auto* box : {lobby_, debug_}) rightColumn->addWidget(box);
    advancedOnly_.push_back(debug_);
    // GR-065. The item data is minutes, or the policy.
    turns_ = new QCheckBox("Play in turns of", right);
    turns_->setToolTip("Time stands still while the players plan. Then it runs for a while with their orders, and stops sooner if something happens.");
    const auto choices = [right](std::initializer_list<std::pair<const char*, int>> items, const char* tip) {
        auto* box = new QComboBox(right);
        for (const auto& [text, value] : items) box->addItem(text, value);
        box->setToolTip(tip);
        return box;
    };
    turnLength_ = choices({{"3 minutes", 3}, {"10 minutes", 10}, {"30 minutes", 30}, {"1 hour", 60}, {"3 hours", 180}}, "Game time");
    turnDeadline_ = choices({{"no time limit to plan", 0}, {"2 minutes to plan", 2}, {"5 minutes to plan", 5}, {"15 minutes to plan", 15},
        {"1 hour to plan", 60}, {"1 day to plan", 1440}, {"3 days to plan", 4320}}, "Real time");
    turnMissed_ = choices({{"then units carry on with standing orders", 0}, {"then the game waits", 1}, {"then the computer takes over", 2}},
        "What happens to a side that is not ready in time. The computer takes over only while its player is away.");
    auto* turnRow = new QHBoxLayout;
    for (QWidget* part : std::initializer_list<QWidget*>{turns_, turnLength_, turnDeadline_, turnMissed_}) turnRow->addWidget(part);
    turnRow->addStretch(1);
    rightColumn->addLayout(turnRow);
    const auto allow = [this] {
        turnLength_->setEnabled(turns_->isChecked());
        turnDeadline_->setEnabled(turns_->isChecked());
        turnMissed_->setEnabled(turns_->isChecked() && turnDeadline_->currentData().toInt() > 0);
    };
    connect(turns_, &QCheckBox::toggled, this, allow);
    connect(turnDeadline_, &QComboBox::currentIndexChanged, this, allow);
    allow();

    split->addWidget(left);
    split->addWidget(right);
    split->setStretchFactor(1, 1);
    split->setSizes({280, 600});
    split->setChildrenCollapsible(false);

    connect(search_, &QLineEdit::textChanged, this, [this](const QString& text) { list_->fill(scenarios_, list_->chosen(), text); });
    connect(list_, &QTreeWidget::currentItemChanged, this, [this] { showScenario(); });
    connect(list_, &QTreeWidget::itemDoubleClicked, this, [this] { if (start_->isEnabled()) startGame(); });
    connect(fresh, &QPushButton::clicked, this, [this] { openEditor("new"); });
    connect(edit_, &QPushButton::clicked, this, [this] { openEditor(list_->chosen()); });
    return page;
}

QWidget* StartWindow::buildSaved() {
    auto* page = new QWidget(this);
    auto* column = new QVBoxLayout(page);
    column->setContentsMargins(4, 0, 4, 8);
    auto* heading = new QLabel("Go on with a saved game", page);
    heading->setObjectName("StartHeading");
    column->addWidget(heading);
    auto* note = new QLabel("Every game that ran on this computer is saved by itself. It goes on where it stopped. A long game takes a while, since all of it is played again.", page);
    note->setObjectName("StartNote");
    note->setWordWrap(true);
    column->addWidget(note);
    savedList_ = new QTreeWidget(page);
    savedList_->setHeaderLabels({"Game", "Game time", "Last played", "Can go on"});
    savedList_->setRootIsDecorated(false);
    savedList_->setAllColumnsShowFocus(true);
    savedList_->header()->setStretchLastSection(false);
    savedList_->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    for (int i = 1; i < 4; ++i) savedList_->header()->setSectionResizeMode(i, QHeaderView::ResizeToContents);
    column->addWidget(savedList_, 3);
    savedAbout_ = new QTextBrowser(page);
    column->addWidget(savedAbout_, 1);
    auto* row = new QHBoxLayout;
    row->addWidget(new QLabel("Your side", page));
    savedSide_ = new QComboBox(page);
    for (const Side side : SIDES) savedSide_->addItem(player_side_name(side));
    row->addWidget(savedSide_);
    row->addSpacing(12);
    savedOthers_ = new QCheckBox("Players on other computers can join", page);
    row->addWidget(savedOthers_);
    row->addStretch(1);
    deleteSaved_ = new QPushButton("Delete…", page);
    row->addWidget(deleteSaved_);
    column->addLayout(row);
    connect(savedOthers_, &QCheckBox::toggled, others_, &QCheckBox::setChecked); // One setting for both pages.
    connect(savedList_, &QTreeWidget::currentItemChanged, this, [this] { showSaved(); });
    connect(savedList_, &QTreeWidget::itemDoubleClicked, this, [this] { if (resume_->isEnabled()) resumeGame(); });
    connect(deleteSaved_, &QPushButton::clicked, this, &StartWindow::deleteSaved);
    return page;
}

const saved_games::Game* StartWindow::saved() const {
    const auto* item = savedList_ ? savedList_->currentItem() : nullptr;
    const int row = item ? item->data(0, Qt::UserRole).toInt() : -1;
    return row >= 0 && row < static_cast<int>(games_.size()) ? &games_[static_cast<size_t>(row)] : nullptr;
}

void StartWindow::readSaved() {
    QApplication::setOverrideCursor(Qt::WaitCursor);
    savedList_->clear();
    games_ = saved_games::list(root_);
    for (size_t i = 0; i < games_.size(); ++i) {
        const auto& game = games_[i];
        const auto when = QFileInfo(QString::fromStdU16String(game.path.u16string())).lastModified();
        auto* item = new QTreeWidgetItem(savedList_, {QString::fromStdString(game.title), QString::fromStdString(saved_games::duration(game.game_sec)),
            QLocale().toString(when, QLocale::ShortFormat), game.problem.empty() ? "Yes" : "No"});
        item->setData(0, Qt::UserRole, static_cast<int>(i));
        if (!game.problem.empty()) for (int c = 0; c < 4; ++c) item->setForeground(c, palette().color(QPalette::Disabled, QPalette::Text));
    }
    for (size_t i = 0; i < games_.size() && !savedList_->currentItem(); ++i) if (games_[i].problem.empty()) savedList_->setCurrentItem(savedList_->topLevelItem(static_cast<int>(i)));
    QApplication::restoreOverrideCursor();
    showSaved();
}

void StartWindow::showSaved() {
    const auto* game = saved();
    resume_->setEnabled(!busy_ && game && game->problem.empty());
    deleteSaved_->setEnabled(game != nullptr);
    if (!busy_) status_->clear();
    if (!game) return savedAbout_->setHtml(games_.empty() ? "<p>There are no saved games yet.</p>" : "");
    if (game->side) savedSide_->setCurrentText(player_side_name(*game->side));
    savedAbout_->setHtml("<h3>" + html(game->title) + "</h3>" + (game->problem.empty() ? QString{} : "<p><b>It cannot go on:</b> " + html(game->problem) + ".</p>") +
        (game->turns ? "<p>A game in turns.</p>" : "") + "<p>" + html(game->description) + "</p>");
}

void StartWindow::resumeGame() {
    const auto* game = saved();
    if (busy_ || !game || !game->problem.empty()) return;
    if (editor_ && editor_->isVisible() && !editor_->close()) return;
    if (database_ && database_->isVisible() && !database_->close()) return;
    side_ = readSide(savedSide_->currentText());
    QStringList arguments;
    std::string problem;
    const auto network = network_settings(&problem);
    if (!problem.empty()) return giveUp(QString::fromStdString(problem));
    localEndpoint_ = QString::fromStdString(start_game::local_endpoint(network,savedOthers_->isChecked()));
    for (const auto& argument : start_game::resume_arguments(game->path, savedOthers_->isChecked(), debug_->isChecked() && !debug_->isHidden(), root_,network)) arguments << QString::fromStdString(argument);
    save();
    tried_.clear();
    setBusy("Starting the saved game…");
    server_.start(LocalServer::program(), arguments, start_game::RESUMED);
}

void StartWindow::deleteSaved() {
    const auto* game = saved();
    if (!game || QMessageBox::question(this, "Delete Saved Game", QString("Delete \"%1\", %2 of game time? This cannot be undone.").arg(QString::fromStdString(game->title), QString::fromStdString(saved_games::duration(game->game_sec))),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) return;
    std::error_code error;
    if (!std::filesystem::remove(game->path, error)) QMessageBox::warning(this, "Delete Saved Game", "The file could not be deleted. A game may still be using it.");
    readSaved();
}

QWidget* StartWindow::buildJoin() {
    auto* page = new QWidget(this);
    auto* column = new QVBoxLayout(page);
    column->setContentsMargins(4, 0, 4, 8);
    auto* heading = new QLabel("Join a game on another computer", page);
    heading->setObjectName("StartHeading");
    column->addWidget(heading);
    auto* note = new QLabel("Enter the IP address or the name (such as game.example.org) of the server, or of the computer of the player who started the game with \"Players on other computers can join\". "
        "Both computers need the same version of the game.", page);
    note->setObjectName("StartNote");
    note->setWordWrap(true);
    column->addWidget(note);
    column->addSpacing(8);
    auto* form = new QFormLayout;
    form->setFieldGrowthPolicy(QFormLayout::FieldsStayAtSizeHint);
    form->setFormAlignment(Qt::AlignLeft | Qt::AlignTop);
    form->setLabelAlignment(Qt::AlignLeft);
    host_ = new QLineEdit(page);
    host_->setPlaceholderText("For example 192.168.1.20, or game.example.org");
    host_->setMinimumWidth(280);
    port_ = new QSpinBox(page);
    port_->setRange(1, 65535);
    port_->setGroupSeparatorShown(false);
    port_->setValue(network_settings().port);
    port_->setToolTip("The UDP port of the server. Leave it as it is unless the other player tells you another.");
    joinSide_ = new QComboBox(page);
    for (const Side side : SIDES) joinSide_->addItem(player_side_name(side));
    joinName_ = new QLineEdit(page);
    joinName_->setMinimumWidth(280);
    for (auto [field, other] : {std::pair{name_, joinName_}, {joinName_, name_}}) {
        field->setPlaceholderText("What other players see");
        field->setMaxLength(static_cast<int>(player_name::MAX_BYTES));
        field->setMinimumWidth(200);
        connect(field, &QLineEdit::textEdited, this, [this] { nameEdited_ = true; });
        connect(field, &QLineEdit::textChanged, other, [other = other](const QString& text) { if (other->text() != text) other->setText(text); });
    }
    form->addRow("Your name", joinName_);
    form->addRow("Server address", host_);
    form->addRow("Port", port_);
    form->addRow("Side", joinSide_);
    auto* own = new QWidget(page);
    auto* ownRow = new QHBoxLayout(own);
    ownRow->setContentsMargins(0, 0, 0, 0);
    ownJoin_ = new QLabel(own);
    ownJoin_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    useOwn_ = new QPushButton("Use", own);
    useOwn_->setToolTip("For a game that runs on this computer.");
    copyJoin_ = new QPushButton("Copy", own);
    copyJoin_->setToolTip("To send it to the players who want to join a game on this computer.");
    connect(useOwn_, &QPushButton::clicked, this, [this] { joinEdited_ = true; setAddress(ownAddress_); });
    connect(copyJoin_, &QPushButton::clicked, this, [this] { QApplication::clipboard()->setText(ownAddress_); });
    for (QWidget* part : std::initializer_list<QWidget*>{ownJoin_, useOwn_, copyJoin_}) ownRow->addWidget(part);
    form->addRow("This computer", own);
    column->addLayout(form);
    column->addStretch(1);
    connect(host_, &QLineEdit::textChanged, this, [this](const QString& text) { join_->setEnabled(!busy_ && !text.trimmed().isEmpty()); });
    connect(host_, &QLineEdit::textEdited, this, [this] { joinEdited_ = true; });
    connect(port_, &QSpinBox::valueChanged, this, [this] { if (port_->hasFocus()) joinEdited_ = true; });
    connect(host_, &QLineEdit::editingFinished, this, [this] { setAddress(host_->text()); });
    connect(host_, &QLineEdit::returnPressed, this, [this] { if (join_->isEnabled()) joinGame(); });
    return page;
}

// GR-101: so that nobody has to look for the address of his own computer.
void StartWindow::findOwnAddress() {
    finder_.start({}, {}); // Asks nobody on the internet.
    finding_.start(50);
}

void StartWindow::showOwnAddress() {
    const auto network = network_settings();
    const bool one = network.listen_on != "0.0.0.0"; // The server hears only that address.
    const QString found = QString::fromStdString(one ? network.listen_on : local_);
    const bool prefilled = host_->text().isEmpty() || host_->text() == ownName_;
    ownName_ = found;
    ownAddress_ = found.isEmpty() ? QString{} : found + ":" + QString::number(network.port);
    const bool known = !found.isEmpty();
    ownHere_->setText(known ? "at " + ownAddress_ : QStringLiteral("(this computer is in no network)"));
    ownHere_->setVisible(others_->isChecked());
    copyHere_->setVisible(others_->isChecked() && known);
    ownJoin_->setText(known ? ownAddress_ : QStringLiteral("In no network"));
    for (auto* button : {useOwn_, copyJoin_}) button->setVisible(known);
    if (prefilled && known) setAddress(ownAddress_); // Nothing else was entered: probably a quick game at home.
}

// "example.org:28151" goes into both fields. What is no address stays as it is, for joinGame to refuse.
void StartWindow::setAddress(const QString& text) {
    const auto address = NetworkSettings::split(text.toStdString(), static_cast<uint16_t>(port_->value()));
    if (address.host.empty()) return host_->setText(text.trimmed());
    host_->setText(QString::fromStdString(address.host));
    port_->setValue(address.port);
}

QString StartWindow::address() const {
    const QString host = host_->text().trimmed();
    return host.isEmpty() || host.contains(':') || port_->value() == network_settings().port ? host : host + ":" + QString::number(port_->value());
}

void StartWindow::openJoin(const QString& address) {
    if (!address.isEmpty()) { joinEdited_ = true; setAddress(address); }
    showPage(Join);
}

void StartWindow::showPage(int page) {
    findOwnAddress(); // It changes with the network.
    pages_->setCurrentIndex(page);
    pageButtons_[page]->setChecked(true);
    status_->clear();
    start_->setVisible(page == NewGame);
    join_->setVisible(page == Join);
    resume_->setVisible(page == Saved);
    if (page == Saved) { savedOthers_->setChecked(others_->isChecked()); readSaved(); savedList_->setFocus(); return; }
    join_->setEnabled(!host_->text().trimmed().isEmpty());
    if (page == Join) host_->setFocus();
    else list_->setFocus();
}

void StartWindow::setSimple(bool simple) {
    controls_->setCurrentIndex(simple ? 0 : 1);
    for (QWidget* part : advancedOnly_) part->setVisible(!simple);
}

void StartWindow::readScenarios(const QString& wanted) {
    if (!root_.empty()) {
        scenarios_ = scenario_files::list(root_);
        try { playStyles_ = game_strategy::Catalog::load(root_).style_list(); } catch (const std::exception&) {} // The server says what is wrong with the file.
    }
    list_->fill(scenarios_, wanted, search_->text());
    showScenario();
}

// GR-097: the same as sim_server --random-hunt.
void StartWindow::makeHunt(int task) {
    QApplication::setOverrideCursor(Qt::WaitCursor);
    QString problem;
    try { scenario_hunt::write(root_, static_cast<scenario_hunt::Task>(task)); }
    catch (const std::exception& error) { problem = QString::fromUtf8(error.what()); }
    QApplication::restoreOverrideCursor();
    if (!problem.isEmpty()) return void(QMessageBox::warning(this, "Random Hunt", "No hunt could be made: " + problem));
    search_->clear();
    wantedSide_ = Side::Blue; // She hunts.
    readScenarios(QStringLiteral("user/") + scenario_hunt::FILE_NAME);
}

const nlohmann::json* StartWindow::scenario() const {
    const std::string file = list_->chosen().toStdString();
    for (const auto& s : scenarios_) if (!file.empty() && s.value("file", std::string{}) == file) return &s;
    return nullptr;
}

void StartWindow::showScenario() {
    const auto* chosen = scenario();
    if (!busy_) status_->clear();
    style_choice::fill(styles_[0], playStyles_, chosen ? *chosen : nlohmann::json(), "BLUE");
    style_choice::fill(styles_[1], playStyles_, chosen ? *chosen : nlohmann::json(), "RED");
    edit_->setEnabled(chosen != nullptr);
    for (int i = 0; i < 3; ++i) {
        sides_[i]->setEnabled(chosen && start_game::can_play(*chosen, SIDES[i]));
        QStringList lines{player_side_name(SIDES[i])};
        if (chosen) {
            const QStringList kinds = QString::fromStdString(start_game::forces(*chosen, SIDES[i])).split(", ");
            for (int kind = 0; kind < kinds.size(); kind += 2) lines << kinds.mid(kind, 2).join(", ");
            if (SIDES[i] == Side::Neutral) lines.last() += ", or watch";
        }
        while (lines.size() < 3) lines << QString();
        sides_[i]->setText(lines.join('\n'));
    }
    if (!chosen) {
        about_->clear();
        briefingTitle_->clear();
        briefing_->clear();
        start_->setEnabled(false);
        return;
    }
    const auto facts = start_game::details(root_, chosen->value("file", std::string{}), side_);
    QString text = "<h2>" + html(chosen->value("title", std::string{})) + "</h2>";
    if (chosen->contains("error"))
        text += "<p><b>This file cannot be read:</b> " + html((*chosen)["error"].get<std::string>()) + "</p>";
    text += "<table cellpadding='2'>";
    for (const auto& [label, value] : {std::pair{"Place", facts.place}, {"Start", facts.date}, {"Conditions", facts.weather}, {"File", chosen->value("file", std::string{})}})
        if (!value.empty()) text += QString("<tr><td><b>%1</b>&nbsp;&nbsp;</td><td>%2</td></tr>").arg(label, html(value));
    const std::string description = chosen->value("description", std::string{});
    about_->setHtml(text + "</table><p>" + (description.empty() ? "No description." : html(description)) + "</p>");
    chooseSide(start_game::playable_side(*chosen, wantedSide_));
}

void StartWindow::chooseSide(Side side) {
    side_ = side;
    for (int i = 0; i < 3; ++i) if (SIDES[i] == side) sides_[i]->setChecked(true);
    const auto* chosen = scenario();
    const auto facts = chosen ? start_game::details(root_, chosen->value("file", std::string{}), side) : start_game::Details{};
    briefingTitle_->setText(QString("Briefing for %1").arg(player_side_name(side)));
    briefing_->setHtml("<p>" + (facts.briefing.empty() ? "There is no briefing for this side." : html(facts.briefing)) + "</p>");
    computer_->setText(QString::fromStdString(start_game::computer_text(side)));
    start_->setEnabled(!busy_ && chosen && start_game::can_play(*chosen, side));
}

void StartWindow::openEditor(const QString& file) {
    if (!editor_) {
        editor_ = new ScenarioEditor(this);
        const int scheme = ClientSettings().value(map_scheme_key(theme::current().classic), -1).toInt();
        editor_->setMapScheme(map_scheme_choice(scheme)
            ? static_cast<MapColorScheme>(scheme) : theme::current().chart);
        connect(editor_, &ScenarioEditor::playRequested, this, [this](const QString& saved) {
            search_->clear();
            readScenarios(saved);
            showPage(NewGame);
            startGame();
        });
        connect(editor_, &ScenarioEditor::saved, this, [this](const QString& saved) { readScenarios(saved); });
    }
    if (!file.isEmpty()) editor_->openFile(file);
    editor_->setCanPlay(true);
    editor_->show();
    editor_->raise();
    editor_->activateWindow();
}

void StartWindow::startGame() {
    if (busy_ || !scenario()) return;
    if (editor_ && editor_->isVisible() && !editor_->close()) return; // Unsaved work.
    if (database_ && database_->isVisible() && !database_->close()) return;
    const start_game::Choice choice{list_->chosen().toStdString(), side_, computer_->isChecked(), others_->isChecked(), others_->isChecked() && lobby_->isChecked(),
        debug_->isChecked() && !debug_->isHidden(),
        {turns_->isChecked() ? turnLength_->currentData().toDouble() : 0.0, turnDeadline_->currentData().toDouble(),
         static_cast<DecisionWindows::Missed>(turnMissed_->currentData().toInt())},
        {styles_[0]->currentData().toString().toStdString(), styles_[1]->currentData().toString().toStdString()}, limit_->currentData().toInt()};
    QStringList arguments;
    std::string problem;
    const auto network = network_settings(&problem);
    if (!problem.empty()) return giveUp(QString::fromStdString(problem));
    localEndpoint_ = QString::fromStdString(start_game::local_endpoint(network,choice.others));
    for (const auto& argument : start_game::server_arguments(choice, root_,network)) arguments << QString::fromStdString(argument);
    if (arguments.isEmpty()) {
        readScenarios({});
        return giveUp("This scenario is not there any more. Choose another.");
    }
    save();
    tried_.clear();
    setBusy("Starting the game…");
    server_.start(LocalServer::program(), arguments);
}

void StartWindow::joinGame() {
    setAddress(host_->text());
    if (busy_ || host_->text().trimmed().isEmpty()) return;
    const auto target = NetworkSettings::split(host_->text().toStdString(),static_cast<uint16_t>(port_->value()));
    if (target.host.empty() || target.host.find(':') != std::string::npos) return giveUp("This address cannot be right. Write for example 192.168.1.20 or example.org:28150.");
    if (editor_ && editor_->isVisible() && !editor_->close()) return;
    const QString host = QString::fromStdString(target.host) + ":" + QString::number(target.port);
    joinEdited_ = true;
    save();
    tried_ = host;
    setBusy("Joining the game on " + host + "…");
    connectGame(readSide(joinSide_->currentText()), host);
}

// The game's window stays hidden until the server has let the player in.
void StartWindow::connectGame(Side side, const QString& host) {
    answer_.start(AnswerMs);
    game_ = std::make_unique<MainWindow>(side, host);
    connect(game_.get(), &MainWindow::joined, this, [this] {
        if (!busy_) return; // It joins again by itself after a lost connection.
        answer_.stop();
        game_->show();
        hide();
        setBusy({});
    }, Qt::QueuedConnection);
    connect(game_.get(), &MainWindow::joinAnother, this, &StartWindow::leaveGame, Qt::QueuedConnection);
    connect(game_.get(), &MainWindow::refused, this, [this](const QString& why) { if (busy_) giveUp(why); }, Qt::QueuedConnection);
}

// Back from a game to Join a Game.
void StartWindow::leaveGame() {
    if (!game_) return;
    QApplication::setQuitOnLastWindowClosed(false);
    if (game_->close()) { // Not if an editor has unsaved work.
        giveUp({}); // Ends the game and its server, if it was started here.
        openJoin({});
        show();
    }
    QApplication::setQuitOnLastWindowClosed(true);
}

void StartWindow::setBusy(const QString& text) {
    busy_ = !text.isEmpty();
    status_->setProperty("busy", busy_);
    status_->style()->unpolish(status_);
    status_->style()->polish(status_);
    status_->setText(text);
    pages_->setEnabled(!busy_);
    findChild<QWidget*>("StartNav")->setEnabled(!busy_);
    cancel_->setVisible(busy_);
    const auto* chosen = scenario();
    start_->setEnabled(!busy_ && chosen && start_game::can_play(*chosen, side_));
    join_->setEnabled(!busy_ && !host_->text().trimmed().isEmpty());
    resume_->setEnabled(!busy_ && saved() && saved()->problem.empty());
}

void StartWindow::giveUp(const QString& why) {
    answer_.stop();
    game_.reset();
    server_.stop();
    setBusy({});
    status_->setText(why);
}

void StartWindow::keep(const char* key, const QVariant& now, const QVariant& usual) const {
    ClientSettings settings;
    if (settings.contains(key) || now != usual) settings.setValue(key, now);
}

void StartWindow::save() {
    ClientSettings settings;
    if (!list_->chosen().isEmpty()) settings.setValue("start/scenario", list_->chosen());
    settings.setValue("start/side", player_side_name(wantedSide_));
    // Only what the player has changed: a saved setting counts more than a default, so that a new default
    // would reach nobody who has started the game before.
    keep("start/computer", computer_->isChecked(), true);
    keep("start/debug", debug_->isChecked(), false);
    keep("start/turns", turns_->isChecked(), false);
    keep("start/turnLength", turnLength_->currentData(), 30);
    keep("start/turnDeadline", turnDeadline_->currentData(), 5);
    keep("start/turnMissed", turnMissed_->currentData(), 0);
    if (!root_.empty()) {
        const NetworkSettings now = network_settings();
        nlohmann::json changes = nlohmann::json::object();
        const auto change = [&](const char* key, const auto& value, const auto& before) { if (value != before) changes[key] = value; };
        if (nameEdited_) change("player_name", player_name::tidy(name_->text().toStdString()), now.player_name);
        if (joinEdited_ && host_->text() != ownName_) change("join_address", address().toStdString(), now.join_address); // Its own is found again next time.

        if (changes.empty() || NetworkSettings::save(client_root(), changes)) { nameEdited_ = false; joinEdited_ = false; }
    }
    keep("start/hostOthers", others_->isChecked(), false);
    settings.setValue("start/hostLobby", lobby_->isChecked());
    settings.setValue("start/joinSide", joinSide_->currentText());
    settings.setValue("start/onPage", pages_->currentIndex() == Join ? "join" : "new");
    settings.setValue("start/geometry", saveGeometry());
}

void StartWindow::closeEvent(QCloseEvent* event) {
    if (editor_ && editor_->isVisible() && !editor_->close()) { event->ignore(); return; }
    if (database_ && database_->isVisible() && !database_->close()) { event->ignore(); return; }
    if (busy_) giveUp({});
    save();
    QWidget::closeEvent(event);
}
