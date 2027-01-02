#include "geo.hpp"
#include "player_folder.hpp"
#include "naming.hpp"
#include "unit_command.hpp"
#include "../../shared/game_missile_reach.hpp" // Before Qt, whose macros clash with it.
#include "ClientSettings.hpp"
#include "MainWindow.hpp"
#include "ContactPicture.hpp"
#include "RouteEditor.hpp"
#include "AirOperationsWindow.hpp"
#include "OrderListWindow.hpp"
#include "player_name.hpp"
#include "picture_socket.hpp"
#include "game_weapon_path.hpp"
#include "game_unmanned.hpp"
#include "game_low_flight.hpp"
#include "game_minesweeping.hpp"
#include "Theme.hpp"
#include "PanelSection.hpp"
#include <QRandomGenerator>
#include <QFileDialog>
#include <QFile>
#include <QProgressBar>
#include "harpoon_version.hpp"
#include "../../shared/game_vertical_motion.hpp"
#include "../../shared/game_weapon_employment.hpp"
#include "TacticalPlotWidget.hpp"
#include "ClassicView.hpp"
#include "TimeButtons.hpp"
#include "GroupOrders.hpp"
#include "Formation.hpp"
#include "FormationEditor.hpp"
#include "LaneMenu.hpp"
#include "Graticule.hpp"
#include "game_route.hpp"
#include "database_maintenance.hpp"
#include "contact_presentation.hpp"
#include "StaffMessagePanel.hpp"
#include "OrderPanels.hpp"
#include "link_presentation.hpp"
#include "OrdersWindow.hpp"
#include "ScenarioLoader.hpp"
#include "ScenarioEditor.hpp"
#include "DatabaseEditor.hpp"
#include "scenario_files.hpp"
#include <QTextBrowser>

#include "enet_library.hpp"
#include "start_game.hpp"
#include "HandbookWindow.hpp"
#include <QCloseEvent>
#include <QDockWidget>
#include <QTabWidget>
#include <QDialog>
#include <QAction>
#include <QActionGroup>
#include <QKeySequence>
#include <QFormLayout>
#include <QLabel>
#include <QListView>
#include <QPlainTextEdit>
#include <QDoubleSpinBox>
#include <QScrollArea>
#include <QScrollBar>
#include <QAbstractItemView>
#include <QComboBox>
#include <QGridLayout>
#include <QStandardItemModel>
#include <QCheckBox>
#include <QTableWidget>
#include <QHeaderView>
#include <QApplication>
#include "PlayView.hpp"
#include <QFont>
#include <QInputDialog>
#include <QScrollArea>
#include <QSpinBox>
#include <QColor>
#include <QPushButton>
#include <QStatusBar>
#include <QSignalBlocker>
#include <QMenuBar>
#include <QMenu>
#include <QVBoxLayout>
#include <QWidget>
#include <cmath>
#include <cstdio>
#include <QDateTime>
#include <QDialogButtonBox>
#include <QMessageBox>
#include <QCoreApplication>
#include <algorithm>
#include <utility>
#include <cstring>

namespace {
// "Rotterdam to Orkanger" (GR-091); empty when neither is known.
QString voyage_of(const TrackState& track) {
    const QString from = QString::fromUtf8(track.voyage_from), to = QString::fromUtf8(track.voyage_to);
    return from.isEmpty() && to.isEmpty() ? QString() : from.isEmpty() ? "to " + to : to.isEmpty() ? "from " + from : from + " to " + to;
}
constexpr std::pair<const char*, double> SPEED_PRESETS[]{ // Negative: all it can do.
    {"Stop", 0.0}, {"Creep (5 kt)", 5.0}, {"Cruise (15 kt)", 15.0}, {"Flank (maximum)", -1.0}};
constexpr DoctrineField WEAPON_CONTROLS[]{DoctrineField::WeaponsAir, DoctrineField::WeaponsSurface, DoctrineField::WeaponsSubsurface};

// GR-054: "90.0 / 25.0 nm" when a missile reaches less far against ships than against aircraft.
QString weaponRangeText(const WeaponState& weapon) {
    if (weapon.range_nm <= 0.0f) return QString("—");
    return weapon.air_run_nm > 0.0f && weapon.surface_range_nm < weapon.range_nm - 0.05f
        ? QString("%1 / %2 nm").arg(weapon.range_nm, 0, 'f', 1).arg(weapon.surface_range_nm, 0, 'f', 1)
        : QString("%1 nm").arg(weapon.range_nm, 0, 'f', 1);
}
// Scrolls up and down only, so it is never narrower than what is in it.
class PanelScroll : public QScrollArea {
public:
    using QScrollArea::QScrollArea;
    QSize minimumSizeHint() const override {
        const QSize least = QScrollArea::minimumSizeHint();
        return widget() ? QSize(std::max(least.width(), widget()->minimumSizeHint().width() + verticalScrollBar()->sizeHint().width()), least.height()) : least;
    }
protected:
    bool eventFilter(QObject* object, QEvent* event) override {
        if (object == widget() && event->type() == QEvent::LayoutRequest) updateGeometry();
        return QScrollArea::eventFilter(object, event);
    }
};
// Inside the card a table shows all its rows; the card itself scrolls.
void fit_table(QTableWidget* table) {
    int height = table->horizontalHeader()->sizeHint().height() + 2 * table->frameWidth();
    for (int row = 0; row < table->rowCount(); ++row) height += table->rowHeight(row);
    if (table->minimumHeight() != height) table->setMinimumHeight(height);
}

const VersionInfo ClientVersion{HARPOON_MP_VERSION, HARPOON_GIT_COMMIT};
}

MainWindow::MainWindow(Side side, const QString& host, QWidget* parent)
    : QMainWindow(parent), side_(side), host_(host) {
    buildInterface();
    connectToServer();
    connect(&networkTimer_, &QTimer::timeout, this, &MainWindow::pollNetwork);
    networkTimer_.start(20);
}

void MainWindow::closeEvent(QCloseEvent* event) {
    if (editor_ && editor_->isVisible() && !editor_->close()) { event->ignore(); return; } // Unsaved work.
    if (database_ && database_->isVisible() && !database_->close()) { event->ignore(); return; }
    for (QMenu* menu : tornMenus_) menu->hideTearOffMenu();
    ClientSettings settings;
    settings.setValue("layout/geometry", saveGeometry());
    // Leave "map only" first, so that the next start is not a bare map.
    for (PanelSection* section : sections_) section->saveWindow();
    settings.setValue(layoutKey(), mapOnlyState_.isEmpty() ? saveState(LayoutVersion) : mapOnlyState_);
    QMainWindow::closeEvent(event);
}

MainWindow::~MainWindow() {
    networkTimer_.stop();
    if (peer_) enet_peer_disconnect_now(peer_, 0);
    if (client_) enet_host_destroy(client_);
    if (enetInitialized_) enet_deinitialize();
}

// One number while server and client agree, both when they do not.
void MainWindow::refreshVersion() {
    setWindowTitle(QString("Harpoon MP — Version %1 — %2")
        .arg(QString::fromStdString(version_title(ClientVersion, serverVersion_)), player_side_name(side_)));
    if (!connectionLabel_) return;
    QStringList lines;
    if (serverVersion_.known()) lines << QString("Client %1, build %2").arg(QString::fromStdString(ClientVersion.number), QString::fromStdString(ClientVersion.build))
        << QString("Server %1, build %2").arg(QString::fromStdString(serverVersion_.number), QString::fromStdString(serverVersion_.build));
    for (const auto& [side, names] : players_) lines << side + ": " + names.join(", "); // GR-067.
    connectionLabel_->setToolTip(lines.join('\n'));
}

QString MainWindow::joinedText() const {
    QString text = "Joined — " + QString::fromLatin1(player_side_name(side_));
    if (!playerName_.isEmpty()) text += " as " + playerName_;
    if (serverVersion_.known() && !same_build(ClientVersion, serverVersion_)) text += " (server build differs)";
    return text;
}

void MainWindow::buildInterface() {
    resize(1440, 900);
    setMinimumSize(1000, 650);

    plot_ = new TacticalPlotWidget(this);
    classic_ = new ClassicView(this, plot_);
    setCentralWidget(classic_->central());
    timeBar_ = new QToolBar("Speed of Time", this);
    timeBar_->setObjectName("TimeBar");
    timeBar_->setMovable(false);
    timeBar_->toggleViewAction()->setVisible(false);
    auto* timeTitle = new QLabel("Speed of time", timeBar_);
    timeTitle->setContentsMargins(8, 0, 4, 0);
    timeBar_->addWidget(timeTitle);
    timeButtons_ = new TimeButtons([this](int rate) { requestTimeRate(rate); }, timeBar_);
    timeBar_->addWidget(timeButtons_);
    addToolBar(Qt::TopToolBarArea, timeBar_);
    timeBar_->setVisible(!theme::current().classic);
    turnBar_ = new QToolBar("Turn", this);
    turnBar_->setObjectName("TurnBar");
    turnBar_->setMovable(false);
    turnBar_->toggleViewAction()->setVisible(false);
    turnLabel_ = new QLabel(turnBar_);
    turnLabel_->setContentsMargins(8, 4, 12, 4);
    turnReady_ = new QPushButton("Ready", turnBar_);
    turnReady_->setCheckable(true);
    turnReady_->setFocusPolicy(Qt::NoFocus);
    turnReady_->setToolTip("Your orders are complete. Time runs as soon as every side is ready. Click again to go on planning.");
    connect(turnReady_, &QPushButton::clicked, this, [this](bool ready) { setTurnReady(ready); });
    turnBar_->addWidget(turnLabel_);
    turnBar_->addWidget(turnReady_);
    addToolBar(Qt::TopToolBarArea, turnBar_);
    turnBar_->hide();
    lobbyBar_ = new QToolBar("Lobby", this); // GR-101. Only before the start and in a pause.
    lobbyBar_->setObjectName("LobbyBar");
    lobbyBar_->setMovable(false);
    lobbyBar_->toggleViewAction()->setVisible(false);
    lobbyLabel_ = new QLabel(lobbyBar_);
    lobbyLabel_->setContentsMargins(8, 4, 12, 4);
    lobbyReady_ = new QPushButton("Ready", lobbyBar_);
    lobbyReady_->setCheckable(true);
    lobbyGo_ = new QPushButton(lobbyBar_);
    for (auto* button : {lobbyReady_, lobbyGo_}) button->setFocusPolicy(Qt::NoFocus);
    connect(lobbyReady_, &QPushButton::clicked, this, [this](bool on) { lobbyOrder(on ? LobbyAction::Ready : LobbyAction::NotReady); });
    connect(lobbyGo_, &QPushButton::clicked, this, [this] { lobbyOrder(lobby_.lobby ? LobbyAction::Start : LobbyAction::Resume); });
    lobbyBar_->addWidget(lobbyLabel_);
    lobbyReadyShown_ = lobbyBar_->addWidget(lobbyReady_); // In a toolbar only these hide a button.
    lobbyGoShown_ = lobbyBar_->addWidget(lobbyGo_);
    addToolBar(Qt::TopToolBarArea, lobbyBar_);
    lobbyBar_->hide();
    connectMap(plot_);
    connectMap(classic_->unitMap());
    staffPanel_ = new StaffMessagePanel(plot_);
    takeover_ = new TakeoverRequest(plot_, [this](uint32_t id, bool yes) { unitRequest(yes ? UnitAction::Yes : UnitAction::No, id); });
    connect(staffPanel_, &StaffMessagePanel::showRequested, this, [this](uint64_t id) {
        if (debugView_ || !findTrack(id)) {
            statusBar()->showMessage("That contact is no longer held", 3000);
            return;
        }
        pickOnMap(id); // Also brings the report forward.
        if (!plot_->centerOnTrack(id)) statusBar()->showMessage("This contact has a bearing but no position yet", 4000);
    });

    // The unit card: status of the ship under command on top, and everything it
    // can be ordered to do in fold-out sections below.
    commandDock_ = new QDockWidget("Unit Status", this);
    commandDock_->setObjectName("UnitCardDock");
    auto* card = new QWidget(commandDock_);
    auto* cardLayout = new QVBoxLayout(card);
    cardLayout->setContentsMargins(0, 0, 0, 0);
    cardLayout->setSpacing(1);
    auto* header = new QWidget(card);
    auto* facts = new QGridLayout(header);
    facts->setHorizontalSpacing(12);
    unitName_ = new QLabel("No ship under command", header);
    unitName_->setObjectName("UnitName");
    unitName_->setTextFormat(Qt::PlainText);
    QFont nameFont = unitName_->font();
    nameFont.setPointSizeF(nameFont.pointSizeF() * 1.35);
    unitName_->setFont(nameFont);
    facts->addWidget(unitName_, 0, 0, 1, 4);
    unitType_ = new QLabel(header);
    unitType_->setWordWrap(true);
    unitType_->setObjectName("UnitFact");
    facts->addWidget(unitType_, 1, 0, 1, 4);
    const auto fact = [&](const QString& name, int row, int column) {
        auto* label = new QLabel(name, header);
        label->setObjectName("UnitFact");
        auto* value = new QLabel("—", header);
        facts->addWidget(label, row, column);
        facts->addWidget(value, row, column + 1);
        return value;
    };
    unitCourse_ = fact("Course", 2, 0);
    unitSpeed_ = fact("Speed", 2, 2);
    unitHull_ = fact("Hull", 3, 0);
    hullBar_ = new QProgressBar(header);
    hullBar_->setObjectName("HullBar");
    hullBar_->setTextVisible(false);
    hullBar_->setAccessibleName("Hull points left");
    facts->addWidget(hullBar_, 3, 2, 1, 2);
    unitWarning_ = new QLabel(header);
    unitWarning_->setObjectName("UnitWarning");
    unitWarning_->setWordWrap(true);
    facts->addWidget(unitWarning_, 5, 0, 1, 4);
    unitLink_ = new QLabel(header); // GR-082: a colored dot and what it means.
    unitLink_->setWordWrap(true);
    unitLink_->setTextFormat(Qt::RichText);
    unitLink_->setToolTip("Green: reports all the time. Blue: at intervals. Yellow: hears, but does not report. Red: no contact.");
    facts->addWidget(unitLink_, 4, 0, 1, 4);
    unitCustom_ = new QLabel(header);
    unitCustom_->setObjectName("UnitFact");
    unitCustom_->setWordWrap(true);
    unitCustom_->setToolTip("Settings that Simple Controls do not show. They stay in force. Game > Advanced Controls shows them.");
    unitCustom_->hide();
    facts->addWidget(unitCustom_, 6, 0, 1, 4);
    unitPlayer_ = new QLabel(header); // GR-101.
    unitPlayer_->setWordWrap(true);
    unitPlayer_->setTextFormat(Qt::PlainText);
    unitPlayer_->hide();
    facts->addWidget(unitPlayer_, 7, 0, 1, 4);
    facts->setColumnStretch(1, 1);
    facts->setColumnStretch(3, 1);
    cardLayout->addWidget(header);

    auto* panel = card;
    auto* statusGroup = new QWidget(panel);
    auto* statusForm = new QFormLayout(statusGroup);
    heading_ = new QDoubleSpinBox(statusGroup);
    heading_->setRange(0.0, 359.9); heading_->setDecimals(1); heading_->setSuffix(" °");
    speed_ = new QDoubleSpinBox(statusGroup);
    speed_->setRange(0.0, 60.0); speed_->setDecimals(1); speed_->setSuffix(" kt");
    speed_->setToolTip("Ordered speed. The ship takes minutes to reach it. Below zero is astern.");
    helm_ = new QComboBox(statusGroup);
    helm_->addItem("Standard rudder", static_cast<int>(HelmMode::Standard));
    helm_->addItem("Hard rudder", static_cast<int>(HelmMode::Hard));
    helm_->addItem("Evasive steering", static_cast<int>(HelmMode::Evasive));
    helm_->addItem("Crash stop", static_cast<int>(HelmMode::CrashStop));
    helm_->setToolTip("Hard rudder turns tighter but loses more speed and can jam. A submerged submarine also changes speed at full power, which is heard.\n"
                      "Evasive steering spoils gunfire, needs 20 kt and costs a quarter of the distance.\n"
                      "Crash stop reverses the engines: it stops in half the time, is heard, and can damage them.");
    emcon_ = new QComboBox(statusGroup);
    emcon_->addItems({"Active", "Passive", "Intermittent", "Mixed"});
    if (auto* model = qobject_cast<QStandardItemModel*>(emcon_->model()); model && model->item(3))
        model->item(3)->setEnabled(false);
    emcon_->setCurrentIndex(static_cast<int>(EmconMode::Passive));
    emcon_->setEnabled(false);
    radarEmission_ = new QLabel("No controlled ship", statusGroup);
    statusForm->addRow("Course", heading_);
    statusForm->addRow("Speed", speed_);
    speedPresets_ = new QWidget(statusGroup); // With Simple Controls, in place of the exact speed.
    auto* presetRow = new QHBoxLayout(speedPresets_);
    presetRow->setContentsMargins(0, 0, 0, 0);
    for (const auto& [text, knots] : SPEED_PRESETS) {
        auto* button = new QPushButton(QString(text).section(' ', 0, 0), speedPresets_);
        button->setToolTip(text);
        connect(button, &QPushButton::clicked, this, [this, knots = knots] { if (canCommand()) speed_->setValue(knots < 0.0 ? speed_->maximum() : knots); });
        presetRow->addWidget(button);
    }
    speedPresets_->hide();
    statusForm->addRow(speedPresets_);
    statusForm->addRow("Helm", helm_);
    speedLabel_ = statusForm->labelForField(speed_);
    helmLabel_ = statusForm->labelForField(helm_);
    pressOn_ = new QCheckBox("Press on in heavy seas", statusGroup);
    pressOn_->setToolTip("Sails faster than the sea allows. Risks the sonar dome, the steering and the hull.\n"
                         "A ship that must heave to and does not is lost after 3 minutes.");
    statusForm->addRow(pressOn_);
    flightRow_ = new QWidget(statusGroup);
    auto* flightLayout = new QVBoxLayout(flightRow_);
    flightLayout->setContentsMargins(0, 0, 0, 0);
    flightText_ = new QLabel(flightRow_);
    flightText_->setObjectName("FlightText");
    flightText_->setWordWrap(true);
    flightLayout->addWidget(flightText_);
    auto* throttleRow = new QGridLayout;
    const std::pair<const char*, const char*> throttles[] = {
        {"Loiter", "Slowest use of fuel: longest in the air"}, {"Cruise", "Farthest on its fuel"},
        {"Full Military", "Fastest without afterburner. A jet burns three times as much as at cruise."}, {"Afterburner", "Fastest. Burns ten times as much as at cruise."}};
    for (int i = 0; i < 4; ++i) {
        auto* button = new QPushButton(throttles[i].first, flightRow_);
        button->setToolTip(throttles[i].second);
        connect(button, &QPushButton::clicked, this, [this, i] { orderThrottle(i); });
        throttleRow->addWidget(button, i / 2, i % 2);
        throttles_.push_back(button);
    }
    flightLayout->addLayout(throttleRow);
    returnButton_ = new QPushButton("Return and Land", flightRow_);
    returnButton_->setToolTip("To its own ship or base, or the nearest that can take it. It also turns back by itself at Bingo fuel; a new course calls that off.");
    connect(returnButton_, &QPushButton::clicked, this, [this] { orderAircraft(controlledId_, AirOrder::Return); });
    flightLayout->addWidget(returnButton_);
    statusForm->addRow(flightRow_);
    airButton_ = new QPushButton("Air Operations…", statusGroup);
    connect(airButton_, &QPushButton::clicked, this, [this] { showAirOperations(controlledId_); });
    statusForm->addRow(airButton_);
    elevationPreset_ = new QComboBox(statusGroup);
    elevation_ = new QDoubleSpinBox(statusGroup);
    elevation_->setDecimals(0); elevation_->setSuffix(" m"); elevation_->setSingleStep(10);
    elevation_->setKeyboardTracking(false); // Order the finished number, not each digit.
    elevationStatus_ = new QLabel("Surface", statusGroup);
    mast_ = new QCheckBox("Raise mast", statusGroup);
    mast_->setToolTip("Needed for radar and ESM. Works at periscope depth, 15 kt or less. Lowered automatically when the submarine leaves it.");
    statusForm->addRow("Go to", elevationPreset_);
    statusForm->addRow("Depth / altitude", elevation_);
    statusForm->addRow("Current", elevationStatus_);
    statusForm->addRow(mast_);
    wire_ = new QCheckBox("Stream wire antenna", statusGroup);
    statusForm->addRow(wire_);
    snorkel_ = new QCheckBox("Snorkel", statusGroup);
    snorkel_->setToolTip("Runs the diesels at periscope depth to charge the battery, 15 kt or less. It is loud, and radar and lookouts can find the mast.");
    statusForm->addRow(snorkel_);
    linkJammer_ = new QCheckBox("Jam radio and control links", statusGroup);
    linkJammer_->setToolTip("Drowns the reports that ships and aircraft of other sides wait for, when this unit is much nearer to them than their friends are. Also cuts the line-of-sight links of their unmanned vehicles when this unit is near enough to the vehicle or to its ship. Others can take a bearing on it, as on a radar.");
    statusForm->addRow(linkJammer_);
    radarJammer_ = new QCheckBox("Jam radars", statusGroup); // GR-123.
    radarJammer_->setToolTip("Noise that shortens the range of all hostile radars within its horizon, most of those that look towards it. It hides others behind it. Everybody can take a bearing on it.");
    statusForm->addRow(radarJammer_);
    chaffLane_ = new QCheckBox("Lay chaff", statusGroup);
    chaffLane_->setToolTip("Leaves a lane of chaff behind the aircraft, at its height. Radars do not see what is behind it; modern ones see aircraft at half the range. It lasts half an hour, sinks, and drifts with the wind.");
    statusForm->addRow(chaffLane_);
    elevationLabel_ = statusForm->labelForField(elevation_);
    // Ships have no depth or altitude to order, so these rows hide for them.
    elevationRows_ = {elevationPreset_, elevation_, mast_, statusForm->labelForField(elevationPreset_),
                      statusForm->labelForField(elevation_)};
    refreshElevation(nullptr);
    emcon_->setToolTip("Ship-level EMCON for fitted radars and active-capable sonars. Mixed is a derived status, not an order.");
    auto* doctrineGroup = new QWidget(panel);
    auto* doctrineForm = new QVBoxLayout(doctrineGroup);
    doctrineScope_ = new QComboBox(doctrineGroup);
    doctrineScope_->addItems({"This unit", "Its mission", "Whole side"});
    auto* scopeRow = new QHBoxLayout;
    scopeRow->addWidget(new QLabel("Applies to", doctrineGroup));
    scopeRow->addWidget(doctrineScope_, 1);
    doctrineForm->addLayout(scopeRow);
    rules_ = new RulesPanel(doctrineGroup);
    doctrineForm->addWidget(rules_);
    connect(rules_, &RulesPanel::edited, this, [this](uint32_t set, uint32_t reset) {
        const TrackState* unit = findTrack(controlledId_);
        const int scope = doctrineScope_->currentIndex();
        if (scope == 0) sendRules(DoctrineScope::Unit, controlledId_, set, reset, rules_->values());
        if (scope == 1 && unit) sendRules(DoctrineScope::Mission, unit->mission, set, reset, rules_->values());
        if (scope == 2) sendRules(DoctrineScope::Side, 0, set, reset, rules_->values());
        doctrineEdited_.start();
    });
    connect(doctrineScope_, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int) {
        doctrineEdited_.invalidate();
        refreshDoctrine(controlledId_ ? findTrack(controlledId_) : nullptr);
    });

    // Scroll in a short window instead of forcing the whole column taller.
    const auto scrolling = [](QWidget* content, QDockWidget* dock) {
        auto* scroll = new PanelScroll(dock);
        scroll->setWidgetResizable(true);
        scroll->setFrameShape(QFrame::NoFrame);
        scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        scroll->setWidget(content);
        dock->setWidget(scroll);
    };

    auto* weapons = new QWidget(panel);
    auto* weaponLayout = new QVBoxLayout(weapons);
    weaponTable_ = new QTableWidget(0, 4, weapons);
    weaponTable_->setHorizontalHeaderLabels({"Weapon", "Magazine", "Range", "Status"});
    weaponTable_->verticalHeader()->setVisible(false);
    weaponTable_->setSelectionBehavior(QAbstractItemView::SelectRows);
    weaponTable_->setSelectionMode(QAbstractItemView::SingleSelection);
    weaponTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    weaponTable_->setAlternatingRowColors(true);
    weaponTable_->setMinimumWidth(300);
    weaponTable_->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    weaponTable_->horizontalHeader()->setMinimumSectionSize(40);
    weaponTable_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    weaponTable_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    weaponTable_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    weaponTable_->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    auto* engageButton = new QPushButton("Engage Contact…", weapons);
    engageButton_ = engageButton;
    engageButton_->setEnabled(false);
    auto* chaffButton = new QPushButton("Deploy Chaff", weapons);
    sideWeapons_ = new QComboBox(weapons);
    for (const char* meaning : game_doctrine::WRA_MEANING) sideWeapons_->addItem(meaning);
    sideWeapons_->addItem("Mixed");
    if (auto* model = qobject_cast<QStandardItemModel*>(sideWeapons_->model())) model->item(3)->setEnabled(false);
    sideWeapons_->setToolTip(QString(game_doctrine::WRA_HELP) + "\nFor your whole side, against aircraft, ships and submarines alike. Mixed: not the same for all three.");
    connect(sideWeapons_, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int control) { orderSideWeapons(control); });
    sideWeaponsRow_ = new QWidget(weapons);
    auto* sideWeaponsLayout = new QHBoxLayout(sideWeaponsRow_);
    sideWeaponsLayout->setContentsMargins(0, 0, 0, 0);
    sideWeaponsLayout->addWidget(new QLabel("WRA, whole side", sideWeaponsRow_));
    sideWeaponsLayout->addWidget(sideWeapons_, 1);
    sideWeaponsRow_->hide();
    weaponLayout->addWidget(weaponTable_);
    weaponLayout->addWidget(engageButton);
    weaponLayout->addWidget(chaffButton);
    weaponLayout->addWidget(sideWeaponsRow_);
    connect(engageButton, &QPushButton::clicked, this, [this] { allocateWeapons(); });
    connect(chaffButton, &QPushButton::clicked, this, &MainWindow::deployChaff);
    connect(weaponTable_, &QTableWidget::itemSelectionChanged,
            this, &MainWindow::refreshWeaponControls);

    auto* sensors = new QWidget(panel);
    auto* sensorLayout = new QVBoxLayout(sensors);
    auto* emconForm = new QFormLayout;
    emconForm->addRow("EMCON", emcon_);
    emconForm->addRow("Radar emission", radarEmission_);
    sensorLayout->addLayout(emconForm);
    sensorTable_ = new QTableWidget(0, 3, sensors);
    sensorTable_->setHorizontalHeaderLabels({"Sensor", "Type", "EMCON"});
    sensorTable_->verticalHeader()->setVisible(false);
    sensorTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    sensorTable_->setSelectionMode(QAbstractItemView::NoSelection);
    sensorTable_->setAlternatingRowColors(true);
    sensorTable_->setMinimumWidth(240);
    sensorTable_->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    sensorTable_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    sensorTable_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    sensorTable_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    sensorLayout->addWidget(sensorTable_);

    movementSection_ = new PanelSection("movement", "Course and Speed", statusGroup, true, card);
    weaponSection_ = new PanelSection("weapons", "Weapons", weapons, true, card);
    sensorSection_ = new PanelSection("sensors", "Sensors and EMCON", sensors, false, card);
    doctrineSection_ = new PanelSection("doctrine", "Rules of Engagement", doctrineGroup, false, card);
    sections_ = {movementSection_, weaponSection_, sensorSection_, doctrineSection_};
    for (PanelSection* section : sections_) cardLayout->addWidget(section);
    cardLayout->addStretch(1);
    scrolling(card, commandDock_);

    unitDock_ = new QDockWidget("Units", this);
    unitDock_->setObjectName("UnitListDock");
    unitTable_ = new QTableWidget(0, 4, unitDock_);
    unitTable_->setHorizontalHeaderLabels({"Unit / Contact", "Brg", "nm", "kt"});
    unitTable_->verticalHeader()->setVisible(false);
    unitTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    unitTable_->setSelectionBehavior(QAbstractItemView::SelectRows);
    unitTable_->setSelectionMode(QAbstractItemView::SingleSelection);
    unitTable_->setMinimumHeight(110);
    unitTable_->setToolTip("Click an own unit to command it or a contact to select it. Double-click to center the map. Range and bearing are from the unit under command, shown in bold.");
    unitTable_->horizontalHeader()->setMinimumSectionSize(34);
    unitTable_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    for (int column = 1; column < 4; ++column)
        unitTable_->horizontalHeader()->setSectionResizeMode(column, QHeaderView::ResizeToContents);
    unitTable_->setContextMenuPolicy(Qt::CustomContextMenu);
    const auto unitAt = [this](int row) {
        const auto* item = row >= 0 ? unitTable_->item(row, 0) : nullptr;
        return item ? static_cast<uint64_t>(item->data(Qt::UserRole).toULongLong()) : uint64_t{0};
    };
    connect(unitTable_, &QTableWidget::itemSelectionChanged, this, [this, unitAt] {
        const uint64_t id = unitTable_->selectedItems().isEmpty() ? 0 : unitAt(unitTable_->currentRow());
        // Passing over an own unit with the arrow keys must not change command.
        if (id && id != selectedId_) selectContact(id, false);
    });
    const auto takeCommand = [this, unitAt](int row, int) { if (const uint64_t id = unitAt(row)) selectContact(id); };
    connect(unitTable_, &QTableWidget::cellClicked, this, takeCommand);
    connect(unitTable_, &QTableWidget::cellActivated, this, takeCommand);
    connect(unitTable_, &QTableWidget::cellDoubleClicked, this, [this, unitAt](int row, int) {
        if (const uint64_t id = unitAt(row)) { selectContact(id); centerOnSelected(); }
    });
    connect(unitTable_, &QTableWidget::customContextMenuRequested, this, [this, unitAt](const QPoint& position) {
        const auto* item = unitTable_->itemAt(position);
        if (const uint64_t id = item ? unitAt(item->row()) : 0)
            showTacticalContextMenu(id, unitTable_->viewport()->mapToGlobal(position));
    });
    unitDock_->setWidget(unitTable_);

    auto* logDock = new QDockWidget("Log", this);
    logDock->setObjectName("EventLogDock");
    eventLog_ = new QPlainTextEdit(logDock);
    eventLog_->setReadOnly(true);
    eventLog_->setMaximumBlockCount(1000);
    logDock->setWidget(eventLog_);

    playersDock_ = new QDockWidget("Players", this);
    playersDock_->setObjectName("PlayersDock");
    playersPanel_ = new PlayersPanel(playersDock_);
    playersPanel_->say = [this](const QString& text, bool toAll) {
        ChatPacket packet{};
        packet.to_all = toAll ? 1 : 0;
        const QByteArray bytes = text.toUtf8();
        std::memcpy(packet.text, bytes.constData(), std::min<size_t>(bytes.size(), sizeof(packet.text) - 1));
        sendPacket(&packet, sizeof(packet), "Message not sent");
    };
    playersPanel_->act = [this](LobbyAction action, const QString& name) { lobbyOrder(action, name); };
    playersPanel_->chooseScenario = [this] { openLoader(); };
    playersDock_->setWidget(playersPanel_);

    contactDock_ = new QDockWidget("Contact Report", this);
    contactDock_->setObjectName("ContactDock");
    auto* contactPanel = new QWidget(contactDock_);
    auto* contactLayout = new QVBoxLayout(contactPanel);
    inspectorText_ = new QLabel("Click a unit or contact on the map.", contactPanel);
    inspectorText_->setWordWrap(true);
    inspectorText_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    contactLayout->addWidget(inspectorText_);
    contactPicture_ = new ContactPicture(contactPanel);
    contactLayout->insertWidget(0, contactPicture_, 0, Qt::AlignHCenter);
    contactDescription_ = new QLabel(contactPanel);
    contactDescription_->setWordWrap(true);
    contactDescription_->setTextFormat(Qt::PlainText); // A player's file, shown as it is.
    contactDescription_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    contactDescription_->hide();
    contactLayout->addWidget(contactDescription_);
    pictures_.load(player_folder::of(client_root()) / "images", client_root() / "database" / "images");
    sounds_ = std::make_unique<BattleSounds>(this);
    contactEngage_ = new QPushButton("Engage Contact…", contactPanel);
    contactEngage_->setToolTip("Choose a weapon and quantity (F1, or double-click the contact)");
    connect(contactEngage_, &QPushButton::clicked, this, [this] { allocateWeapons(); });
    contactLayout->addWidget(contactEngage_);
    contactLayout->addStretch(1);
    scrolling(contactPanel, contactDock_);

    // The map is the window. Panels stack as tabs in one narrow column; each can
    // be dragged out, or popped out with the button in its title bar.
    setDockOptions(QMainWindow::AnimatedDocks | QMainWindow::AllowNestedDocks | QMainWindow::AllowTabbedDocks);
    setTabPosition(Qt::AllDockWidgetAreas, QTabWidget::North);
    lowerPanels_ = {contactDock_, commandDock_};
    upperPanels_ = {unitDock_, logDock, playersDock_};
    for (auto* group : {&lowerPanels_, &upperPanels_})
        for (QDockWidget* dock : *group)
            connect(dock, &QDockWidget::topLevelChanged, this, [this, dock](bool floating) {
                // The pop-out button would leave the panel exactly where it was,
                // on top of the others. Move it over the map; a drag places itself.
                if (!floating || restoringLayout_ || QApplication::mouseButtons() != Qt::NoButton) return;
                const QPoint corner = plot_->mapToGlobal(QPoint(plot_->width() - dock->width() - 40, 60));
                dock->move(corner);
            });
    stackPanels();

    // Keep the game menu inside the Harpoon-MP window on every platform.
    // Qt otherwise exports it to the global macOS menu bar.
    menuBar()->setNativeMenuBar(false);

    // Menus list only what works. Keys follow Harpoon Classic where the same
    // function exists. F-keys and Ctrl keys work anywhere in the window; single
    // keys work while the map has focus, so they never interfere with typing.
    auto command = [this](QMenu* menu, const QString& text, const QList<QKeySequence>& keys, auto&& slot) {
        QAction* action = menu->addAction(text);
        action->setShortcuts(keys);
        action->setAutoRepeat(false);
        connect(action, &QAction::triggered, this, slot);
        return action;
    };
    auto mapCommand = [this](QMenu* menu, const QString& text, const QList<QKeySequence>& keys, auto&& slot) {
        QAction* action = menu->addAction(text);
        action->setShortcuts(keys);
        action->setShortcutContext(Qt::WidgetShortcut);
        plot_->addAction(action);
        connect(action, &QAction::triggered, this, slot);
        return action;
    };

    // Hidden with Simple Controls, or shown only then. A hidden action's keys do nothing.
    const auto advanced = [this](QAction* action) { advancedOnly_.push_back(action); return action; };
    const auto simple = [this](QAction* action) { simpleOnly_.push_back(action); return action; };
    QMenu* controlsMenu = buildControlsMenu();

    auto* gameMenu = menuBar()->addMenu("&Game");
    auto* timeMenu = gameMenu->addMenu("Time");
    timeRates_ = new QActionGroup(this);
    for (const int rate : GameClock::RATES) {
        QAction* action = timeMenu->addAction(rate == 1 ? QString("Real Time") : QString("%1x").arg(rate));
        action->setCheckable(true);
        action->setData(rate);
        action->setChecked(rate == 1);
        timeRates_->addAction(action);
        connect(action, &QAction::triggered, this, [this, rate] { requestTimeRate(rate); });
    }
    timeMenu->addSeparator();
    command(timeMenu, "Faster", {QKeySequence("]")}, [this] { stepTimeRate(1); });
    command(timeMenu, "Slower", {QKeySequence("[")}, [this] { stepTimeRate(-1); });
    command(gameMenu, "Your Name…", {}, [this] { askName(); });
    command(gameMenu, "Players and Chat", {QKeySequence("Ctrl+T")}, [this] { showPanel(playersDock_); playersPanel_->write(); });
    command(gameMenu, "Pause or Go On", {QKeySequence("Pause"), QKeySequence("Ctrl+P")}, [this] {
        if (lobby_.lobby) statusBar()->showMessage("The game has not started yet", 3000);
        else if (lobby_.turns && lobby_.paused.isEmpty()) statusBar()->showMessage("A game in turns stands still by itself while the players plan", 4000);
        else lobbyOrder(lobby_.paused.isEmpty() ? LobbyAction::Pause : LobbyAction::Resume);
    });
    command(gameMenu, "Ready for the Next Turn", {QKeySequence("Ctrl+Return")}, [this] {
        if (snapshot_.turn == TurnPhase::Planning) setTurnReady(!snapshot_.turn_ready);
        else statusBar()->showMessage(snapshot_.turn == TurnPhase::Live ? "This game is not played in turns" : "Time is running", 3000);
    });
    gameMenu->addSeparator();
    command(gameMenu, "Join Another Game…", {}, [this] {
        if (QMessageBox::question(this, "Join Another Game", "Leave this game and choose another server?\n\nIf you started this game yourself, it ends for everybody.") == QMessageBox::Yes)
            emit joinAnother();
    });
    command(gameMenu, "Load Scenario…", {QKeySequence("Ctrl+O")}, [this] { openLoader(); });
    advanced(command(gameMenu, "Scenario Editor…", {QKeySequence("Ctrl+E")}, [this] {
        openEditor(QString());
    }));
    gameMenu->addSeparator();
    auto* themeMenu = gameMenu->addMenu("UI Theme"); // Filled below.
    gameMenu->addActions(controlsMenu->actions());
    gameMenu->addSeparator();
    QAction* exitAction = gameMenu->addAction("Exit");
    connect(exitAction, &QAction::triggered, this, &QWidget::close);

    auto* ordersMenu = menuBar()->addMenu("&Orders");
    command(ordersMenu, "Engage Contact…", {QKeySequence("F1"), QKeySequence("Ctrl+1")},
            [this] { allocateWeapons(); });
    advanced(command(ordersMenu, "Fire Selected Weapon Once", {QKeySequence("Shift+F1")}, [this] { launchMissile(); }));
    addChoiceMenu(ordersMenu, "WRA of the Whole Side", sideWeapons_, 3);
    simple(ordersMenu->actions().last());
    ordersMenu->addSeparator();
    command(ordersMenu, "Set Speed…", {QKeySequence("F2"), QKeySequence("Ctrl+2")}, [this] { askSpeed(); });
    addSpeedItems(ordersMenu->addMenu("Speed"));
    command(ordersMenu, "Draw Route on Map", {QKeySequence("F3"), QKeySequence("Ctrl+3")},
            [this] { beginPlotCourse(); });
    command(ordersMenu, "Set Course…", {QKeySequence("Shift+F3")}, [this] { askCourse(); });
    command(ordersMenu, "Clear Route", {}, [this] { clearRoute(); });
    ordersMenu->addSeparator();
    command(ordersMenu, "Formation Editor…", {QKeySequence("F4"), QKeySequence("Ctrl+4")}, [this] { showFormation(); });
    command(ordersMenu, "Join Group", {QKeySequence("F7"), QKeySequence("Ctrl+7")}, [this] { joinGroup(); });
    command(ordersMenu, "Split Group", {QKeySequence("F8"), QKeySequence("Ctrl+8")}, [this] { splitGroup(); });
    command(ordersMenu, "Tactical Callsign…", {}, [this] { nameCallsign(); });
    command(ordersMenu, "Load Callsign Rules…", {}, [this] { loadCallsigns(); });
    ordersMenu->addSeparator();
    command(ordersMenu, "Emergency Blow (Submarine)", {}, [this] { emergencyBlow(); });
    command(ordersMenu, "Crash Dive (Submarine)", {}, [this] { crashDive(); });
    advanced(command(ordersMenu, "Call Up to Report (Underwater Vehicle)", {}, [this] { callUp(); }));
    ordersMenu->addSeparator();
    addChoiceMenu(ordersMenu, "Radar and Sonar", emcon_, 2);
    simple(ordersMenu->actions().last());
    command(ordersMenu, "Deploy Chaff", {}, [this] { deployChaff(); });
    ordersMenu->addSeparator();
    command(ordersMenu, "Air Operations…", {QKeySequence("F6")}, [this] { showAirOperations(); });
    command(ordersMenu, "Drop Passive Sonobuoy (Aircraft)", {QKeySequence("Ctrl+Alt+B")}, [this] { dropBuoy(controlledId_, BuoyKind::Passive); });
    command(ordersMenu, "Drop Active Sonobuoy (Aircraft)", {QKeySequence("Ctrl+Alt+Shift+B")}, [this] { dropBuoy(controlledId_, BuoyKind::Active); });
    command(ordersMenu, "Return and Land (Aircraft)", {}, [this] { orderAircraft(controlledId_, AirOrder::Return); });
    advanced(command(ordersMenu, "Refuel from Nearest Tanker or Ship (Aircraft)", {}, [this] { orderAircraft(controlledId_, AirOrder::Refuel); }));

    auto* sensorsMenu = menuBar()->addMenu("&Sensors");
    advanced(sensorsMenu->menuAction());
    addChoiceMenu(sensorsMenu, "EMCON", emcon_, 3); // Mixed is a derived status, not an order.
    addSensorItems(sensorsMenu->addMenu("Fitted Sensors"));
    command(sensorsMenu, "Sensors Panel", {QKeySequence("F9"), QKeySequence("Ctrl+9")}, [this] {
        showSection(sensorSection_);
        sensorTable_->setFocus();
    });

    // Doctrine is what the side is to do, rules of engagement how it may fight.
    orders_ = new OrdersWindow(this);
    connect(orders_, &OrdersWindow::ordered, this, [this](const StrategyPacket& order) {
        if (canCommand()) sendPacket(&order, sizeof(order), "Mission order not sent");
    });
    connect(orders_, &OrdersWindow::rulesOrdered, this, &MainWindow::sendRules);
    connect(orders_, &OrdersWindow::previewChanged, this, [this](uint8_t mission, const Strategy& strategy, bool draft) {
        areaDraft_ = draft; draftMission_ = mission; draftOrders_ = strategy;
        showAreas();
    });
    connect(orders_, &OrdersWindow::pickRequested, this, [this](int which, const QString& name) {
        picking_ = which;
        plot_->setTool(MapTool::PickPoint);
        toolLabel_->setText("CLICK THE MAP: " + name.toLower() + ". Esc to cancel");
        orders_->hide(); // It would cover the map.
        plot_->setFocus();
    });
    connect(plot_, &TacticalPlotWidget::toolChanged, this, [this](MapTool tool) {
        if (tool == MapTool::Select && mineLine_.unit) // No point has come and none is asked for: called off.
            QTimer::singleShot(0, this, [this] { if (plot_->tool() == MapTool::Select) mineLine_ = {}; });
        if (tool != MapTool::Select || picking_ < 0) return;
        QTimer::singleShot(0, this, [this] { // After the point itself has arrived, or none was picked.
            picking_ = -1;
            orders_->show();
            orders_->raise();
        });
    });
    connect(plot_, &TacticalPlotWidget::pointPicked, this, [this](double x, double y) {
        if (mineLine_.unit) return minePointPicked(x, y);
        if (picking_ < 0) return;
        orders_->setPoint(picking_, x, y);
    });
    auto* doctrineMenu = menuBar()->addMenu("&Doctrine/ROE");
    advanced(doctrineMenu->menuAction());
    command(doctrineMenu, "Missions…", {QKeySequence("Ctrl+D")}, [this] {
        orders_->suggestPoint(plot_->viewCenter());
        orders_->showMissions();
        orders_->update(snapshot_, canCommand());
    });
    command(doctrineMenu, "Rules of Engagement…", {QKeySequence("Ctrl+R")}, [this] {
        orders_->suggestPoint(plot_->viewCenter());
        orders_->showRules(DoctrineScope::Side, 0);
        orders_->update(snapshot_, canCommand());
    });
    command(doctrineMenu, "Define Doctrines…", {}, [this] { DoctrineEditor(snapshot_.side_strategy.style.key, this).exec(); });
    doctrineMenu->addSeparator();
    addDoctrineItems(doctrineMenu);

    // Everything about how the map looks. Choices are kept between sessions.
    auto* mapMenu = menuBar()->addMenu("&Map");
    advanced(mapMenu->menuAction());
    auto* moveMenu = mapMenu->addMenu("Position and Zoom");
    mapCommand(moveMenu, "Center on Selected Unit", {QKeySequence("C"), QKeySequence("5")}, [this] { centerOnSelected(); });
    followAction_ = mapCommand(moveMenu, "Follow Selected Unit", {QKeySequence("F")}, [this] {
        const uint64_t id = plot_->followedId() ? 0 : selectedId_ ? selectedId_ : controlledId_;
        followUnit(id);
    });
    followAction_->setCheckable(true);
    connect(plot_, &TacticalPlotWidget::followChanged, this, [this](uint64_t id) { followAction_->setChecked(id != 0); });
    mapCommand(moveMenu, "Show All Units", {QKeySequence("Home"), QKeySequence("A")}, [this] { plot_->showAllUnits(); });
    moveMenu->addSeparator();
    mapCommand(moveMenu, "Zoom In", {QKeySequence("Z")}, [this] { plot_->zoomBy(1.25); });
    mapCommand(moveMenu, "Zoom Out", {QKeySequence("X")}, [this] { plot_->zoomBy(0.8); });
    mapCommand(moveMenu, "Pan Left", {QKeySequence("Left")}, [this] { plot_->panBy(-0.1, 0.0); });
    mapCommand(moveMenu, "Pan Right", {QKeySequence("Right")}, [this] { plot_->panBy(0.1, 0.0); });
    mapCommand(moveMenu, "Pan Up", {QKeySequence("Up")}, [this] { plot_->panBy(0.0, 0.1); });
    mapCommand(moveMenu, "Pan Down", {QKeySequence("Down")}, [this] { plot_->panBy(0.0, -0.1); });
    auto* selectMenu = mapMenu->addMenu("Select Unit");
    mapCommand(selectMenu, "Next Contact", {QKeySequence("Space")}, [this] { stepSelection(1, false); });
    mapCommand(selectMenu, "Previous Contact", {QKeySequence("Backspace")}, [this] { stepSelection(-1, false); });
    mapCommand(selectMenu, "Command Next Own Unit", {QKeySequence("U")}, [this] { stepSelection(1, true); });
    selectMenu->addSeparator();
    mapCommand(selectMenu, "Select Units with a Box", {QKeySequence("B")}, [this] {
        if (debugView_) return;
        plot_->setTool(MapTool::SelectBox);
        plot_->setFocus();
    });
    auto* measureAction = command(mapMenu, "Measure Range and Bearing", {QKeySequence("Ctrl+F")}, [this] {
        if (debugView_) return;
        plot_->setTool(MapTool::Measure);
        plot_->setFocus();
    });
    auto* overviewAction = overviewAction_ = mapMenu->addAction("Overview Map");
    overviewAction->setCheckable(true);
    plot_->setOverviewVisible(ClientSettings().value("map/overview", true).toBool());
    overviewAction->setChecked(plot_->overviewVisible());
    overviewAction->setShortcut(QKeySequence("Ctrl+M"));
    if (theme::current().classic) { // The Strategic window has it.
        classic_->setShown(true);
        plot_->setOverviewVisible(false);
        overviewAction->setEnabled(false);
    }
    connect(overviewAction, &QAction::toggled, this, [this](bool on) {
        plot_->setOverviewVisible(on);
        ClientSettings().setValue("map/overview", on);
    });

    // Esc backs out one step at a time and returns the keys to the map.
    auto* cancelAction = new QAction("Cancel", this);
    cancelAction->setShortcut(QKeySequence("Esc"));
    addAction(cancelAction);
    connect(cancelAction, &QAction::triggered, this, [this] {
        plot_->setFocus();
        if (plot_->cancelDrag() || classic_->unitMap()->cancelDrag()) return;
        if (plot_->tool() != MapTool::Select) {
            plot_->clearMeasurement();
            plot_->setTool(MapTool::Select);
        } else if (plot_->clearMeasurement()) {
        } else if (!group_.empty()) {
            setGroup({});
        } else {
            staffPanel_->dismissNewest();
        }
    });
    connect(plot_, &TacticalPlotWidget::toolChanged, this, [this](MapTool tool) {
        toolLabel_->setText(tool == MapTool::PlotCourse ? "DRAW ROUTE: click each waypoint, Backspace takes one back. Double-click, right-click, Enter or Esc to finish"
            : tool == MapTool::PlotPath ? "WEAPON PATH: click where it is to turn, then the target. Backspace takes one back. Nothing is fired yet"
            : tool == MapTool::SelectBox ? "SELECT UNITS: drag a box around them, Esc to cancel"
            : tool == MapTool::Measure ? "MEASURE: click start and end, Esc to cancel" : QString());
        toolLabel_->setVisible(tool != MapTool::Select);
    });
    connect(plot_, &TacticalPlotWidget::weaponPathPlotted, this, &MainWindow::weaponPathPlotted, Qt::QueuedConnection);
    auto* panelsMenu = new QMenu("&Panels", this);
    for (auto* group : {&lowerPanels_, &upperPanels_})
        for (QDockWidget* dock : *group) panelsMenu->addAction(dock->toggleViewAction());
    for (QDockWidget* dock : classic_->docks()) panelsMenu->addAction(dock->toggleViewAction());
    panelsMenu->addSeparator();
    mapOnlyAction_ = command(panelsMenu, "Map Only", {QKeySequence("F11"), QKeySequence("Ctrl+0")},
                             [this] { setMapOnly(mapOnlyState_.isEmpty()); });
    mapOnlyAction_->setCheckable(true);
    auto* stackAction = command(panelsMenu, "Stack All Panels", {}, [this] {
        setMapOnly(false);
        for (PanelSection* section : sections_) section->putBack();
        stackPanels();
    });
    panelsMenu->addSeparator();
    auto* staffMenu = panelsMenu->addMenu("Staff Messages");
    const ClientSettings settings;
    auto staffOption = [&](const QString& text, const QString& key, bool initially, bool StaffOptions::*field) {
        auto* action = staffMenu->addAction(text);
        action->setCheckable(true);
        staffOptions_.*field = settings.value(key, initially).toBool();
        action->setChecked(staffOptions_.*field);
        connect(action, &QAction::toggled, this, [this, key, field](bool enabled) {
            staffOptions_.*field = enabled;
            ClientSettings().setValue(key, enabled);
        });
    };
    staffOption("New Contacts", "staff/contacts", true, &StaffOptions::contacts);
    staffOption("Missiles and Own Damage", "staff/threats", true, &StaffOptions::threats);
    staffOption("Weapon Impacts", "staff/weapons", true, &StaffOptions::weapons);
    staffOption("Refused Orders", "staff/refused", true, &StaffOptions::refused);
    staffMenu->addSeparator();
    staffOption("Sound for Missiles and Own Damage", "staff/sound", false, &StaffOptions::sound);
    auto* battleSounds = staffMenu->addAction(sounds_->available() ? "Battle Sounds" : "Battle Sounds (no sound device)");
    battleSounds->setCheckable(true);
    battleSounds->setEnabled(sounds_->available());
    sounds_->enabled = settings.value("sound/battle", true).toBool();
    battleSounds->setChecked(sounds_->available() && sounds_->enabled);
    connect(battleSounds, &QAction::toggled, this, [this](bool on) {
        sounds_->enabled = on;
        ClientSettings().setValue("sound/battle", on);
    });

    auto* rangeMenu = mapMenu->addMenu("Range Rings");
    auto rangeToggle = [this, rangeMenu](const QString& text, const QString& key, bool RangeDisplayOptions::*field) {
        auto* action = rangeMenu->addAction(text);
        action->setCheckable(true);
        auto initial = plot_->rangeDisplayOptions();
        initial.*field = ClientSettings().value("map/" + key, initial.*field).toBool();
        plot_->setRangeDisplayOptions(initial);
        action->setChecked(initial.*field);
        connect(action, &QAction::toggled, this, [this, key, field](bool enabled) {
            auto options = plot_->rangeDisplayOptions();
            options.*field = enabled;
            plot_->setRangeDisplayOptions(options);
            ClientSettings().setValue("map/" + key, enabled);
        });
    };
    rangeToggle("Show Radar Ring", "ring_radar", &RangeDisplayOptions::radar);
    rangeToggle("Show Sonar Ring", "ring_sonar", &RangeDisplayOptions::sonar);
    rangeToggle("Show Gun Rings", "ring_gun", &RangeDisplayOptions::gun);
    rangeToggle("Show Missile and Torpedo Rings", "ring_weapon_limit", &RangeDisplayOptions::weapon_limit);
    rangeMenu->addSeparator();
    rangeToggle("Show Every Radar and Sonar", "ring_every_sensor", &RangeDisplayOptions::every_sensor);
    rangeToggle("Show Rings for All Own Units", "ring_all_units", &RangeDisplayOptions::all_units);
    auto* namesMenu = mapMenu->addMenu("Own Units By");
    auto* namesChoice = new QActionGroup(this);
    unitNames_ = static_cast<UnitNames>(std::clamp(ClientSettings().value("map/unit_names", 0).toInt(), 0, 2));
    for (const auto& [text, how] : {std::pair{"Name", UnitNames::Names}, std::pair{"Callsign", UnitNames::Callsigns}, std::pair{"Name and Callsign", UnitNames::Both}}) {
        auto* action = namesMenu->addAction(text);
        action->setCheckable(true);
        action->setChecked(unitNames_ == how);
        namesChoice->addAction(action);
        connect(action, &QAction::triggered, this, [this, how = how] { unitNames_ = how; ClientSettings().setValue("map/unit_names", static_cast<int>(how)); });
    }
    auto* contactDisplayMenu = mapMenu->addMenu("Contact Display");
    auto displayToggle = [this, contactDisplayMenu](const QString& text, const QString& key, bool ContactDisplayOptions::*field) {
        auto* action = contactDisplayMenu->addAction(text);
        action->setCheckable(true);
        auto initial = plot_->contactDisplayOptions();
        initial.*field = ClientSettings().value("map/" + key, initial.*field).toBool();
        plot_->setContactDisplayOptions(initial);
        action->setChecked(initial.*field);
        connect(action, &QAction::toggled, this, [this, key, field](bool enabled) {
            auto options = plot_->contactDisplayOptions();
            options.*field = enabled;
            plot_->setContactDisplayOptions(options);
            ClientSettings().setValue("map/" + key, enabled);
        });
    };
    displayToggle("Show Uncertainty Areas", "uncertainty_areas", &ContactDisplayOptions::uncertainty_areas);
    displayToggle("Show Bearing-only Contacts", "bearing_only_contacts", &ContactDisplayOptions::bearing_only_contacts);
    displayToggle("Show Contributing ESM Bearings", "contributing_bearings", &ContactDisplayOptions::contributing_bearings);
    displayToggle("Show Bearing-error Boundaries", "bearing_error_boundaries", &ContactDisplayOptions::bearing_error_boundaries);
    displayToggle("Show Course and Speed Vectors", "course_vectors", &ContactDisplayOptions::course_vectors);
    displayToggle("Show Gunfire", "gunfire", &ContactDisplayOptions::gunfire);
    displayToggle("Show Seekers of Own Weapons", "seekers", &ContactDisplayOptions::seekers);
    displayToggle("Show Lost Contacts", "lost_contacts", &ContactDisplayOptions::lost_contacts);
    displayToggle("Show Sunk Ships", "sunk_ships", &ContactDisplayOptions::sunk_ships);
    displayToggle("Show Full Details on Every Label", "full_labels", &ContactDisplayOptions::full_labels);
    // A stored number from another version must not select a missing entry.
    const auto storedChoice = [&settings](const char* key, int fallback, int count) {
        const int value = settings.value(key, fallback).toInt();
        return value >= 0 && value < count ? value : fallback;
    };
    // GR-082: lines from drones and guided weapons to the unit that controls them.
    auto* linkMenu = mapMenu->addMenu("Links");
    auto* linkGroup = new QActionGroup(linkMenu);
    const int shownLinks = storedChoice("map/link_lines", 1, 3);
    plot_->setLinkLines(static_cast<link_presentation::Lines>(shownLinks));
    for (int i = 0; i < 3; ++i) {
        QAction* action = linkMenu->addAction(QStringList{"Off", "Drones and Weapons of the Selected Unit", "All, Also Between Ships"}[i]);
        action->setCheckable(true);
        action->setChecked(i == shownLinks);
        linkGroup->addAction(action);
        connect(action, &QAction::triggered, this, [this, i] {
            plot_->setLinkLines(static_cast<link_presentation::Lines>(i));
            ClientSettings().setValue("map/link_lines", i);
        });
    }
    QAction* reference = mapMenu->addAction("Place Names and Borders");
    reference->setCheckable(true);
    reference->setChecked(settings.value("map/reference", true).toBool());
    plot_->setReference(reference->isChecked());
    connect(reference, &QAction::toggled, this, [this](bool on) {
        plot_->setReference(on);
        ClientSettings().setValue("map/reference", on);
    });
    const auto layer = [&](const char* text, const char* tip, const char* key, void (TacticalPlotWidget::*show)(bool), bool shown = true) { // GR-095.
        QAction* item = mapMenu->addAction(text);
        item->setCheckable(true);
        item->setToolTip(tip);
        item->setChecked(settings.value(key, shown).toBool());
        (plot_->*show)(item->isChecked());
        connect(item, &QAction::toggled, this, [this, key, show](bool on) {
            (plot_->*show)(on);
            ClientSettings().setValue(key, on);
        });
    };
    layer("Shipping Lanes", "Where merchant ships usually sail", "map/sea_lanes", &TacticalPlotWidget::setSeaLanes);
    layer("Military Ranges and Exercise Areas", "Ranges, where civilian ships do not belong, and exercise areas", "map/military_areas", &TacticalPlotWidget::setMilitaryAreas);
    layer("Airways and Airports", "Airways as on a chart of 2013, and airports with their runways", "map/air_routes", &TacticalPlotWidget::setAirRoutes, false); // GR-099.
    auto* gridMenu = mapMenu->addMenu("Latitude and Longitude Grid");
    auto* gridGroup = new QActionGroup(gridMenu);
    int shownGrid = settings.value("map/grid", graticule::AUTOMATIC).toInt();
    if (!graticule::valid(shownGrid)) shownGrid = graticule::AUTOMATIC;
    plot_->setGrid(shownGrid);
    std::vector<int> grids{graticule::OFF, graticule::AUTOMATIC};
    grids.insert(grids.end(), graticule::STEPS.begin(), graticule::STEPS.end());
    for (const int minutes : grids) {
        QAction* action = gridMenu->addAction(QString::fromStdString(graticule::name(minutes)));
        action->setCheckable(true);
        action->setChecked(minutes == shownGrid);
        gridGroup->addAction(action);
        connect(action, &QAction::triggered, this, [this, minutes] {
            plot_->setGrid(minutes);
            ClientSettings().setValue("map/grid", minutes);
        });
        if (minutes == graticule::AUTOMATIC) gridMenu->addSeparator();
    }
    const auto shownStyle = static_cast<MapStyle>(storedChoice("map/style", 0, 3));
    plot_->setMapStyle(shownStyle);
    auto* styleMenu = mapMenu->addMenu("Map Terrain");
    auto* styleGroup = new QActionGroup(styleMenu);
    styleGroup->setExclusive(true);
    for (const auto style : {MapStyle::Tactical, MapStyle::Topographic, MapStyle::Bathymetric}) {
        QAction* action = styleMenu->addAction(QString::fromLatin1(MapPalette::style_name(style)) +
            (style == MapStyle::Topographic ? " (Land Heights)" : style == MapStyle::Bathymetric ? " (Sea Depths)" : " (Standard)"));
        action->setCheckable(true);
        styleGroup->addAction(action);
        action->setChecked(style == shownStyle);
        connect(action, &QAction::triggered, this, [this, style]() {
            plot_->setMapStyle(style);
            ClientSettings().setValue("map/style", static_cast<int>(style));
        });
    }
    auto* symbolMenu = mapMenu->addMenu("Contact Symbols");
    auto* symbolGroup = symbolChoices_ = new QActionGroup(symbolMenu);
    symbolGroup->setExclusive(true);
    const std::pair<QString, SymbolFill> symbolChoices[] = {
        {QStringLiteral("MIL-STD-2525 Filled"), SymbolFill::Filled},
        {QStringLiteral("MIL-STD-2525 Line"), SymbolFill::Line},
        {QStringLiteral("Classic Silhouettes"), SymbolFill::Classic}
    };
    for (const auto& choice : symbolChoices) {
        QAction* action = symbolMenu->addAction(choice.first);
        action->setCheckable(true);
        symbolGroup->addAction(action);
        action->setData(static_cast<int>(choice.second));
        connect(action, &QAction::triggered, this, [this, fill = choice.second]() {
            plot_->setSymbolFill(fill);
            applyMapScheme();
            ClientSettings().setValue(theme::current().classic ? "map/classic_symbols" : "map/symbol_lines", static_cast<int>(fill));
        });
    }
    applySymbols();

    // The theme is the look of the whole client: panels, letters, windows, and the map colors that match.
    auto* themeGroup = new QActionGroup(themeMenu);
    for (const Theme& choice : theme::all()) {
        QAction* action = themeMenu->addAction(choice.name);
        action->setCheckable(true);
        themeGroup->addAction(action);
        action->setChecked(&choice == &theme::current());
        connect(action, &QAction::triggered, this, [this, &choice] { setTheme(choice); });
    }

    // The map follows the theme unless the player chooses its colors separately.
    auto* colorSchemeMenu = mapMenu->addMenu("Map Colors");
    auto* colorSchemeGroup = mapColorChoices_ = new QActionGroup(colorSchemeMenu);
    const std::pair<const char*, int> schemes[] = {{"Match UI Theme", -1},
        {"CMO Style", static_cast<int>(MapColorScheme::CmoChart)},
        {"CMO Style, Dark Land", static_cast<int>(MapColorScheme::Cmo)},
        {"Night", static_cast<int>(MapColorScheme::Night)},
        {"Harpoon Classic", static_cast<int>(MapColorScheme::Classic)},
        {"CADRG Modern Chart", static_cast<int>(MapColorScheme::CadrgModern)},
        {"CADRG Classic Chart", static_cast<int>(MapColorScheme::CadrgClassic)},
        {"Dark Blue", static_cast<int>(MapColorScheme::DefaultMap)}};
    for (const auto& [text, scheme] : schemes) {
        QAction* action = colorSchemeMenu->addAction(text);
        action->setCheckable(true);
        action->setData(scheme);
        colorSchemeGroup->addAction(action);
        connect(action, &QAction::triggered, this, [this, scheme = scheme] {
            mapScheme_ = scheme;
            applyMapScheme();
            ClientSettings().setValue(map_scheme_key(theme::current().classic), scheme);
        });
    }
    readMapScheme();
    applyMapScheme();
    QAction* reloadPalette = mapMenu->addAction("Reload Map Palette");
    connect(reloadPalette, &QAction::triggered, this, [this]() {
        QString error;
        if (!plot_->reloadMapPalette(error))
            QMessageBox::warning(this, "Map Palette", "Keeping the previous palette.\n" + error);
    });

    mapMenu->addSeparator();
    QAction* godModeAction = mapMenu->addAction("Toggle God Mode (Server Truth)");
    // A plain letter here was too easy to press by accident.
    godModeAction->setShortcut(QKeySequence("Ctrl+Shift+G"));
    godModeAction->setAutoRepeat(false);
    connect(godModeAction, &QAction::triggered, this, &MainWindow::toggleDebugView);

    advanced(menuBar()->addMenu(panelsMenu));

    // With Simple Controls one menu stands for Map and Panels. The entries are the same ones.
    auto* settingsMenu = menuBar()->addMenu("&Settings");
    simple(settingsMenu->menuAction());
    settingsMenu->addMenu(controlsMenu);
    settingsMenu->addSeparator();
    for (QMenu* menu : {themeMenu, colorSchemeMenu, styleMenu, symbolMenu, gridMenu, rangeMenu}) settingsMenu->addMenu(menu);
    settingsMenu->addAction(reference);
    settingsMenu->addAction(overviewAction_);
    settingsMenu->addSeparator();
    settingsMenu->addMenu(moveMenu);
    settingsMenu->addAction(measureAction);
    settingsMenu->addSeparator();
    auto* shownPanels = settingsMenu->addMenu("Panels");
    for (QDockWidget* dock : allPanels()) shownPanels->addAction(dock->toggleViewAction());
    settingsMenu->addMenu(staffMenu);
    settingsMenu->addAction(mapOnlyAction_);
    settingsMenu->addAction(stackAction);
    // They can stay open beside the map: by the dashed line at the top or, as macOS has none
    // in its menu bar, by the first entry.
    for (QMenu* menu : {mapMenu, settingsMenu}) {
        menu->setTearOffEnabled(true);
        for (QAction* action : menu->actions()) if (action->menu()) action->menu()->setTearOffEnabled(true);
        auto* keep = new QAction("Open in a Window", menu);
        menu->insertAction(menu->actions().first(), keep);
        menu->insertSeparator(menu->actions().at(1));
        connect(keep, &QAction::triggered, menu, [menu] {
            if (!menu->isTearOffMenuVisible()) menu->showTearOffMenu(QCursor::pos());
        });
        tornMenus_.push_back(menu);
    }

    auto* reportsMenu = menuBar()->addMenu("&Reports");
    command(reportsMenu, "Briefing", {QKeySequence("Ctrl+I")}, [this] { showBriefing(); });
    orderList_ = new OrderListWindow(this);
    command(reportsMenu, "Result", {}, [this] { showResult(); });
    command(reportsMenu, "Orders Given", {QKeySequence("Ctrl+Shift+O")}, [this] { orderList_->show(); orderList_->raise(); });
    command(reportsMenu, "Order of Battle", {QKeySequence("Ctrl+B")}, [this] {
        showPanel(unitDock_);
        unitTable_->setFocus();
    });
    command(reportsMenu, "Unit Status", {}, [this] { showPanel(commandDock_); });
    command(reportsMenu, "Contact Report", {}, [this] {
        if (selectedId_) inspectContact(selectedId_);
        else statusBar()->showMessage("Select a contact first", 3000);
    });

    auto* maintenanceMenu = menuBar()->addMenu("&Maintenance");
    advanced(maintenanceMenu->menuAction());
    command(maintenanceMenu, "Database Editor…", {QKeySequence("Ctrl+Shift+D")}, [this] { openDatabase(); });
    QAction* databaseMaintenanceAction = maintenanceMenu->addAction("Database Maintenance…");
    connect(databaseMaintenanceAction, &QAction::triggered, this, &MainWindow::showDatabaseMaintenance);

    auto* helpMenu = menuBar()->addMenu("&Help");
    if (HandbookWindow::there(client_root())) command(helpMenu, "Player's Handbook", {QKeySequence("Ctrl+?")}, [this] {
        if (!handbook_) handbook_ = new HandbookWindow(client_root(), this);
        handbook_->show(); handbook_->raise(); handbook_->activateWindow();
    });
    command(helpMenu, "Keyboard Shortcuts", {QKeySequence("Ctrl+/")}, [this] { showKeyboardShortcuts(); });
    QAction* aboutAction = helpMenu->addAction("About Harpoon-MP");
    connect(aboutAction, &QAction::triggered, this, [this]() {
        QString text = QString("Harpoon MP\n\nClient: version %1, build %2").arg(
            QString::fromStdString(ClientVersion.number), QString::fromStdString(ClientVersion.build));
        text += serverVersion_.known()
            ? QString("\nServer: version %1, build %2").arg(QString::fromStdString(serverVersion_.number),
                                                           QString::fromStdString(serverVersion_.build))
            : QString("\nServer: not known");
        text += "\n\nFree for any noncommercial purpose, under the PolyForm Noncommercial License 1.0.0. "
                "The data of others keeps its own terms: see LICENSE.md and SOURCES.md.";
        QMessageBox::about(this, "About Harpoon MP", text);
    });
    shipLabel_ = new QLabel(this); // The ship under command, whichever panel is in front.
    toolLabel_ = new QLabel(this);
    toolLabel_->setStyleSheet("font-weight: bold;");
    toolLabel_->hide();
    timeLabel_ = new QLabel(this);
    connectionLabel_ = new QLabel("Not connected", this);
    refreshVersion();
    statusBar()->addPermanentWidget(toolLabel_);
    statusBar()->addPermanentWidget(shipLabel_);
    statusBar()->addPermanentWidget(timeLabel_);
    statusBar()->addPermanentWidget(connectionLabel_);
    statusBar()->showMessage(QStringLiteral("Version ") + QStringLiteral(HARPOON_MP_VERSION) + QStringLiteral(" Qt client — waiting for server"));
    plot_->setFocus();

    const auto always = [](const TrackState*) { return true; };
    const auto moves = [](const TrackState* own) { return own && !own->is_base; };
    classic_->setCommands([this](int step) { stepTimeRate(step); }, [this](int rate) { requestTimeRate(rate); }, {
        {"Attack", "Engage the selected contact (F1)", [this] { allocateWeapons(); }, always},
        {"Speed", "Set speed (F2)", [this] { askSpeed(); }, moves},
        {"Course", "Draw a route on the map (F3)", [this] { beginPlotCourse(); }, moves},
        {"Formation", "Formation Editor (F4)", [this] { showFormation(); }, moves},
        {"Ready Air", "Ready and launch aircraft (F6)", [this] { showAirOperations(controlledId_); }, [](const TrackState* own) { return own && own->air_capacity; }},
        {"Land Air", "Return and land", [this] { orderAircraft(controlledId_, AirOrder::Return); }, [](const TrackState* own) { return own && own->has_flight && !own->returning_to; }},
        {"Sensors", "Sensors and EMCON (F9)", [this] { showSection(sensorSection_); }, always}},
        [this] { if (selectedId_) inspectContact(selectedId_); }, [this] { showPanel(commandDock_); }, [this] { centerOnSelected(); });

    setSimple(play_view::simple(settings));

    // Unknown or outdated values are ignored, which leaves the default stack.
    restoreGeometry(settings.value("layout/geometry").toByteArray());
    // Panels wait for this window: shown any earlier, popped-out ones end up behind it.
    QTimer::singleShot(0, this, [this] {
        if (theme::current().classic) stackPanels();
        restoreLayout(ClientSettings().value(layoutKey()).toByteArray());
        for (PanelSection* section : sections_) section->restoreWindow();
        doctrineSection_->setWindowShown(!simple_);
        plot_->setFocus();
    });

    // Send a typed value once it is complete (Enter, Tab or leaving the field).
    // Otherwise typing 270 would order 2, then 27, then 270.
    for (QDoubleSpinBox* field : {heading_, speed_})
        field->setKeyboardTracking(false);

    // Real-time control: every completed adjustment immediately sends the current
    // ship settings. Initial values are populated with signals blocked above.
    connect(heading_, qOverload<double>(&QDoubleSpinBox::valueChanged), this,
            [this](double) { pendingCourse_ = true; if (syncedOrders_) sendCommand(); });
    connect(speed_, qOverload<double>(&QDoubleSpinBox::valueChanged), this,
            [this](double) { pendingSpeed_ = true; if (syncedOrders_) sendCommand(); });
    connect(helm_, qOverload<int>(&QComboBox::activated), this, [this](int) {
        pendingHelm_ = static_cast<HelmMode>(helm_->currentData().toInt());
        sendCommand();
    });
    connect(pressOn_, &QCheckBox::clicked, this, [this](bool on) {
        pendingPressOn_ = on ? SwitchOrder::On : SwitchOrder::Off;
        sendCommand();
    });
    connect(elevation_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this](double value) {
        if (!syncedOrders_ || !elevation_->isEnabled()) return;
        pendingElevation_ = static_cast<float>((elevationIsDepth_ ? -value : value) / elevationUnitsPerMetre_);
        sendCommand();
    });
    connect(elevationPreset_, qOverload<int>(&QComboBox::activated), this, [this](int index) {
        const QVariant value = elevationPreset_->itemData(index);
        if (value.isValid()) elevation_->setValue(value.toDouble());
        elevationPreset_->setCurrentIndex(0);
    });
    connect(mast_, &QCheckBox::clicked, this, [this](bool raise) {
        pendingMast_ = raise ? MastOrder::Raise : MastOrder::Lower;
        sendCommand();
    });
    connect(wire_, &QCheckBox::clicked, this, [this](bool out) {
        pendingWire_ = out ? MastOrder::Raise : MastOrder::Lower;
        sendCommand();
    });
    connect(snorkel_, &QCheckBox::clicked, this, [this](bool raise) {
        pendingSnorkel_ = raise ? MastOrder::Raise : MastOrder::Lower;
        sendCommand();
    });
    connect(linkJammer_, &QCheckBox::clicked, this, [this](bool on) {
        pendingLinkJammer_ = on ? SwitchOrder::On : SwitchOrder::Off;
        sendCommand();
    });
    const auto sendJamming = [this](SwitchOrder radars, SwitchOrder chaff) { // GR-123.
        CommandPacket command{};
        command.controlled_id = controlledId_;
        command.jam_radars = radars; command.lay_chaff = chaff;
        if (const TrackState* own = findTrack(controlledId_)) {
            command.target_heading_deg = std::fmod(own->ordered_heading_deg + 360.0f, 360.0f);
            command.target_speed_kts = own->ordered_speed_kts;
        }
        sendPacket(&command, sizeof(command), "The order was not sent");
    };
    connect(radarJammer_, &QCheckBox::clicked, this, [sendJamming](bool on) { sendJamming(on ? SwitchOrder::On : SwitchOrder::Off, SwitchOrder::Preserve); });
    connect(chaffLane_, &QCheckBox::clicked, this, [sendJamming](bool on) { sendJamming(SwitchOrder::Preserve, on ? SwitchOrder::On : SwitchOrder::Off); });
    connect(emcon_, qOverload<int>(&QComboBox::currentIndexChanged), this,
            [this](int i) {
                if (syncedOrders_ && connected_ && i >= 0 && i <= 2)
                    sendCommand(0, 0, 0, emcon_order_for_mode(static_cast<EmconMode>(i)));
            });
}

void MainWindow::connectToServer() {
    sinceLost_.invalidate();
    if (!enetInitialized_ && enet_initialize() != 0) {
        connectionLabel_->setText("ENet initialization failed");
        return;
    }
    enetInitialized_ = true;
    if (!client_ && (client_ = enet_host_create(nullptr, 1, 2, 0, 0))) picture_socket::widen(client_);
    if (!client_) {
        connectionLabel_->setText("Could not create ENet client");
        return;
    }
    if (!port_) port_ = network_settings().port;
    const auto wanted = NetworkSettings::split(host_.toStdString(), port_);
    connectionLabel_->setText("Looking for " + host_ + "…");
    lookup_.start(wanted.host.empty() ? host_.toStdString() : wanted.host);
    if (lookup_.done()) finishLookup(); // An IP address needs no looking up.
}

// GR-101: a name such as game.example.org has been looked up, again for every new try, because it may have moved.
void MainWindow::finishLookup() {
    const auto wanted = NetworkSettings::split(host_.toStdString(), port_);
    auto address = lookup_.take();
    if (!address) {
        connectionLabel_->setText("Could not find the server " + host_);
        sinceLost_.start();
        emit refused(QString::fromStdString(start_game::no_such_name(wanted.host.empty() ? host_.toStdString() : wanted.host)));
        return;
    }
    address->port = wanted.port;
    peer_ = enet_host_connect(client_, &*address, 2, 0);
    if (!peer_) {
        connectionLabel_->setText("Could not start server connection");
        sinceLost_.start();
    }
    else connectionLabel_->setText(QString("Connecting to %1:%2…").arg(QString::fromStdString(wanted.host)).arg(wanted.port));
}

void MainWindow::pollNetwork() {
    if (!client_) return;
    if (lookup_.done()) finishLookup();
    // A connection is lost when the computer sleeps, or while the server restarts.
    if (!peer_ && sinceLost_.isValid() && sinceLost_.elapsed() >= RetryMs) connectToServer();
    // Nobody has read what arrives behind other windows.
    if (connected_ && lastEventSequence_ > reportedRead_ && isActiveWindow() && !(readReported_.isValid() && readReported_.elapsed() < 1000)) {
        MessagesReadPacket seen{};
        seen.sequence = reportedRead_ = lastEventSequence_;
        sendPacket(&seen, sizeof(seen), "");
        readReported_.start();
    }
    ENetEvent event{};
    while (enet_host_service(client_, &event, 0) > 0) {
        if (event.type == ENET_EVENT_TYPE_CONNECT) {
            connected_ = false;
            connectionLabel_->setText("Transport connected — awaiting side acceptance");
            QTimer::singleShot(5000, this, [this] {
                if (!connected_ && connectionLabel_->text() == "Transport connected — awaiting side acceptance")
                    connectionLabel_->setText("No join reply — check server version and connection");
            });
            sendName();
            JoinPacket join{PacketType::JoinSide, side_};
            ENetPacket* packet = enet_packet_create(&join, sizeof(join), ENET_PACKET_FLAG_RELIABLE);
            if (packet && enet_peer_send(peer_, 0, packet) != 0) enet_packet_destroy(packet);
            enet_host_flush(client_);
        } else if (event.type == ENET_EVENT_TYPE_RECEIVE) {
            if (event.packet->dataLength && event.packet->data[0] == static_cast<uint8_t>(PacketType::PackedPicture)) { // GR-101.
                const auto whole = packer_.unpack(event.packet->data, event.packet->dataLength);
                enet_packet_destroy(event.packet);
                event.packet = whole.empty() ? nullptr : enet_packet_create(whole.data(), whole.size(), 0);
                if (!event.packet) continue;
            }
            if (event.packet->dataLength == sizeof(JoinResultPacket) &&
                event.packet->data[0] == static_cast<uint8_t>(PacketType::JoinResult)) {
                JoinResultPacket reply{};
                std::memcpy(&reply, event.packet->data, sizeof(reply));
                if (reply.protocol_version != NETWORK_PROTOCOL_VERSION ||
                    reply.result == JoinResultCode::ProtocolMismatch) {
                    connected_ = false;
                    refused_ = true;
                    connectionLabel_->setText(QString::fromStdString(version_mismatch_text(ClientVersion, serverVersion_)));
                    emit refused(connectionLabel_->text());
                } else if (reply.result == JoinResultCode::Accepted && reply.side == side_) {
                    connected_ = true;
                    refused_ = false;
                    statusBar()->clearMessage();
                    debugViewAvailable_ = reply.debug_view_available == 1;
                    connectionLabel_->setText(joinedText());
                    emit joined();
                } else if (!connected_) {
                    refused_ = true;
                    connectionLabel_->setText(reply.result == JoinResultCode::Full ? "The game is full: no more players can join." : "Server rejected side selection");
                    emit refused(connectionLabel_->text());
                }
            } else if (event.packet->dataLength == sizeof(ServerVersionPacket) &&
                       event.packet->data[0] == static_cast<uint8_t>(PacketType::ServerVersion)) {
                ServerVersionPacket version{};
                std::memcpy(&version, event.packet->data, sizeof(version));
                serverVersion_ = read_version_packet(version);
                refreshVersion();
            } else if (std::string text; connected_ && decode_text(event.packet->data, event.packet->dataLength, PacketType::GameInfo, text)) {
                readGameInfo(text);
                if (nextSide_) { // This packet belongs to the old connection.
                    enet_packet_destroy(event.packet);
                    if (loader_) loader_->hide();
                    switchSide(*std::exchange(nextSide_, std::nullopt));
                    return;
                }
            } else if (std::string text; connected_ && decode_text(event.packet->data, event.packet->dataLength, PacketType::GameOver, text)) {
                readResult(text);
            } else if (std::string text; connected_ && decode_text(event.packet->data, event.packet->dataLength, PacketType::ScenarioList, text)) {
                readScenarioList(text);
            } else if (std::string text; connected_ && decode_text(event.packet->data, event.packet->dataLength, PacketType::PlayerList, text)) {
                readPlayers(text);
            } else if (std::string text; connected_ && decode_text(event.packet->data, event.packet->dataLength, PacketType::UnitCommand, text)) {
                readUnits(text);
            } else if (std::string text; connected_ && decode_text(event.packet->data, event.packet->dataLength, PacketType::OrderList, text)) {
                const auto list = nlohmann::json::parse(text, nullptr, false);
                if (list.is_object() && list.contains("game") && list["game"] == game_ && list.contains("orders")) orderList_->take(list["orders"]);
            } else if (connected_ && event.packet->dataLength > 0 &&
                       event.packet->data[0] == static_cast<uint8_t>(PacketType::WorldSnapshot)) {
                SnapshotPacket incoming{};
                if (!decode_snapshot(event.packet->data, event.packet->dataLength, incoming)) {
                    enet_packet_destroy(event.packet);
                    continue;
                }
                if (incoming.game != game_) { // Of the game before, or its description is still on the way.
                    enet_packet_destroy(event.packet);
                    continue;
                }
                incoming.recent_event[sizeof(incoming.recent_event) - 1] = 0;
                for (auto& track : incoming.tracks) {
                    track.label[sizeof(track.label) - 1] = 0;
                    track.weapon_count = std::min<uint8_t>(track.weapon_count, MAX_TRACK_WEAPONS);
                    for (auto& weapon : track.weapons)
                        weapon.name[sizeof(weapon.name) - 1] = 0;
                }
                labelUnits(incoming);
                handleSnapshot(incoming);
            } else if (connected_ && debugView_ && event.packet->dataLength > 0 &&
                       event.packet->data[0] == static_cast<uint8_t>(PacketType::DebugTruthSnapshot)) {
                SnapshotPacket truth{};
                if (decode_snapshot(event.packet->data, event.packet->dataLength, truth,
                                    PacketType::DebugTruthSnapshot) && truth.game == game_) {
                    for (auto& track : truth.tracks) track.label[sizeof(track.label) - 1] = 0;
                    plot_->setDebugTruth(truth);
                    if (classic_->shown()) classic_->unitMap()->setDebugTruth(truth);
                }
            } else if (std::vector<MapEffect> effects; connected_ && decode_effects(event.packet->data, event.packet->dataLength, game_, effects)) {
                plot_->addEffects(effects);
                if (classic_->shown()) classic_->unitMap()->addEffects(effects);
                if (!debugView_) for (const auto& effect : effects) {
                    if (effect.from_known) sounds_->play(media::gun_cue(effect));
                    sounds_->play(media::fall_cue(effect), effect.from_known ? 700 : 0); // The shells take a moment.
                }
            } else if (connected_ && event.packet->dataLength == sizeof(SideEventPacket) &&
                       event.packet->data[0] == static_cast<uint8_t>(PacketType::SideEvent)) {
                SideEventPacket incoming{};
                std::memcpy(&incoming, event.packet->data, sizeof(incoming));
                incoming.text[sizeof(incoming.text) - 1] = '\0';
                if (incoming.protocol_version == NETWORK_PROTOCOL_VERSION &&
                    incoming.sequence > lastEventSequence_) {
                    const bool unread = incoming.sequence > readUpTo_;
                    if (unread && readUpTo_ && lastEventSequence_ <= readUpTo_ && reportedRead_ == readUpTo_ && newMessagesDue_)
                        appendEvent("New since you were last here:");
                    if (unread) newMessagesDue_ = false;
                    lastEventSequence_ = incoming.sequence;
                    appendEvent(QString::fromUtf8(incoming.text));
                    if (const auto said = chat::read(incoming.text)) {
                        playersPanel_->add(*said);
                        const bool seen = playersDock_->isVisible() && !playersDock_->visibleRegion().isEmpty();
                        if (unread && !seen && QString::fromStdString(said->from) != playerName_)
                            postAlert({staff::AlertKind::Notice, 0, said->from + ": " + said->text + "\n(Ctrl+T to answer)"});
                    } else if (const auto cue = unread && !debugView_ ? media::event_cue(incoming.text) : std::nullopt) sounds_->play(*cue);
                    if (auto alert = unread && !chat::read(incoming.text) ? staff::alert_from_event(incoming.text) : std::nullopt) {
                        // Offer "Show" when the message names a held contact.
                        for (size_t i = 0; i < snapshot_.track_count && !alert->track_id; ++i) {
                            const auto& track = snapshot_.tracks[i];
                            if (track.solution != ContactSolution::Exact && track.label[0] &&
                                (alert->text + " ").find(staff::track_name(track) + " ") != std::string::npos)
                                alert->track_id = track.id;
                        }
                        postAlert(*alert);
                    }
                }
            }
            enet_packet_destroy(event.packet);
        } else if (event.type == ENET_EVENT_TYPE_DISCONNECT) {
            connected_ = false;
            peer_ = nullptr;
            if (event.data == REMOVED_BY_HOST) {
                refused_ = true;
            }
            if (game_) { // To go on with after joining again.
                lostGame_ = game_;
                lostControlledId_ = controlledId_;
                lostFollowedId_ = plot_->followedId();
            }
            serverVersion_ = {};
            refreshVersion();
            debugViewAvailable_ = false;
            players_.clear();
            playerName_.clear();
            lobby_ = {};
            refreshLobby();
            lastEventSequence_ = readUpTo_ = reportedRead_ = 0;
            host_player_ = false;
            game_ = 0;
            resetGame();
            radarEmission_->setText("Disconnected");
            if (!refused_) sinceLost_.start();
            connectionLabel_->setText(event.data == REMOVED_BY_HOST ? "Removed from the game by the host" : refused_ ? "Disconnected from server" : "Connection lost. Trying again…");
            refreshWeaponControls();
            if (event.data == REMOVED_BY_HOST) postAlert({staff::AlertKind::Notice, 0, "The host has removed you from this game."});
        }
    }
}

// An empty picture has no origin of its own, so the map stays where it was.
void MainWindow::clearSnapshot() {
    const auto latitude = snapshot_.map_center_lat, longitude = snapshot_.map_center_lon;
    snapshot_ = SnapshotPacket{};
    snapshot_.map_center_lat = latitude;
    snapshot_.map_center_lon = longitude;
}

void MainWindow::resetGame() {
    resetDebugView();
    receivedSnapshot_ = false;
    syncedOrders_ = false;
    emcon_->setEnabled(false);
    sensorTable_->setRowCount(0);
    refreshUnitCard(nullptr);
    clearSnapshot();
    history_.clear();
    pictureDiagnostics_.clear();
    pictureWatch_.reset();
    hullWatch_.clear(); launchWatch_.clear();
    staffPanel_->clear();
    orderList_->clear();
    commanders_.clear(); refusedUntil_.clear();
    takeover_->show(std::vector<TakeoverRequest::Ask>{});
    selectedId_ = controlledId_ = 0;
    group_.clear(); groupSaved_ = false;
    if (formation_) formation_->close();
    plot_->setGroup({});
    plot_->clearEffects();
    plot_->clearMeasurement();
    plot_->setTool(MapTool::Select);
    plot_->setFollowedId(0);
    plot_->setSelectedId(0);
    timeLabel_->clear();
    shipLabel_->clear();
    plot_->setControlledId(0);
    plot_->setAreas({});
    plot_->setWorldState(snapshot_, history_);
    orders_->restart();
    areaDraft_ = false;
    refreshUnitList();
    refreshWeaponControls();
}

// Leaves the server and joins it again on the other side.
void MainWindow::switchSide(Side side) {
    if (side == side_) return;
    if (peer_) enet_peer_disconnect_now(peer_, 0);
    peer_ = nullptr;
    connected_ = false;
    lastEventSequence_ = 0;
    game_ = lostGame_ = 0;
    refused_ = false;
    showAllDue_ = true;
    side_ = side;
    resetGame();
    eventLog_->clear();
    refreshVersion();
    if (loader_) loader_->setSide(side);
    connectToServer();
}

void MainWindow::readGameInfo(const std::string& text) {
    const auto info = nlohmann::json::parse(text, nullptr, false);
    if (!info.is_object()) return;
    const auto word = [&](const char* key) {
        return info.contains(key) && info[key].is_string() ? QString::fromStdString(info[key].get<std::string>()) : QString();
    };
    const uint16_t game = info.contains("game") && info["game"].is_number_unsigned() ? info["game"].get<uint16_t>() : 0;
    if (game != game_ && game_ != 0) { // Another scenario has started.
        resetGame();
        showAllDue_ = true;
    }
    // Back in the game that was lost: the view and the unit under command stay.
    const uint16_t lost = std::exchange(lostGame_, uint16_t{0});
    const bool resumed = lost && lost == game && word("file") == scenarioFile_;
    const bool begins = game != game_ && !resumed; // Not when the same game only sends its facts again.
    if (lost) { eventLog_->clear(); playersPanel_->clearChat(); } // The server sends its history again.
    if (resumed) {
        controlledId_ = lostControlledId_;
        plot_->setFollowedId(lostFollowedId_);
    } else if (lost) showAllDue_ = true;
    game_ = game;
    readUpTo_ = reportedRead_ = info.contains("read") && info["read"].is_number_unsigned() ? info["read"].get<uint64_t>() : 0;
    newMessagesDue_ = true;
    host_player_ = info.contains("host") && info["host"].is_boolean() && info["host"].get<bool>();
    scenarioFile_ = word("file");
    scenarioTitle_ = word("title");
    scenarioDescription_ = word("description");
    briefing_ = word("briefing");
    objectives_.clear(); // GR-112.
    if (info.contains("objectives") && info["objectives"].is_array())
        for (const auto& o : info["objectives"]) {
            if (!o.is_object() || !o.contains("text") || !o["text"].is_string()) continue;
            const int points = o.value("points", 0);
            objectives_ << QString::fromStdString(o["text"].get<std::string>()) + (o.value("decides", false) ? " (decides the game)" : "") + (points > 0 ? QString(" (%1 points)").arg(points) : QString());
        }
    limitSec_ = info.contains("limit_min") && info["limit_min"].is_number() ? info["limit_min"].get<double>() * 60.0 : 0.0;
    result_ = nullptr;
    if (resultWindow_) resultWindow_->close();
    playStyles_.clear(); // GR-104.
    if (info.contains("styles") && info["styles"].is_object())
        for (const char* side : {"BLUE", "RED"})
            if (info["styles"].contains(side) && info["styles"][side].is_string() && !info["styles"][side].get<std::string>().empty())
                playStyles_ += (playStyles_.isEmpty() ? "" : ", ") + QString(side) + " " + QString::fromStdString(player_name::tidy(info["styles"][side].get<std::string>()));
    playersPanel_->setStyles(playStyles_);
    briefingDue_ = !resumed && (!briefing_.isEmpty() || !objectives_.isEmpty());
    if (briefingWindow_ && !resumed) briefingWindow_->hide();
    appendEvent("Scenario: " + scenarioTitle_ + (playStyles_.isEmpty() ? QString() : ". Play styles: " + playStyles_));
    if (begins) {
        const ClientSettings settings;
        setSimple(play_view::starts_simple(settings, scenarioFile_));
        if (simple_ && !play_view::simple(settings))
            appendEvent("Tutorials start with Simple Controls. Game > Advanced Controls shows everything.");
    }
    refreshVersion();
}

static std::string game_length(double seconds) {
    const long minutes = std::lround(seconds / 60.0);
    return minutes < 60 ? std::to_string(minutes) + " min" : std::to_string(minutes / 60) + " h" + (minutes % 60 ? " " + std::to_string(minutes % 60) + " min" : "");
}

void MainWindow::readResult(const std::string& text) {
    const auto result = nlohmann::json::parse(text, nullptr, false);
    if (!result.is_object() || !result.contains("headline")) return;
    result_ = result;
    showResult();
}

void MainWindow::showResult() {
    if (!result_.is_object()) return void(statusBar()->showMessage(limitSec_ > 0.0 || !objectives_.isEmpty() ? "The game is not over yet" : "This game has no time limit and no objectives, so nobody wins it", 5000));
    const auto word = [](const nlohmann::json& j, const char* key) { return j.contains(key) && j[key].is_string() ? QString::fromStdString(j[key].get<std::string>()).toHtmlEscaped() : QString(); };
    const auto number = [](const nlohmann::json& j, const char* key) { return j.contains(key) && j[key].is_number() ? j[key].get<double>() : 0.0; };
    QString html = "<h2>" + word(result_, "headline") + "</h2><p>After " + QString::fromStdString(game_length(number(result_, "at_sec"))) + ": " + word(result_, "reason") + ".</p>";
    html += QString("<table cellpadding='4'><tr><td><b>BLUE</b></td><td align='right'>%1 points</td></tr><tr><td><b>RED</b></td><td align='right'>%2 points</td></tr></table>").arg(number(result_, "blue")).arg(number(result_, "red"));
    for (const char* side : {"BLUE", "RED", "NEUTRAL"}) {
        QString goals, losses;
        if (result_.contains("objectives") && result_["objectives"].is_array())
            for (const auto& o : result_["objectives"]) if (o.is_object() && word(o, "side") == side)
                goals += QString("<li>%1: <b>%2</b>%3</li>").arg(word(o, "text"), o.value("met", false) ? "done" : "not done", number(o, "points") > 0 && o.value("met", false) ? QString(", %1 points").arg(number(o, "points")) : QString());
        if (result_.contains("losses") && result_["losses"].is_array())
            for (const auto& l : result_["losses"]) if (l.is_object() && word(l, "side") == side)
                losses += QString("<li>%1 (%2)%3</li>").arg(word(l, "name"), word(l, "class"), QLatin1String(side) == QLatin1String("NEUTRAL") ? QString() : QString(", %1 points").arg(number(l, "points")));
        if (goals.isEmpty() && losses.isEmpty() && QLatin1String(side) == QLatin1String("NEUTRAL")) continue;
        html += QString("<h3>%1</h3>").arg(side);
        if (!goals.isEmpty()) html += "<p>Objectives</p><ul>" + goals + "</ul>";
        html += losses.isEmpty() ? QString("<p>No losses</p>") : "<p>Lost</p><ul>" + losses + "</ul>";
    }
    if (!resultWindow_) {
        resultWindow_ = new QDialog(this);
        resultWindow_->setAttribute(Qt::WA_DeleteOnClose);
        resultWindow_->setWindowTitle("Result");
        resultWindow_->resize(460, 520);
        auto* column = new QVBoxLayout(resultWindow_);
        auto* browser = new QTextBrowser(resultWindow_);
        browser->setObjectName("Result");
        column->addWidget(browser);
        auto* note = new QLabel("The game stands still. Any player can let it go on with \"Go On\"; the result stays as it is.", resultWindow_);
        note->setWordWrap(true);
        column->addWidget(note);
        auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, resultWindow_);
        connect(buttons, &QDialogButtonBox::rejected, resultWindow_, &QDialog::close);
        column->addWidget(buttons);
    }
    resultWindow_->findChild<QTextBrowser*>("Result")->setHtml(html);
    resultWindow_->show();
    resultWindow_->raise();
}

void MainWindow::showBriefing() {
    if (!briefingWindow_) {
        briefingWindow_ = new QDialog(this);
        briefingWindow_->resize(520, 420);
        auto* layout = new QVBoxLayout(briefingWindow_);
        auto* browser = new QTextBrowser(briefingWindow_);
        browser->setObjectName("Briefing");
        layout->addWidget(browser);
        auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, briefingWindow_);
        connect(buttons, &QDialogButtonBox::rejected, briefingWindow_, &QDialog::hide);
        layout->addWidget(buttons);
    }
    const auto paragraph = [](const QString& text) { return "<p>" + text.toHtmlEscaped().replace("\n", "<br>") + "</p>"; };
    QString html = "<h2>" + scenarioTitle_.toHtmlEscaped() + "</h2>" + paragraph(scenarioDescription_);
    html += QString("<h3>Orders for %1</h3>").arg(player_side_name(side_)) +
        paragraph(briefing_.isEmpty() ? QString("There is no briefing for this side.") : briefing_);
    if (!objectives_.isEmpty()) {
        html += "<h3>Objectives</h3><ul>";
        for (const auto& o : objectives_) html += "<li>" + o.toHtmlEscaped() + "</li>";
        html += "</ul>";
    }
    if (limitSec_ > 0.0) html += "<p><b>The game ends</b> after " + QString::fromStdString(game_length(limitSec_)) + " of game time.</p>";
    if (!playStyles_.isEmpty()) html += "<p><b>Play styles:</b> " + playStyles_.toHtmlEscaped() + "</p>";
    if (const auto& orders = snapshot_.side_strategy; !game_strategy::nothing_ordered(orders))
        html += QString("<p><b>Doctrine: %1.</b> %2%3</p>").arg(QString::fromUtf8(orders.style.name).toHtmlEscaped(),
            QString::fromStdString(game_strategy::explain(orders.style)).toHtmlEscaped(), game_strategy::bounded(orders) ? " The area is shown on the map." : "");
    for (const auto& mission : snapshot_.missions) {
        QStringList units;
        for (size_t i = 0; i < snapshot_.track_count; ++i)
            if (snapshot_.tracks[i].solution == ContactSolution::Exact && snapshot_.tracks[i].mission == mission.id) units << QString::fromUtf8(snapshot_.tracks[i].label);
        html += QString("<p><b>Mission: %1 (%2).</b> %3<br>Units: %4</p>").arg(QString::fromUtf8(mission.name).toHtmlEscaped(), QString::fromUtf8(mission.orders.style.name).toHtmlEscaped(),
            QString::fromStdString(game_strategy::explain(mission.orders.style)).toHtmlEscaped(), units.isEmpty() ? QString("none") : units.join(", ").toHtmlEscaped());
    }
    briefingWindow_->setWindowTitle("Briefing");
    briefingWindow_->findChild<QTextBrowser*>("Briefing")->setHtml(html);
    briefingWindow_->show();
    briefingWindow_->raise();
}

void MainWindow::requestScenario(ScenarioAction action, const QString& file) {
    ScenarioRequestPacket request{};
    request.action = action;
    const QByteArray name = file.toUtf8();
    if (name.size() >= static_cast<int>(sizeof(request.file))) {
        statusBar()->showMessage("The scenario's file name is too long", 5000);
        return;
    }
    std::memcpy(request.file, name.constData(), static_cast<size_t>(name.size()));
    if (loader_ && action == ScenarioAction::Load) for (int i = 0; i < 2; ++i) std::snprintf(request.styles[i], sizeof(request.styles[i]), "%s", loader_->style(i).toUtf8().constData());
    if (!sendPacket(&request, sizeof(request), "Not connected to a server")) nextSide_.reset();
}

void MainWindow::openLoader() {
    if (!loader_) {
        loader_ = new ScenarioLoader(side_, this);
        connect(loader_, &ScenarioLoader::playRequested, this, [this](const QString& file, Side side) {
            nextSide_ = side == side_ ? std::nullopt : std::optional<Side>(side);
            requestScenario(ScenarioAction::Load, file);
        });
        connect(loader_, &ScenarioLoader::editRequested, this, [this](const QString& file) { openEditor(file.isEmpty() ? "new" : file); });
    }
    loader_->setSide(side_);
    loader_->setCanEdit(!simple_);
    // Files on this computer can be edited even without a server to play them on.
    loader_->setScenarios(scenario_files::list(ScenarioEditor::dataRoot()), scenarioFile_, false,
        connected_ ? "Asking the server…" : "Not connected to a server: scenarios can be edited, not played.");
    loader_->show();
    loader_->raise();
    if (connected_) requestScenario(ScenarioAction::List);
}

void MainWindow::readScenarioList(const std::string& text) {
    const auto answer = nlohmann::json::parse(text, nullptr, false);
    if (!answer.is_object() || !answer.contains("scenarios") || !answer["scenarios"].is_array()) return;
    const QString problem = answer.contains("error") && answer["error"].is_string() ? QString::fromStdString(answer["error"].get<std::string>()) : QString();
    if (!problem.isEmpty()) nextSide_.reset();
    const bool loaded = answer.contains("loaded") && answer["loaded"] == true;
    if (loader_) {
        if (loaded) loader_->hide();
        if (answer.contains("play_styles")) loader_->setStyles(answer["play_styles"], answer.value("playing_styles", nlohmann::json()));
        if (!answer["scenarios"].empty()) loader_->setScenarios(answer["scenarios"], scenarioFile_, host_player_, problem);
        else loader_->setStatus(problem);
    }
    if (!problem.isEmpty() && (!loader_ || !loader_->isVisible())) QMessageBox::warning(this, "Scenario", "The scenario was not started.\n\n" + problem);
}

void MainWindow::openEditor(const QString& file) {
    if (!editor_) {
        editor_ = new ScenarioEditor(this);
        editor_->setMapScheme(mapScheme_ >= 0 ? static_cast<MapColorScheme>(mapScheme_) : theme::current().chart);
        connect(editor_, &ScenarioEditor::playRequested, this, [this](const QString& saved) {
            nextSide_.reset();
            requestScenario(ScenarioAction::Load, saved);
            raise();
            activateWindow();
        });
    }
    if (!file.isEmpty()) editor_->openFile(file);
    editor_->setCanPlay(connected_ && host_player_);
    editor_->show();
    editor_->raise();
    editor_->activateWindow();
}

// The records on this computer. A running game keeps the data it started with.
void MainWindow::openDatabase() {
    try {
        if (!database_) {
            database_ = new DatabaseEditor(ScenarioEditor::dataRoot(), this);
            connect(database_, &DatabaseEditor::saved, this, [this] { if (editor_) editor_->readPlatforms(); });
            connect(database_, &DatabaseEditor::picturesChanged, this, [this] {
                pictures_.load(player_folder::of(client_root()) / "images", client_root() / "database" / "images");
                shownPicture_ = "?"; // Whatever is shown, look again.
                refreshInspector();
            });
        }
        database_->bringUp();
    } catch (const std::exception& problem) { QMessageBox::warning(this, "Database Editor", QString::fromUtf8(problem.what())); }
}

// Own orders on the map; a draft is shown until it is ordered or dropped.
void MainWindow::showAreas() {
    std::vector<MapArea> areas;
    const auto add = [&](uint8_t id, const Strategy& ordered, const char* name) {
        const bool draft = areaDraft_ && draftMission_ == id;
        const Strategy& orders = draft ? draftOrders_ : ordered;
        if (game_strategy::bounded(orders))
            areas.push_back({orders, draft ? theme::current().unknown : theme::current().friendly,
                QString::fromUtf8(id ? name : orders.style.name) + (draft ? " (not ordered yet)" : "")});
    };
    add(0, snapshot_.side_strategy, "");
    for (const auto& mission : snapshot_.missions) add(mission.id, mission.orders, mission.name);
    plot_->setAreas(std::move(areas));
}

void MainWindow::resetDebugView() {
    debugView_ = false;
    plot_->setDebugView(false);
    for (QDockWidget* dock : lowerPanels_) dock->widget()->setEnabled(true);
    for (PanelSection* section : sections_) section->content()->setEnabled(true); // Also when popped out.
    syncedOrders_ = false;
    refreshWeaponControls();
}

void MainWindow::toggleDebugView() {
    if (!connected_ || !peer_ || !debugViewAvailable_) {
        statusBar()->showMessage("God mode unavailable: start server with --debug-view", 5000);
        return;
    }
    DebugViewRequestPacket request{};
    request.enabled = debugView_ ? 0 : 1;
    ENetPacket* packet = enet_packet_create(&request, sizeof(request), ENET_PACKET_FLAG_RELIABLE);
    if (!packet || enet_peer_send(peer_, 0, packet) != 0) {
        if (packet) enet_packet_destroy(packet);
        statusBar()->showMessage("God mode request failed", 3000);
        return;
    }
    enet_host_flush(client_);
    if (request.enabled) {
        debugView_ = true;
        plot_->setTool(MapTool::Select);
        plot_->clearMeasurement();
        plot_->setDebugView(true);
        staffPanel_->clear();
        refreshUnitList();
        for (QDockWidget* dock : lowerPanels_) dock->widget()->setEnabled(false);
        for (PanelSection* section : sections_) section->content()->setEnabled(false);
        refreshWeaponControls();
    } else {
        resetDebugView();
    }
}

void MainWindow::handleSnapshot(const SnapshotPacket& incoming) {
    if (!snapshot_matches_viewer(incoming, side_)) {
        std::fprintf(stderr, "Rejected snapshot with foreign exact tracks for %s player\n",
                     player_side_name(side_));
        clearSnapshot();
        history_.clear();
        receivedSnapshot_ = false;
        syncedOrders_ = false;
        selectedId_ = controlledId_ = 0;
        pictureDiagnostics_.clear();
        plot_->setControlledId(0);
        plot_->setSelectedId(0);
        plot_->setWorldState(snapshot_, history_);
        weaponTable_->setRowCount(0);
        sensorTable_->setRowCount(0);
        refreshUnitCard(nullptr);
        inspectorText_->setText("Contact picture rejected.");
        emcon_->setEnabled(false);
        radarEmission_->setText("Snapshot side mismatch");
        refreshWeaponControls();
        connectionLabel_->setText("Snapshot side mismatch — contact picture rejected");
        return;
    }
    if (receivedSnapshot_ && incoming.sim_time_sec < snapshot_.sim_time_sec) return;
    snapshot_ = incoming;
    if (const auto line = pictureDiagnostics_.sample(snapshot_); !line.empty())
        std::fprintf(stderr, "[PICTURE RX %s] %s\n", player_side_name(side_), line.c_str());
    history_.update(snapshot_);
    receivedSnapshot_ = true;
    connectionLabel_->setText(joinedText());
    plot_->setWorldState(snapshot_, history_);
    for (const auto& alert : pictureWatch_.update(snapshot_)) postAlert(alert);
    if (hullWatch_.update(snapshot_) && !debugView_) sounds_->play(media::Cue::Explosion);
    const auto launches = launchWatch_.update(snapshot_);
    if (!debugView_) for (const auto cue : launches) sounds_->play(cue);
    staffPanel_->updateThreats(staff::inbound_threats(snapshot_));
    showAreas();
    orders_->update(snapshot_, canCommand());
    if (std::exchange(showAllDue_, false)) plot_->showAllUnits(6.0); // Some sea around them.
    if (std::exchange(briefingDue_, false)) showBriefing();

    // Keep a stable controlled platform. Selecting another friendly ship
    // changes both the command panel and the inventory shown here.
    const auto previousControlledId = controlledId_;
    const TrackState* controlled = controlledId_ ? findTrack(controlledId_) : nullptr;
    if (!controlled || controlled->solution != ContactSolution::Exact || controlled->is_missile) {
        controlled = nullptr;
        for (size_t i = 0; i < snapshot_.track_count; ++i) {
            const auto& candidate = snapshot_.tracks[i];
            if (candidate.solution == ContactSolution::Exact && !candidate.is_missile) {
                controlledId_ = candidate.id;
                controlled = &candidate;
                break;
            }
        }
    }

    if (!controlled) controlledId_ = 0;
    plot_->setControlledId(controlledId_);
    if (!controlled || controlledId_ != previousControlledId) syncedOrders_ = false;
    // Reconcile the visible table with the controlled platform inventory.
    if (controlled) {
        const auto& own = *controlled;

        int previousId = -1;
        if (weaponTable_->currentRow() >= 0 && weaponTable_->item(weaponTable_->currentRow(), 0))
            previousId = weaponTable_->item(weaponTable_->currentRow(), 0)->data(Qt::UserRole).toInt();

        // Group by physical inventory category, independent of catalogue order.
        auto categoryOrder = [](uint8_t type) {
            return type == 2 || type == 6 ? 0 : type == 4 ? 2 : type == 5 ? 3 : 1;
        };
        std::vector<const WeaponState*> ordered;
        ordered.reserve(own.weapon_count);
        for (uint8_t w = 0; w < own.weapon_count; ++w) ordered.push_back(&own.weapons[w]);
        std::stable_sort(ordered.begin(), ordered.end(), [&](const auto* a, const auto* b) {
            return categoryOrder(a->weapon_type) < categoryOrder(b->weapon_type);
        });
        // GR-036: how far to turn before the weapon bears on the selected contact.
        const TrackState* aimed = selectedId_ ? findTrack(selectedId_) : nullptr;
        if (aimed && aimed->solution == ContactSolution::Exact) aimed = nullptr;
        const auto weaponStatus = [&](const WeaponState& weapon) -> QString {
            if (weapon.weapon_type == 5) return "Defensive";
            if (weapon.weapon_type == 3) return "No data";
            if (weapon.weapon_type == 6) return weapon.ammo ? "By the crew" : "Empty";
            if (weapon.in_tubes && weapon.ammo && !weapon.tubes_loaded) // GR-114.
                return weapon.tube_ready_sec > 0.0f ? QString("Loading, %1:%2").arg(static_cast<int>(weapon.tube_ready_sec) / 60).arg(static_cast<int>(weapon.tube_ready_sec) % 60, 2, 10, QChar('0')) : QString("In no tube");
            if (!weapon.ready || !weapon.ammo) return "Not ready";
            const int turn = aimed ? qRound(turn_to_fire(own, weapon, *aimed)) : 0;
            return turn == 0 ? (weapon.in_tubes ? QString("%1 in tubes").arg(weapon.tubes_loaded) : QString("Ready")) : QString("Turn %1\u00b0 %2").arg(std::abs(turn)).arg(turn < 0 ? "port" : "stbd");
        };
        int desiredRows = static_cast<int>(ordered.size());
        for (int i = 0; i < static_cast<int>(ordered.size()); ++i)
            if (i == 0 || categoryOrder(ordered[i]->weapon_type) != categoryOrder(ordered[i-1]->weapon_type))
                ++desiredRows;
        bool rebuild = weaponTable_->rowCount() != desiredRows;
        int compareRow = 0;
        int previousCategory = -1;
        for (const auto* weapon : ordered) {
            const int category = categoryOrder(weapon->weapon_type);
            if (category != previousCategory) { ++compareRow; previousCategory = category; }
            const auto* nameItem = weaponTable_->item(compareRow, 0);
            const auto* magazineItem = weaponTable_->item(compareRow, 1);
            const auto* rangeItem = weaponTable_->item(compareRow, 2);
            const auto* statusItem = weaponTable_->item(compareRow, 3);
            const QString status = weaponStatus(*weapon);
            const QString magazine = weapon->max_ammo > 0
                ? QString("%1/%2").arg(weapon->ammo).arg(weapon->max_ammo)
                : QString("—");
            rebuild = rebuild || !nameItem || !magazineItem || !rangeItem || !statusItem ||
                nameItem->data(Qt::UserRole).toUInt() != weapon->weapon_id ||
                nameItem->text() != QString::fromUtf8(weapon->name) ||
                magazineItem->text() != magazine ||
                rangeItem->text() != weaponRangeText(*weapon) ||
                statusItem->text() != status;
            ++compareRow;
        }

        if (rebuild) {
            const QSignalBlocker blocker(weaponTable_);
            weaponTable_->setRowCount(desiredRows);
            weaponTable_->clearSpans();
            int row = 0;
            previousCategory = -1;
            for (const auto* weaponPtr : ordered) {
                const auto& weapon = *weaponPtr;
                const int category = categoryOrder(weapon.weapon_type);
                if (category != previousCategory) {
                    previousCategory = category;
                    const QString heading = category == 0 ? "GUNS" : category == 1 ? "MISSILES" : category == 2 ? "TORPEDOES" : "COUNTERMEASURES";
                    auto* group = new QTableWidgetItem(heading);
                    group->setFlags(Qt::ItemIsEnabled);
                    group->setBackground(theme::current().raised);
                    group->setForeground(theme::current().text);
                    weaponTable_->setItem(row, 0, group);
                    for (int col = 1; col < 4; ++col) {
                        auto* blank = new QTableWidgetItem();
                        blank->setFlags(Qt::ItemIsEnabled);
                        weaponTable_->setItem(row, col, blank);
                    }
                    weaponTable_->setSpan(row, 0, 1, 4);
                    ++row;
                }
                auto* nameItem = new QTableWidgetItem(QString::fromUtf8(weapon.name));
                nameItem->setData(Qt::UserRole, weapon.weapon_id);
                const bool unavailable = weapon.weapon_type == 3 || weapon.weapon_type == 5 || weapon.weapon_type == 6;
                nameItem->setToolTip(nameItem->text()); // Long names are cut short in a narrow panel.
                if (unavailable)
                    nameItem->setToolTip(weapon.weapon_type == 5
                        ? "Defensive store retained separately from weapon employment."
                        : weapon.weapon_type == 6 ? "The crew fires it by itself in a dogfight. The pilot can be ordered to strafe a ship or base with a fixed gun."
                        : "Carried aboard; its catalogue record has no usable range, speed or damage.");
                else if (weapon.limit == WeaponLimit::Damaged)
                    nameItem->setToolTip("Out of action");
                else if (!weapon.ready || weapon.ammo == 0)
                    nameItem->setToolTip("Unavailable, empty, or reloading");
                weaponTable_->setItem(row, 0, nameItem);
                weaponTable_->setItem(row, 1,
                    new QTableWidgetItem(weapon.max_ammo > 0
                        ? QString("%1/%2").arg(weapon.ammo).arg(weapon.max_ammo)
                        : QString("—")));
                auto* rangeItem = new QTableWidgetItem(weaponRangeText(weapon));
                if (rangeItem->text().contains('/')) rangeItem->setToolTip("Against aircraft and missiles / against ships");
                weaponTable_->setItem(row, 2, rangeItem);
                const QString status = weaponStatus(weapon);
                auto* statusItem = new QTableWidgetItem(status);
                if (status.startsWith("Turn")) statusItem->setToolTip("The ship's structure masks this weapon. Turn this far to fire at the selected contact.");
                weaponTable_->setItem(row, 3, statusItem);
                ++row;
            }
            int restoreRow = -1;
            for (int candidate = 0; candidate < weaponTable_->rowCount(); ++candidate) {
                if (weaponTable_->item(candidate, 0)->data(Qt::UserRole).toUInt() == previousId) {
                    restoreRow = candidate;
                    break;
                }
            }
            if (restoreRow >= 0) weaponTable_->selectRow(restoreRow);
            else {
                for (int candidate = 0; candidate < weaponTable_->rowCount(); ++candidate)
                    if (weaponTable_->item(candidate, 0)->data(Qt::UserRole).isValid()) {
                        weaponTable_->selectRow(candidate); break;
                    }
            }
        }
    }
    if (controlled) {
        const auto& own = *controlled;
        bool rebuild = sensorTable_->rowCount() != own.sensor_count;
        for (uint8_t i = 0; !rebuild && i < own.sensor_count; ++i) {
            const auto* item = sensorTable_->item(i, 0);
            rebuild = !item || item->data(Qt::UserRole).toUInt() != own.sensors[i].sensor_id ||
                item->text() != QString::fromUtf8(own.sensors[i].name);
        }
        if (rebuild) {
            sensorTable_->setRowCount(own.sensor_count);
            for (uint8_t i = 0; i < own.sensor_count; ++i) {
                const auto& sensor = own.sensors[i];
                auto* name = new QTableWidgetItem(QString::fromUtf8(sensor.name)); name->setData(Qt::UserRole, sensor.sensor_id);
                name->setToolTip(QString("<span>%1</span>").arg(QString::fromUtf8(sensor.name).toHtmlEscaped()));
                sensorTable_->setItem(i, 0, name);
                sensorTable_->setItem(i, 1, new QTableWidgetItem(sensor.family == SensorFamily::Radar ? "Radar" : sensor.family == SensorFamily::Sonar ? "Sonar" : sensor.family == SensorFamily::Jammer ? "Jammer" : "ESM"));
                auto* button = new QPushButton(sensorTable_); sensorTable_->setCellWidget(i, 2, button);
                const uint32_t id = sensor.sensor_id; const SensorFamily family = sensor.family;
                connect(button, &QPushButton::clicked, this, [this, id, family] {
                    if (!syncedOrders_ || !connected_ || family == SensorFamily::ESM || family == SensorFamily::Jammer) return;
                    const TrackState* current = findTrack(controlledId_); if (!current) return;
                    for (uint8_t n = 0; n < current->sensor_count; ++n) {
                        const auto& item = current->sensors[n]; if (item.sensor_id != id || item.family != family) continue;
                        const EmconMode next = item.mode == EmconMode::Active ? EmconMode::Passive : item.mode == EmconMode::Passive ? EmconMode::Intermittent : EmconMode::Active;
                        sendCommand(0, 0, 0, EmconModeOrder::Preserve, family, id, next); break;
                    }
                });
            }
        }
        for (uint8_t i = 0; i < own.sensor_count; ++i) {
            const auto& sensor = own.sensors[i]; auto* button = qobject_cast<QPushButton*>(sensorTable_->cellWidget(i, 2)); if (!button) continue;
            button->setEnabled(!debugView_ && sensor.controllable && connected_ && syncedOrders_);
            button->setToolTip(QString("Sensor ID: %1 | %2. %3")
                .arg(sensor.sensor_id)
                .arg(sensor.emitting ? "Transmitting" : "Not transmitting")
                .arg(sensor.controllable ? "Click for Passive, Intermittent or Active" : "Read only"));
            if (sensor.family == SensorFamily::Jammer) { // GR-085.
                button->setText(sensor.emitting ? "JAMMING" : sensor.mode == EmconMode::Active ? "READY" : "OFF");
                button->setToolTip("Switches itself on when a missile locks on to the ship. Off without power or with missile defense on Hold.");
                button->setStyleSheet(sensor.emitting ? theme::stateActive() : theme::stateFixed());
            }
            else if (!sensor.controllable) { button->setText(sensor.family == SensorFamily::Radar ? "UNAVAILABLE" : "PASSIVE"); button->setStyleSheet(theme::stateFixed()); }
            else if (sensor.range_left < 95 && sensor.emitting) { button->setText(QString("JAMMED, %1%").arg(sensor.range_left)); button->setStyleSheet(theme::stateIntermittent()); button->setToolTip("Noise from a jammer leaves this much of its range, and much less in the direction of the jammer. " + button->toolTip()); } // GR-123.
            else if (sensor.mode == EmconMode::Active) { button->setText("ACTIVE"); button->setStyleSheet(theme::stateActive()); }
            else if (sensor.mode == EmconMode::Intermittent) { button->setText("INTERMITTENT"); button->setStyleSheet(theme::stateIntermittent()); }
            else { button->setText("PASSIVE"); button->setStyleSheet(theme::statePassive()); }
        }
    } else {
        sensorTable_->setRowCount(0);
    }
    fit_table(weaponTable_);
    fit_table(sensorTable_);
    refreshWeaponControls();

    if (!syncedOrders_) {
        for (size_t i = 0; i < snapshot_.track_count; ++i) {
            const auto& t = snapshot_.tracks[i];
            if (t.id == controlledId_ && t.solution == ContactSolution::Exact && !t.is_missile) {
                const QSignalBlocker b1(heading_);
                const QSignalBlocker b2(speed_);
                const QSignalBlocker b3(emcon_);
                heading_->setValue(t.ordered_heading_deg);
                speed_->setRange(staff::slowest_order_kts(t), t.max_speed_kts);
                speed_->setValue(t.ordered_speed_kts);
                helm_->setEnabled(!t.is_aircraft);
                configureElevation(t);
                emcon_->setCurrentIndex(static_cast<int>(t.radar_emcon));
                syncedOrders_ = true;
                break;
            }
        }
    }

    // Show the orders the server is carrying out: it holds them to what the ship
    // can do. Not until an order has had time to arrive, nor while one is typed.
    if (controlled && syncedOrders_ && (!lastOrder_.isValid() || lastOrder_.elapsed() > 1500)) {
        const auto follow = [](QDoubleSpinBox* box, double value) {
            if (box->hasFocus() || std::abs(box->value() - value) < 0.05) return;
            const QSignalBlocker blocker(box);
            box->setValue(value);
        };
        follow(heading_, controlled->ordered_heading_deg);
        follow(speed_, controlled->ordered_speed_kts);
        if (!helm_->hasFocus() || controlled->helm == HelmMode::Standard)
            helm_->setCurrentIndex(std::max(0, helm_->findData(static_cast<int>(controlled->helm))));
        pressOn_->setChecked(controlled->press_on);
        pressOn_->setEnabled(controlled->press_on || controlled->sea_limited);
    }
    refreshElevation(controlled);
    refreshFlight(controlled);
    if (airOperations_) airOperations_->update(snapshot_, canCommand());
    refreshDoctrine(controlled);
    if (controlled) {
        const auto summary = summarize_ship_emcon(controlled->sensors, controlled->sensor_count);
        const int displayedMode = summary == EmconDisplayMode::Unavailable
            ? static_cast<int>(controlled->radar_emcon) : static_cast<int>(summary);
        {
            const QSignalBlocker blocker(emcon_);
            emcon_->setCurrentIndex(displayedMode);
        }
        emcon_->setEnabled(!debugView_ && connected_ && syncedOrders_ &&
                           summary != EmconDisplayMode::Unavailable);
        radarEmission_->setText(controlled->radar_damaged ? "Unavailable (damaged)" :
                                controlled->radar_active ? "Transmitting" : "Not transmitting");
    } else {
        emcon_->setEnabled(false);
        radarEmission_->setText("No controlled ship");
    }

    refreshUnitCard(controlled);

    // Event history is delivered independently as ordered, reliable packets.
    // Snapshot.recent_event is legacy-only and intentionally ignored here.
    // A permanent label, so that it does not overwrite status messages.
    for (QAction* action : timeRates_->actions()) action->setChecked(action->data().toInt() == snapshot_.time_rate_wanted);
    timeButtons_->update(snapshot_.time_rate, snapshot_.time_rate_wanted);
    const QString rate = snapshot_.time_rate_wanted > snapshot_.time_rate
        ? QString("  %1x, waiting for the other side to agree to %2x").arg(snapshot_.time_rate).arg(snapshot_.time_rate_wanted)
        : snapshot_.time_rate > 1 ? QString("  %1x").arg(snapshot_.time_rate) : QString();
    const QString left = limitSec_ <= 0.0 || result_.is_object() ? QString() : "  of " + QString::fromStdString(game_length(limitSec_));
    timeLabel_->setText(QString("T+%1 s%2   |   %3 tracks")
        .arg(snapshot_.sim_time_sec, 0, 'f', 1).arg(left + rate).arg(snapshot_.track_count)
        + (snapshot_.truncated() ? QString(" / %1 visible — snapshot limit reached").arg(snapshot_.total_visible_tracks) : QString()));
    shipLabel_->setText(controlled ? QString("%1   %2°   %3 kt   |  ").arg(QString::fromUtf8(controlled->label))
        .arg(controlled->heading_deg, 3, 'f', 0, QChar('0')).arg(controlled->speed_kts, 0, 'f', 0) : QString());
    refreshTurn();
    refreshUnitList();
    refreshInspector();
    refreshGroup();
    if (formation_ && formation_->isVisible()) formation_->update(snapshot_, canCommand());
    classic_->update(snapshot_, history_, controlled, selectedId_ ? findTrack(selectedId_) : nullptr, canCommand());
}

// Not sendPacket(): that waits until the server has let us in.
void MainWindow::sendName() {
    PlayerNamePacket packet{};
    const std::string name = player_name::tidy(network_settings().player_name);
    std::memcpy(packet.name, name.data(), std::min(name.size(), sizeof(packet.name) - 1));
    ENetPacket* sent = peer_ ? enet_packet_create(&packet, sizeof(packet), ENET_PACKET_FLAG_RELIABLE) : nullptr;
    if (sent && enet_peer_send(peer_, 0, sent) != 0) enet_packet_destroy(sent);
}

void MainWindow::askName() {
    bool accepted = false;
    const QString name = QInputDialog::getText(this, "Your Name", "What the other players see. It is remembered on this computer.",
        QLineEdit::Normal, QString::fromStdString(network_settings().player_name), &accepted);
    if (!accepted) return;
    if (!NetworkSettings::save(client_root(), {{"player_name", player_name::tidy(name.toStdString())}}))
        QMessageBox::warning(this, "Your Name", "The name could not be saved in player/network.json. Is there a mistake in that file?");
    else if (connected_) sendName();
}

void MainWindow::readPlayers(const std::string& text) {
    const auto list = nlohmann::json::parse(text, nullptr, false);
    if (!list.is_object() || !list.contains("players") || !list["players"].is_array()) return;
    const auto word = [](const nlohmann::json& object, const char* key) {
        return object.is_object() && object.contains(key) && object[key].is_string() ? QString::fromStdString(player_name::tidy(object[key].get<std::string>())) : QString(); };
    playerName_ = word(list, "you");
    players_.clear();
    for (const auto& player : list["players"]) players_[word(player, "side")] << word(player, "name");
    lobby_ = PlayersPanel::read(list, player_side_name(side_));
    host_player_ = lobby_.host || host_player_; // On the server's computer it is allowed too.
    refreshLobby();
    refreshUnitCard(controlledId_ ? findTrack(controlledId_) : nullptr);
    connectionLabel_->setText(joinedText());
    refreshVersion();
}

void MainWindow::refreshLobby() {
    playersPanel_->show(lobby_);
    const bool paused = !lobby_.paused.isEmpty();
    lobbyBar_->setVisible(lobby_.lobby || paused);
    if (!lobby_.lobby && !paused) return;
    QStringList missing;
    for (const auto& player : lobby_.players) {
        if (!player.ready && !player.host) missing << player.name;
        if (player.name == lobby_.you) lobbyReady_->setChecked(player.ready);
    }
    lobbyLabel_->setText(paused ? "<b>Game paused</b> by " + lobby_.paused.toHtmlEscaped() + "."
        : "<b>In the lobby.</b> Time stands still until " + QString(lobby_.host ? "you start the game." : "the host starts the game.") +
            (missing.isEmpty() ? QString() : " Not ready yet: " + missing.join(", ").toHtmlEscaped() + "."));
    lobbyReadyShown_->setVisible(lobby_.lobby && !lobby_.host);
    lobbyGoShown_->setVisible(paused || lobby_.host);
    lobbyGo_->setText(paused ? "Go On" : "Start Game");
}

void MainWindow::lobbyOrder(LobbyAction action, const QString& name) {
    LobbyPacket packet{};
    packet.action = action;
    const QByteArray bytes = name.toUtf8();
    std::memcpy(packet.name, bytes.constData(), std::min<size_t>(bytes.size(), sizeof(packet.name) - 1));
    sendPacket(&packet, sizeof(packet), "No server connection");
}

void MainWindow::unitRequest(UnitAction action, uint32_t id, const QString& to) {
    UnitRequestPacket packet{};
    packet.action = action;
    packet.id = id;
    const QByteArray bytes = to.toUtf8();
    std::memcpy(packet.to, bytes.constData(), std::min<size_t>(bytes.size(), sizeof(packet.to) - 1));
    sendPacket(&packet, sizeof(packet), "No server connection");
}

QString MainWindow::commander(uint64_t unit) const {
    const auto found = commanders_.find(static_cast<uint32_t>(unit));
    return found == commanders_.end() ? QString() : found->second;
}

QString MainWindow::unitNames(const nlohmann::json& units) const {
    QStringList names;
    for (const auto& id : units) if (id.is_number_unsigned())
        if (const TrackState* unit = findTrack(id.get<uint64_t>())) names << QString::fromUtf8(unit->label);
    return names.isEmpty() ? QString("a unit") : names.size() > 4 ? names.mid(0, 3).join(", ") + QString(" and %1 more").arg(names.size() - 3) : names.join(", ");
}

// The side's own list only: the server tells nobody about the other side's.
void MainWindow::readUnits(const std::string& text) {
    const auto all = nlohmann::json::parse(text, nullptr, false);
    try {
        std::map<uint32_t, QString> commanders;
        for (const auto& one : all.at("units")) commanders[one.at(0).get<uint32_t>()] = QString::fromStdString(player_name::tidy(one.at(1).get<std::string>()));
        std::map<uint32_t, qint64> refused;
        for (const auto& one : all.at("refused")) if (QString::fromStdString(one.at(0).get<std::string>()) == playerName_)
            refused[one.at(1).get<uint32_t>()] = QDateTime::currentMSecsSinceEpoch() + static_cast<qint64>(one.at(2).get<double>() * 1000.0);
        std::vector<TakeoverRequest::Ask> asks;
        for (const auto& ask : all.at("asks")) if (QString::fromStdString(ask.at("owner").get<std::string>()) == playerName_)
            asks.push_back({ask.at("id").get<uint32_t>(), QString::fromStdString(player_name::tidy(ask.at("from").get<std::string>())), unitNames(ask.at("units")), ask.at("left").get<double>()});
        commanders_ = std::move(commanders);
        refusedUntil_ = std::move(refused);
        takeover_->show(asks);
    } catch (const std::exception&) { return; }
    refreshUnitCard(controlledId_ ? findTrack(controlledId_) : nullptr);
    refreshUnitList();
}

bool MainWindow::askedInstead(uint32_t unit) {
    const QString who = commander(unit);
    if (who.isEmpty() || who == playerName_ || !lobby_.mates().contains(who)) return false;
    const auto until = refusedUntil_.find(unit);
    const qint64 left = until == refusedUntil_.end() ? 0 : until->second - QDateTime::currentMSecsSinceEpoch();
    const QString text = left > 0 ? QString("%1 keeps this unit. You can ask again in %2 s. The order was not given.").arg(who).arg((left + 999) / 1000)
        : who + " commands this unit and has been asked for it. Give the order again when you have it.";
    QTimer::singleShot(0, this, [this, text] { statusBar()->showMessage(text, 6000); }); // After what the order itself says.
    return true;
}

void MainWindow::addCommandItems(QMenu* menu, const TrackState& unit) {
    const QStringList mates = lobby_.mates();
    if (mates.isEmpty()) return; // Alone on the side, all units are this player's.
    std::vector<uint32_t> units{static_cast<uint32_t>(unit.id)};
    for (const TrackState* other : groupUnits()) if (other->id != unit.id) units.push_back(static_cast<uint32_t>(other->id));
    const auto each = [this, units](UnitAction action, const QString& to = {}) { for (const uint32_t id : units) unitRequest(action, id, to); };
    const QString who = commander(unit.id);
    const bool others = !who.isEmpty() && who != playerName_ && mates.contains(who);
    QMenu* sub = menu->addMenu("Player in Command");
    sub->addAction(who.isEmpty() ? QString("Nobody yet") : who == playerName_ ? QString("You") : QString(who).replace("&", "&&"))->setEnabled(false);
    sub->addSeparator();
    if (who != playerName_) connect(sub->addAction(others ? "Ask for Command" : "Take Command"), &QAction::triggered, this, [this, each, others, id = units.front()] {
        each(UnitAction::Ask);
        if (others) askedInstead(id);
    });
    if (who == playerName_) connect(sub->addAction("Let Go"), &QAction::triggered, this, [each] { each(UnitAction::Release); });
    if (!others) for (const QString& mate : mates)
        connect(sub->addAction("Give to " + QString(mate).replace("&", "&&")), &QAction::triggered, this, [each, mate] { each(UnitAction::Give, mate); });
}

void MainWindow::setTurnReady(bool ready) {
    TurnReadyPacket request{};
    request.ready = ready ? 1 : 0;
    sendPacket(&request, sizeof(request), "No server connection — turn unchanged");
}

void MainWindow::refreshTurn() {
    const bool planning = snapshot_.turn == TurnPhase::Planning;
    turnBar_->setVisible(snapshot_.turn != TurnPhase::Live && !lobby_.lobby);
    if (snapshot_.turn == TurnPhase::Live) return;
    const auto clock = [](double seconds) {
        const auto s = static_cast<long long>(std::max(0.0, seconds));
        return s >= 3600 ? QString("%1:%2:%3").arg(s / 3600).arg(s / 60 % 60, 2, 10, QChar('0')).arg(s % 60, 2, 10, QChar('0'))
                         : QString("%1:%2").arg(s / 60).arg(s % 60, 2, 10, QChar('0'));
    };
    const double left = std::max(0.0, snapshot_.turn_end_sec - snapshot_.sim_time_sec);
    QString text;
    if (planning) {
        QStringList others;
        for (const Side side : {Side::Neutral, Side::Blue, Side::Red})
            if (side != side_ && snapshot_.turn_waiting_for & (1u << static_cast<unsigned>(side))) {
                const auto who = players_.find(player_side_name(side));
                others << player_side_name(side) + (who == players_.end() ? QString(" (not here)") : " (" + who->second.join(", ") + ")");
            }
        text = QString("<b>Time to plan.</b> The next turn is up to %1 of game time.").arg(clock(left));
        if (snapshot_.turn_left_sec > 0.0f) text += QString(" Time left: <b>%1</b>.").arg(clock(std::ceil(snapshot_.turn_left_sec)));
        else if (snapshot_.turn_left_sec == 0.0f) text += " The time to plan is over.";
        if (!others.isEmpty()) text += " Not ready yet: " + others.join(" and ") + ".";
    } else text = QString("<b>Time is running.</b> Next pause in %1 of game time, or sooner if something happens.").arg(clock(left));
    if (turnLabel_->text() != text) turnLabel_->setText(text);
    turnReady_->setVisible(planning);
    turnReady_->setEnabled(planning && connected_ && !debugView_);
    turnReady_->setChecked(snapshot_.turn_ready);
    turnReady_->setText(snapshot_.turn_ready ? "Ready ✓" : "Ready");
}

void MainWindow::refreshUnitCard(const TrackState* own) {
    if (!own) {
        unitName_->setText("No ship under command");
        unitType_->clear();
        for (QLabel* value : {unitCourse_, unitSpeed_, unitHull_}) value->setText("—");
        unitPlayer_->hide();
        hullBar_->setValue(0);
        unitWarning_->hide();
        unitLink_->hide();
        unitCustom_->hide();
        for (PanelSection* section : sections_) section->setSummary({});
        return;
    }
    unitName_->setText(QString::fromUtf8(own->label));
    const QString player = commander(own->id);
    unitPlayer_->setText(player == playerName_ ? "Under your command" : player.isEmpty() ? "No player commands it: your next order takes it"
        : lobby_.mates().contains(player) ? "Under the command of " + player + ": an order asks for it" : player + " commanded it and has left: your next order takes it");
    unitPlayer_->setVisible(!lobby_.mates().isEmpty() && !debugView_);
    unitType_->setText(QString("%1, %2 side").arg(own->is_base ? "Air base" : own->is_submarine ? "Submarine" : own->is_aircraft ? "Aircraft" : "Surface ship",
        side_ == Side::Blue ? "Blue" : side_ == Side::Red ? "Red" : "Neutral") +
        (own->class_name[0] ? ", " + QString::fromUtf8(own->class_name) : QString{}) +
        (own->tactical[0] ? ", " + QString::fromUtf8(own->tactical) : QString{}) +
        (own->nationality[0] ? ", " + QString::fromUtf8(own->nationality) : QString{}) +
        (voyage_of(*own).isEmpty() ? QString{} : ", " + voyage_of(*own)) +
        // GR-103: what it tells everybody.
        (own->has_transponder ? QString("\n%1: %2").arg(own->is_aircraft ? "IFF" : "AIS", own->signal[0] ? "sends \"" + QString::fromUtf8(own->signal) + "\"" : QString("off")) : QString{}));
    // The order follows an arrow while the ship is still answering it.
    QString course = QString("%1°").arg(own->heading_deg, 3, 'f', 0, QChar('0'));
    if (std::abs(std::remainder(own->ordered_heading_deg - own->heading_deg, 360.0f)) >= 0.5f)
        course += QString(own->steers_for_flying ? " (flying, ordered %1°)" : " → %1°").arg(own->ordered_heading_deg, 3, 'f', 0, QChar('0'));
    const float moving = own->astern ? -own->speed_kts : own->speed_kts;
    const float wanted = own->helm == HelmMode::CrashStop ? 0.0f
        : std::clamp(own->ordered_speed_kts, -own->speed_limit_kts, own->speed_limit_kts);
    QString speed = QString::number(moving, 'f', own->speed_kts < 100.0f ? 1 : 0);
    if (std::abs(wanted - moving) >= 0.1f) speed += QString(" → %1").arg(wanted, 0, 'f', 0);
    speed += " kt";
    unitCourse_->setText(course);
    unitSpeed_->setText(speed);
    unitHull_->setText(QString("%1 / %2").arg(own->dp).arg(own->max_dp));
    hullBar_->setRange(0, std::max<int>(1, own->max_dp));
    hullBar_->setValue(std::max<int>(0, own->dp));
    // Critical from a quarter of the hull points.
    const char* state = own->dp * 4 <= own->max_dp ? "critical" : own->dp < own->max_dp ? "damaged" : "sound";
    if (hullBar_->property("state").toString() != state) {
        hullBar_->setProperty("state", state);
        hullBar_->style()->unpolish(hullBar_);
        hullBar_->style()->polish(hullBar_);
    }
    {
        const auto link = link_presentation::status(*own);
        constexpr const char* dots[]{"#35b36b", "#4a90e2", "#e0b020", "#e0453a"};
        unitLink_->setText(QString("<span style='color:%1'>&#9679;</span> %2").arg(dots[static_cast<int>(link.state)], QString::fromStdString(link.text).toHtmlEscaped()));
        const bool cut = link.state == link_presentation::State::Lost || link.state == link_presentation::State::Listening;
        unitLink_->setVisible(!own->is_base && (cut || !simple_));
    }
    QStringList warnings;
    if (own->abandoned) warnings << "Sinking, abandoning ship";
    if (own->power_out) warnings << "No power";
    if (own->fire_pct) warnings << QString("Fire %1%").arg(own->fire_pct);
    if (own->flood_pct) warnings << QString("Flooding %1%").arg(own->flood_pct);
    if (own->bridge_out) warnings << "Bridge out";
    if (own->steering) warnings << (own->steering == 1 ? "Rudder jammed" : "Steering disabled");
    if (own->radar_damaged) warnings << "Radar damaged";
    if (own->sensors_lost) warnings << QString("%1 sensor%2 lost").arg(own->sensors_lost).arg(own->sensors_lost == 1 ? "" : "s");
    if (own->cavitating) warnings << "Cavitating";
    if (own->press_on && own->sea_limit_kts > 0.0f && own->speed_kts > own->sea_limit_kts + 1.0f)
        warnings << QString("POUNDING: the sea allows %1 kt").arg(own->sea_limit_kts, 0, 'f', 0);
    if (own->is_submarine && own->water_to_m > 0.0f && own->elevation_controllable && std::floor(-own->min_elevation_m) <= 0.0)
        warnings << "Too shallow to dive";
    if (const TrackState* slowest = own->is_aircraft ? nullptr : formation::slowest(snapshot_, own->id);
        slowest && std::min(own->ordered_speed_kts, own->speed_limit_kts) > slowest->speed_limit_kts + 0.5f)
        warnings << QString("Formation: %1 kt at most, for %2").arg(slowest->speed_limit_kts, 0, 'f', 0).arg(QString::fromUtf8(slowest->label));
    if (own->sea_limited && std::abs(own->ordered_speed_kts) > own->speed_limit_kts + 0.5f)
        warnings << QString("Rough sea: %1 kt at most").arg(own->speed_limit_kts, 0, 'f', 0);
    if (own->ram_target) {
        const TrackState* prey = findTrack(own->ram_target);
        warnings << "RAMMING " + (prey ? QString::fromUtf8(prey->label) : QString("a contact")) + ": a new course breaks it off";
    }
    if (own->has_flight) {
        const auto fuel = static_cast<game_flight::Fuel>(own->fuel_state);
        if (own->returning_to) {
            const TrackState* home = findTrack(own->returning_to);
            warnings << "Returning to " + (home ? QString::fromUtf8(home->label) : QString("base")) + ": a new course calls it off";
        }
        if (own->refuel_from) {
            const TrackState* ship = findTrack(own->refuel_from);
            const QString name = ship ? QString::fromUtf8(ship->label) : QString("a tanker");
            warnings << (own->refuel_min >= 0.0f ? QString("Taking fuel from %1, full in %2 min").arg(name).arg(std::ceil(own->refuel_min), 0, 'f', 0)
                : "Going to refuel from " + name) + ": a new course breaks it off";
        }
        if (own->climbs_over_ground) warnings << "Above its ordered altitude, over high ground";
        const QString where = own->low_flight == static_cast<uint8_t>(game_low_flight::Where::Sea) ? "VERY LOW" : "BETWEEN THE HILLS";
        if (own->crash_risk_pct > 0.0f) warnings << QString("%1: %2% risk of a crash every 3 min").arg(where).arg(own->crash_risk_pct, 0, 'f', 0);
        else if (own->low_flight) warnings << (own->low_flight == static_cast<uint8_t>(game_low_flight::Where::Sea) ? "Very low" : "Between the hills");
        if (fuel == game_flight::Fuel::Joker && !own->returning_to) warnings << "Joker fuel";
        if (fuel == game_flight::Fuel::Bingo) warnings << "BINGO FUEL";
        if (fuel == game_flight::Fuel::Unreachable) warnings << (own->home_id ? "TOO LITTLE FUEL TO REACH A BASE" : "LOW FUEL, no base can take it");
    }
    if (own->computer_commanded) warnings << "Under the computer's command: steer it to take it back";
    if (own->follow_count) {
        QStringList names;
        for (size_t i = 0; i < std::min<size_t>(own->follow_count, MAX_FOLLOWED); ++i) {
            const TrackState* other = findTrack(own->follow[i]);
            names << (other ? QString::fromUtf8(other->label) : QString("a contact"));
        }
        warnings << QString("Follows %1 at %2 nm: a new course ends it").arg(names.join(" and ")).arg(own->follow_nm);
    }
    if (own->aground_min > 0.0f) warnings << QString("AGROUND: floats free in about %1 min").arg(std::ceil(own->aground_min), 0, 'f', 0);
    switch (static_cast<game_unmanned::Control>(own->unmanned_control)) {
        case game_unmanned::Control::Manned: break;
        case game_unmanned::Control::Autonomous: warnings << "Autonomous: takes routes at once, other orders in 3 min"; break;
        case game_unmanned::Control::TakingOver: warnings << QString("Operator takes over in about %1 min").arg(std::ceil(own->take_over_min), 0, 'f', 0); break;
        case game_unmanned::Control::Direct: warnings << "Direct control"; break;
        case game_unmanned::Control::NoLink: warnings << QString("%1: reports nothing and takes no orders%2")
            .arg(own->link_jammed ? "CONTROL LINK JAMMED" : "NO CONTROL LINK", own->navigation_lost ? ", satellite navigation jammed, wandering" : own->can_call_up == 2 ? ", coming up to report" : own->can_call_up == 1 ? simple_ ? ", can be called up with Advanced Controls" : ", can be called up from the Orders menu" : ""); break;
    }
    if (own->control_link == static_cast<uint8_t>(game_unmanned::Link::Satellite)) warnings << (own->link_jammed ? "Satellite link, line of sight jammed" : "Satellite link");
    if (own->control_link == static_cast<uint8_t>(game_unmanned::Link::Acoustic)) warnings << "Acoustic link: reports one contact at a time";
    if (own->link_jammer == 2) warnings << "Jamming radio and control links";
    if (own->radar_jammer == 2) warnings << "JAMMING RADARS";
    if (own->chaff_lane == 2) warnings << "Laying chaff";
    for (uint8_t i = 0; i < own->sensor_count; ++i)
        if (own->sensors[i].family == SensorFamily::Jammer && own->sensors[i].emitting) warnings << "JAMMING A MISSILE SEEKER";
    if (own->engine_readiness)
        warnings << (own->underway_min > 0.0f ? QString("GETTING UNDERWAY: engines ready in about %1 min").arg(std::ceil(own->underway_min), 0, 'f', 0)
            : own->engine_readiness == 1 ? QString("ENGINES COLD: order a speed to get underway") : QString("IN-PORT STEAMING: order a speed to raise full steam"));
    if (own->joined) warnings << (own->joined == 2 ? "STUCK in another vessel: order astern for 3 minutes to pull clear" : "HELD FAST by another vessel");
    if (own->route_count && own->route_hold_min > 0.0f)
        warnings << QString("Holding at its waypoint, %1 min left").arg(std::ceil(own->route_hold_min), 0, 'f', 0);
    else if (own->route_loop) warnings << QString("On a repeated route of %1 points").arg(own->route_count);
    else if (own->route_count) warnings << QString("On a route, %1 point%2 to go").arg(own->route_count).arg(own->route_count == 1 ? "" : "s");
    unitWarning_->setText(warnings.join(", "));
    unitWarning_->setVisible(!warnings.isEmpty());
    const QString custom = simple_ ? customOrders(*own) : QString();
    unitCustom_->setText(custom);
    unitCustom_->setVisible(!custom.isEmpty());

    movementSection_->setSummary(own->elevation_controllable
        ? QString("%1, %2 %3").arg(course, own->is_submarine ? "depth" : "altitude",
            own->is_submarine ? QString("%1 m").arg(-own->elevation_m, 0, 'f', 0)
                              : QString("%1 ft").arg(own->elevation_m / 0.3048, 0, 'f', 0))
        : course + ", " + speed);
    int ready = 0;
    for (uint8_t i = 0; i < own->weapon_count; ++i) ready += weapon_is_available(own->weapons[i]) ? 1 : 0;
    const auto wra = [](const Doctrine& rules) { return QString("%1 ").arg(game_doctrine::WRA) + QString::fromStdString(game_doctrine::wra_text(rules)); };
    weaponSection_->setSummary(QString("%1 ready, %2").arg(ready).arg(wra(own->doctrine)));
    sensorSection_->setSummary(QString("%1%2").arg(emcon_->currentText(), own->radar_active ? ", transmitting" : ""));
    doctrineSection_->setSummary(wra(rules_->values()));
}

// GR-049: what the aircraft burns, how long that lasts and how far home is.
void MainWindow::refreshFlight(const TrackState* own) {
    flightRow_->setVisible(own && own->has_flight);
    airButton_->setVisible(own && own->air_capacity);
    // Simple Controls: speeds by name. What is out of the ordinary stays in sight, so that it can be undone.
    const bool exact = !simple_ || (own && own->is_aircraft && !own->has_flight);
    speed_->setVisible(exact); speedLabel_->setVisible(exact);
    speedPresets_->setVisible(!exact && own && !own->is_aircraft && !own->is_base);
    speedPresets_->setEnabled(canCommand());
    const bool helm = !simple_ || (own && own->helm != HelmMode::Standard && own->helm != HelmMode::Preserve);
    helm_->setVisible(helm); helmLabel_->setVisible(helm);
    pressOn_->setVisible(!simple_ || (own && own->press_on));
    const bool fixed = own && own->is_base;
    for (QWidget* row : {static_cast<QWidget*>(heading_), static_cast<QWidget*>(speed_)}) row->setEnabled(!fixed);
    if (own && own->air_capacity) airButton_->setText(QString("Air Operations… (%1 aboard)").arg(own->air_aboard));
    if (!own || !own->has_flight) return;
    const auto hours = [](double minutes) { return QString("%1 h %2 min").arg(static_cast<int>(minutes) / 60).arg(static_cast<int>(minutes) % 60); };
    QString text = QString("Fuel %1%, %2 at this speed (%3)").arg(own->fuel_pct, 0, 'f', 0).arg(hours(own->endurance_min),
        game_flight::throttle_name(static_cast<game_flight::Throttle>(own->throttle)));
    text += QString("\n%1 nm left at cruise speed").arg(own->fuel_nm, 0, 'f', 0);
    if (own->home_nm >= 0.0f) {
        const TrackState* home = findTrack(own->home_id);
        text += QString(", %1 nm to %2").arg(own->home_nm, 0, 'f', 0).arg(home ? QString::fromUtf8(home->label) : QString("base"));
    }
    if (own->ground_m > 0.0f) text += QString("\nGround below up to %1 ft").arg(own->ground_m / 0.3048, 0, 'f', 0);
    if (own->drop_tanks) text += QString("\n%1 drop tank%2").arg(own->drop_tanks).arg(own->drop_tanks == 1 ? "" : "s");
    if (own->gives_fuel) text += QString("\n%1 t of fuel to give, by %2").arg(own->fuel_to_give_kg / 1000.0, 0, 'f', 1).arg(game_flight::gear_name(own->gives_fuel));
    flightText_->setText(text);
    for (QPushButton* button : throttles_) button->setEnabled(canCommand());
    throttles_[3]->setVisible(own->afterburner_kts > 0.0f);
    returnButton_->setEnabled(canCommand() && !own->returning_to);
}

void MainWindow::orderThrottle(int which) {
    const TrackState* own = canCommand() ? findTrack(controlledId_) : nullptr;
    if (!own || !own->has_flight) return;
    const double knots[] = {std::max<double>(own->minimum_kts, game_flight::LOITER_SPEED * own->cruise_kts), own->cruise_kts, own->military_kts, own->afterburner_kts};
    speed_->setValue(knots[which]); // Sends the order when it changes.
}

void MainWindow::orderAircraft(uint32_t aircraft, AirOrder order, bool acceptRisk, uint32_t base) {
    if (!connected_ || debugView_ || !aircraft) return;
    CommandPacket command{};
    command.controlled_id = aircraft;
    command.air_order = order;
    command.accept_risk = acceptRisk ? 1 : 0;
    command.base_id = base;
    sendPacket(&command, sizeof(command), "Aircraft order not sent");
}

void MainWindow::showAirOperations(uint32_t host) {
    if (!airOperations_) {
        airOperations_ = new AirOperationsWindow(this);
        airOperations_->order = [this](uint32_t aircraft, AirOrder order, bool risk, uint32_t base) { orderAircraft(aircraft, order, risk, base); };
        airOperations_->patrol = [this](uint32_t aircraft, const PatrolState& place) { // GR-092.
            if (!canCommand()) return;
            CommandPacket command{};
            command.controlled_id = aircraft;
            command.air_order = AirOrder::Patrol;
            command.follow_count = place.guide ? 1 : 0;
            command.follow[0] = place.guide;
            command.follow_nm = place.nm; command.station = place.station; command.station_deg = place.deg;
            command.patrol_count = place.count;
            sendPacket(&command, sizeof(command), "Aircraft order not sent");
        };
        airOperations_->chosen = [this](uint64_t id) { selectContact(id); centerOnSelected(); };
    }
    airOperations_->update(snapshot_, canCommand());
    const TrackState* own = host ? findTrack(host) : nullptr;
    airOperations_->show(own && own->air_capacity ? host : 0);
}

void MainWindow::sendCommand(uint8_t action, uint8_t weaponSlot, uint64_t targetHandle, EmconModeOrder emconOrder,
                             SensorFamily sensorFamily, uint32_t sensorId, EmconMode sensorMode) {
    const auto elevation = std::exchange(pendingElevation_, std::nullopt);
    const auto mast = std::exchange(pendingMast_, MastOrder::Preserve);
    const auto helm = std::exchange(pendingHelm_, HelmMode::Preserve);
    const auto pressOn = std::exchange(pendingPressOn_, SwitchOrder::Preserve);
    const bool newCourse = std::exchange(pendingCourse_, false);
    const bool blow = std::exchange(pendingBlow_, false);
    const bool crashDive = std::exchange(pendingCrashDive_, false);
    const bool callUp = std::exchange(pendingCallUp_, false);
    const bool newSpeed = std::exchange(pendingSpeed_, false);
    const bool ram = std::exchange(pendingRam_, false);
    const auto follow = std::exchange(pendingFollow_, std::nullopt);
    const auto computer = std::exchange(pendingComputer_, SwitchOrder::Preserve);
    const auto torpedoSpeed = std::exchange(pendingTorpedoSpeed_, TorpedoSpeed::Automatic);
    const auto torpedoId = std::exchange(pendingTorpedoId_, 0u);
    const WeaponPath path = std::exchange(pendingPath_, WeaponPath());
    const bool setPath = std::exchange(pendingSetPath_, false);
    const auto wire = std::exchange(pendingWire_, MastOrder::Preserve);
    const auto snorkel = std::exchange(pendingSnorkel_, MastOrder::Preserve);
    const auto linkJammer = std::exchange(pendingLinkJammer_, SwitchOrder::Preserve);
    if (debugView_) return;
    if (!connected_ || !peer_) {
        statusBar()->showMessage("No server connection — command not sent", 3000);
        return;
    }
    if (!syncedOrders_ || !controlledId_) return;
    CommandPacket command{};
    command.controlled_id = controlledId_;
    command.target_heading_deg = static_cast<float>(heading_->value());
    // The panel can be behind while its field has the focus, and a waypoint may have
    // changed the speed since: only an order for speed takes it from there.
    const TrackState* own = findTrack(controlledId_);
    const bool panel = newSpeed || !own || (lastOrder_.isValid() && lastOrder_.elapsed() <= 1500);
    command.target_speed_kts = panel ? static_cast<float>(speed_->value()) : own->ordered_speed_kts;
    const auto group = own ? groupUnits() : group_orders::Units{};
    if (newSpeed && !group.empty()) {
        command.target_speed_kts = group_orders::together_kts(command.target_speed_kts, *own, group);
        const QSignalBlocker blocker(speed_);
        speed_->setValue(command.target_speed_kts);
    }
    command.set_elevation = elevation ? 1 : 0;
    command.target_elevation_m = elevation.value_or(0.0f);
    command.mast_order = mast;
    command.wire_order = wire;
    command.helm = helm;
    command.press_on_order = pressOn;
    command.new_course = newCourse ? 1 : 0;
    command.emergency_blow = blow ? 1 : 0;
    command.crash_dive = crashDive ? 1 : 0;
    command.call_up = callUp ? 1 : 0;
    command.ram = ram ? 1 : 0;
    command.computer_order = computer;
    if (follow) {
        command.set_follow = 1;
        command.follow_nm = static_cast<float>(followNm_);
        for (const uint64_t id : *follow) if (command.follow_count < MAX_FOLLOWED) command.follow[command.follow_count++] = id;
    }
    command.torpedo_speed = torpedoSpeed;
    command.torpedo_id = torpedoId;
    command.path = path;
    command.set_path = setPath ? 1 : 0;
    command.snorkel_order = snorkel;
    command.link_jammer_order = linkJammer;
    command.target_contact_handle = targetHandle;
    command.emcon_order = emconOrder;
    command.sensor_family = sensorFamily; command.set_sensor_emcon = sensorFamily != SensorFamily::None;
    command.sensor_id = sensorId; command.sensor_emcon = sensorMode;
    command.fire_missile = action == 1 ? 1 : 0;
    command.weapon_slot = weaponSlot;
    command.deploy_chaff = action == 2 ? 1 : 0;
    command.fire_gun = action == 3 ? 1 : 0;

    ENetPacket* packet = enet_packet_create(&command, sizeof(command), ENET_PACKET_FLAG_RELIABLE);
    if (!packet || enet_peer_send(peer_, 0, packet) != 0) {
        if (packet) enet_packet_destroy(packet);
        statusBar()->showMessage("Failed to queue command", 3000);
        return;
    }
    enet_host_flush(client_);
    lastOrder_.start();
    int others = 0;
    for (const TrackState* unit : group)
        if (const auto next = group_orders::for_member(command, newSpeed, *own, *unit, group))
            others += sendPacket(&*next, sizeof(*next), "Order for the group not sent") ? 1 : 0;
    if (askedInstead(UnitCommand::unit_of(command))) return;
    if (others) statusBar()->showMessage(QString("Order given to %1 units").arg(others + 1), 2500);
    else if (action == 0) statusBar()->showMessage("Ship control updated", 1200);
}

// Set up the depth or altitude controls for a newly selected own unit.
void MainWindow::configureElevation(const TrackState& own) {
    const QSignalBlocker block(elevation_);
    elevationIsDepth_ = own.is_submarine != 0;
    elevationUnitsPerMetre_ = elevationIsDepth_ ? 1.0 : 1.0 / 0.3048;
    elevation_->setSuffix(elevationIsDepth_ ? " m" : " ft");
    elevation_->setSingleStep(elevationIsDepth_ ? 10 : 100);
    elevationPreset_->clear();
    elevationPreset_->addItem("Choose...");
    if (!own.elevation_controllable) return;
    const auto add = [this](const QString& name, double value) {
        if (value < elevation_->minimum() || value > elevation_->maximum()) return;
        elevationPreset_->addItem(QString("%1 (%2%3)").arg(name).arg(value, 0, 'f', 0).arg(elevation_->suffix()), value);
    };
    if (elevationIsDepth_) {
        elevation_->setRange(0.0, std::floor(-own.min_elevation_m));
        add("Surface", 0); add("Periscope", game_vertical_motion::PERISCOPE_DEPTH_M); add("Shallow", 45); add("Medium", 150); add("Deep", 250);
        add("Maximum depth", elevation_->maximum());
    } else {
        elevation_->setRange(std::ceil(own.min_elevation_m * elevationUnitsPerMetre_),
                             std::floor(own.max_elevation_m * elevationUnitsPerMetre_));
        add("Very low", 90); add("Between hills", 300); add("Low", 500); add("Medium", 3000); add("High", 10000);
        add("Ceiling", elevation_->maximum());
    }
    elevation_->setValue(std::abs(own.ordered_elevation_m) * elevationUnitsPerMetre_);
}

void MainWindow::refreshElevation(const TrackState* own) {
    const bool controllable = own && own->elevation_controllable && connected_ && !debugView_;
    // The sea floor changes how deep it can go.
    if (own && own->is_submarine && own->elevation_controllable && !elevation_->hasFocus() && !elevationPreset_->view()->isVisible() &&
        std::floor(-own->min_elevation_m) != elevation_->maximum()) configureElevation(*own);
    elevation_->setEnabled(controllable);
    elevationPreset_->setEnabled(controllable);
    for (QWidget* row : elevationRows_)
        row->setVisible(own && own->elevation_controllable && (!simple_ || (row != elevation_ && row != elevationLabel_)));
    const bool submarine = own && own->is_submarine;
    if (!submarine) mast_->hide();
    const bool periscope = submarine &&
        game_vertical_motion::domain_at_depth(-own->elevation_m) == OperatingDomain::Periscope;
    {
        const QSignalBlocker block(mast_);
        mast_->setChecked(own && own->em_mast_deployed);
    }
    mast_->setEnabled(controllable && periscope &&
        own->speed_kts <= game_vertical_motion::MAX_MAST_SPEED_KTS);
    {
        const QSignalBlocker block(snorkel_);
        snorkel_->setChecked(own && own->snorkel_deployed);
    }
    {
        const QSignalBlocker block(wire_);
        wire_->setChecked(own && own->wire_streamed);
    }
    wire_->setVisible(submarine && own->wire_max_kts > 0.0f);
    if (wire_->isVisibleTo(wire_->parentWidget())) {
        wire_->setEnabled(controllable && own->elevation_m < 0.0f && (own->wire_streamed || own->speed_kts <= own->wire_max_kts));
        wire_->setToolTip(QString("A wire that floats up while the boat stays deep. It hears the reports of others and cannot send. Works after 3 minutes, down to %1 m and up to %2 kt; faster, it is reeled in.")
            .arg(own->wire_max_m, 0, 'f', 0).arg(own->wire_max_kts, 0, 'f', 0));
    }
    snorkel_->setVisible(submarine && own->battery_pct >= 0);
    snorkel_->setEnabled(mast_->isEnabled());
    {
        const QSignalBlocker block(linkJammer_);
        linkJammer_->setChecked(own && own->link_jammer == 2);
    }
    linkJammer_->setVisible(own && own->link_jammer && (!simple_ || own->link_jammer == 2 || own->radar_jammer));
    linkJammer_->setEnabled(own && connected_ && !debugView_);
    for (auto [box, state] : {std::pair{radarJammer_, own ? own->radar_jammer : uint8_t{0}}, {chaffLane_, own ? own->chaff_lane : uint8_t{0}}}) {
        const QSignalBlocker block(box);
        box->setChecked(state == 2);
        box->setVisible(state != 0);
        box->setEnabled(own && connected_ && !debugView_);
    }
    if (own && own->chaff_lane) {
        chaffLane_->setText(QString("Lay chaff, %1 nm left").arg(own->chaff_left_nm, 0, 'f', 0));
        chaffLane_->setEnabled(chaffLane_->isEnabled() && own->chaff_left_nm > 0.0f);
    }
    if (!own) elevationStatus_->setText("No controlled unit");
    else if (!own->elevation_controllable)
        elevationStatus_->setText(own->is_aircraft ? "Altitude not set" : own->cavitating ? "Surface, CAVITATING" : "Surface");
    else {
        const double scale = submarine ? 1.0 : 1.0 / 0.3048;
        const QString unit = submarine ? "m" : "ft";
        const double rate = own->vertical_rate_mps;
        const QString motion = std::abs(rate) < 0.05 ? QString("level")
            : submarine ? QString("%1 %2 m/s").arg(rate > 0 ? "rising" : "diving").arg(std::abs(rate), 0, 'f', 1)
            : QString("%1 %2 ft/min").arg(rate > 0 ? "climbing" : "descending").arg(std::abs(rate) * scale * 60, 0, 'f', 0);
        QString text = QString("%1 %2 %3, %4").arg(std::abs(own->elevation_m) * scale, 0, 'f', 0)
            .arg(unit).arg(submarine ? "deep" : "high").arg(motion);
        if (submarine && own->thermal_layer_m > 0.0f)
            text += QString("\nThermal layer at %1 m (%2)").arg(own->thermal_layer_m, 0, 'f', 0)
                .arg(-own->elevation_m > own->thermal_layer_m ? "below it" : "above it");
        if (submarine && own->water_to_m > 0.0f)
            text += own->water_from_m < own->water_to_m
                ? QString("\nSea %1 to %2 m deep").arg(own->water_from_m, 0, 'f', 0).arg(own->water_to_m, 0, 'f', 0)
                : QString("\nSea %1 m deep").arg(own->water_to_m, 0, 'f', 0);
        if (own->cavitating) text += "\nCAVITATING: slow down or go deeper";
        if (own->battery_pct >= 0) {
            text += QString("\nBattery %1%").arg(own->battery_pct);
            const int minutes = qRound(own->battery_hours * 60.0f);
            if (own->battery_hours >= 0.0f)
                text += QString(own->battery_rate_pct_per_hour > 0.0f ? ", full in %1 h %2 min" : ", empty in %1 h %2 min")
                    .arg(minutes / 60).arg(minutes % 60, 2, 10, QChar('0'));
            if (own->diesels_running) text += "\nDIESELS RUNNING";
            if (own->aip_pct >= 0) text += QString("\nAir-independent power %1%").arg(own->aip_pct);
        }
        elevationStatus_->setText(text);
    }
}

// GR-110: where the aircraft is now.
void MainWindow::dropBuoy(uint32_t aircraft, BuoyKind kind) {
    const TrackState* own = canCommand() ? findTrack(aircraft) : nullptr;
    if (!own || !own->has_buoys) return void(statusBar()->showMessage("Select an aircraft that carries sonobuoys", 4000));
    if (!connected_ || !peer_) return;
    CommandPacket command{};
    command.controlled_id = aircraft;
    command.target_heading_deg = std::fmod(own->ordered_heading_deg + 360.0f, 360.0f);
    command.target_speed_kts = own->ordered_speed_kts;
    command.drop_buoy = kind;
    sendPacket(&command, sizeof(command), "The order was not sent");
}

// GR-113: two clicks, one for each end of the line.
void MainWindow::addMineItems(QMenu& menu, const TrackState& unit) {
    const auto id = static_cast<uint32_t>(unit.id);
    if (unit.laying_mines)
        connect(menu.addAction("Stop Laying Mines"), &QAction::triggered, this, [this, id] { mineLine_ = {id}; sendMineOrder(2); mineLine_ = {}; });
    QMenu* lay = nullptr;
    for (size_t i = 0; i < unit.mine_kinds; ++i) {
        const auto& mine = unit.mines[i];
        if (!mine.count) continue;
        if (!lay) { lay = menu.addMenu("Lay Mines"); lay->setEnabled(canCommand()); }
        QMenu* type = lay->addMenu(QString("%1 (%2 left)").arg(QString::fromUtf8(mine.name)).arg(mine.count));
        for (const int yards : {50, 75, 100, 150, 200, 300, 500, 1000, 2000, 4000}) {
            if (yards < mine.least_yd || yards > mine.most_yd) continue;
            connect(type->addAction(QString("Every %1 Yards: up to %2 nm…").arg(yards).arg(yards * (mine.count - 1) / 2025.37, 0, 'f', 1)), &QAction::triggered, this,
                [this, id, kind = mine.type, yards] { mineLine_ = {id, kind, static_cast<uint16_t>(yards)}; pickMineLine("where the line of mines begins"); });
        }
    }
}

// GR-127: gear, then how often, then the lane: one there is already, or two clicks for a new one.
void MainWindow::addSweepItems(QMenu& menu, const TrackState& unit) {
    if (!unit.sweep_fit) return;
    const auto id = static_cast<uint32_t>(unit.id);
    const auto phase = static_cast<game_mines::SweepPhase>(unit.sweep_phase);
    using game_mines::SweepPhase;
    if (phase != SweepPhase::None) {
        const int minutes = std::max(1, qRound(unit.sweep_wait_sec / 60.0f));
        const QString what = phase == SweepPhase::Going ? QString("Going to the Lane") : phase == SweepPhase::Streaming ? QString("Streaming Gear: %1 min").arg(minutes)
            : phase == SweepPhase::Neutralizing ? QString("Destroying a Mine: %1 min").arg(minutes) : phase == SweepPhase::Recovering ? QString("Taking In Gear: %1 min").arg(minutes)
            : phase == SweepPhase::Towing ? QString("Sweep Gear Is Out") : unit.sweep_gear == game_mines::HUNT ? QString("Hunting Mines") : QString("Sweeping: Pass %1 of %2").arg(std::min(unit.sweep_done + 1, int{unit.sweep_passes})).arg(unit.sweep_passes);
        menu.addAction(what)->setEnabled(false);
        QAction* stop = menu.addAction(unit.sweep_gear == game_mines::HUNT || phase == SweepPhase::Going ? "Stop Work on Mines" : "Stop Sweeping and Take In Gear");
        stop->setEnabled(canCommand() && phase != SweepPhase::Recovering);
        connect(stop, &QAction::triggered, this, [this, id] { CommandPacket command{}; command.sweep_mines = 2; mineLine_ = {id}; sendMineOrder(0, command); mineLine_ = {}; });
    }
    QMenu* sweep = menu.addMenu("Sweep or Hunt Mines");
    sweep->setEnabled(canCommand() && phase != SweepPhase::Streaming && phase != SweepPhase::Recovering);
    const auto lanes = [this, id](QMenu* into, uint8_t gear, int passes) {
        connect(into->addAction("New Lane: Click Both Ends…"), &QAction::triggered, this, [this, id, gear, passes] {
            mineLine_ = {id}; mineLine_.task = MineTask::Sweep; mineLine_.gear = gear; mineLine_.passes = static_cast<uint8_t>(passes);
            pickMineLine("where the lane begins, a little outside the mines");
        });
        for (const auto& mark : snapshot_.mines) {
            if (mark.kind != MineMarkKind::Lane || QString::fromUtf8(mark.name).startsWith("Passage")) continue;
            connect(into->addAction(QString("%1 Again").arg(QString::fromUtf8(mark.name))), &QAction::triggered, this, [this, id, gear, passes, mark] { orderSweep(id, gear, passes, mark); });
        }
    };
    for (const auto& [gear, text] : {std::pair{game_mines::WIRE, "Wire Sweep: Moored Mines"}, std::pair{game_mines::MAGNETIC_SWEEP, "Magnetic Sweep"}, std::pair{game_mines::ACOUSTIC_SWEEP, "Acoustic Sweep"},
                                     std::pair{game_mines::INFLUENCE_SWEEPS, "Magnetic and Acoustic Together"}, std::pair{game_mines::HUNT, "Hunt with Sonar: Every Mine, Slowly"}}) {
        if (!game_mines::can_tow(unit.sweep_fit, unit.sweeps_both != 0, gear)) continue;
        QMenu* with = sweep->addMenu(text);
        if (gear == game_mines::HUNT) { lanes(with, gear, 1); continue; }
        for (const int passes : {1, 2, 3, 4, 6, 8, 12, 16}) lanes(with->addMenu(passes == 1 ? QString("1 Pass") : QString("%1 Passes").arg(passes)), gear, passes);
    }
}

void MainWindow::orderSweep(uint32_t unit, uint8_t gear, int passes, const MineMark& lane) {
    CommandPacket command{};
    command.sweep_mines = 1; command.sweep_gear = gear; command.sweep_passes = static_cast<uint8_t>(passes);
    command.mine_from_lon = lane.from_lon; command.mine_from_lat = lane.from_lat; command.mine_to_lon = lane.to_lon; command.mine_to_lat = lane.to_lat;
    mineLine_ = {unit};
    sendMineOrder(0, command);
    mineLine_ = {};
}

// What the side marks on its map, for all of its ships.
void MainWindow::addMineMarkItems(QMenu& menu) {
    QMenu* marks = menu.addMenu("Mines on the Map");
    marks->setEnabled(canCommand());
    for (const auto& [text, task] : {std::pair{"Mark a Mined Area", MineTask::MarkArea}, std::pair{"Mark a Safe Lane", MineTask::MarkLane}}) {
        QMenu* wide = marks->addMenu(text);
        for (const double nm : {0.25, 0.5, 1.0, 2.0, 5.0, 10.0})
            connect(wide->addAction(QString("%1 nm Wide: Click Both Ends…").arg(nm)), &QAction::triggered, this, [this, task = task, nm] {
                mineLine_ = {controlledId_, 0, static_cast<uint16_t>(std::lround(nm * game_mines::YARDS_IN_NM))}; mineLine_.task = task;
                pickMineLine("where it begins");
            });
    }
    for (const auto& mark : snapshot_.mines) { // GR-129.
        if (mark.kind != MineMarkKind::Field || !mark.controlled) continue;
        connect(marks->addAction(QString("Switch %1 Field %2: %3").arg(mark.on ? "Off" : "On").arg(mark.id).arg(QString::fromUtf8(mark.name))), &QAction::triggered, this,
            [this, id = mark.id, on = mark.on] { CommandPacket command{}; command.mark_mines = on ? 5 : 4; command.mine_mark_id = id; mineLine_ = {controlledId_}; sendMineOrder(0, command); mineLine_ = {}; });
    }
    for (const auto& mark : snapshot_.mines) {
        if (mark.kind == MineMarkKind::Field || (mark.kind == MineMarkKind::Lane && (!mark.begins || !mark.open))) continue;
        connect(marks->addAction(mark.kind == MineMarkKind::Danger ? QString("Remove %1 %2").arg(QString::fromUtf8(mark.name)).arg(mark.id) : QString("Close %1").arg(QString::fromUtf8(mark.name))), &QAction::triggered, this,
            [this, id = mark.id] { CommandPacket command{}; command.mark_mines = 3; command.mine_mark_id = id; mineLine_ = {controlledId_}; sendMineOrder(0, command); mineLine_ = {}; });
    }
}

void MainWindow::pickMineLine(const char* what) {
    plot_->setTool(MapTool::PickPoint);
    toolLabel_->setText(QString("CLICK THE MAP: %1. Esc to cancel").arg(what));
    plot_->setFocus();
}

void MainWindow::minePointPicked(double lon, double lat) {
    if (!mineLine_.begun) {
        mineLine_.begun = true; mineLine_.lon = lon; mineLine_.lat = lat;
        return pickMineLine("where it ends");
    }
    CommandPacket command{};
    command.mine_from_lon = static_cast<float>(mineLine_.lon); command.mine_from_lat = static_cast<float>(mineLine_.lat);
    command.mine_to_lon = static_cast<float>(lon); command.mine_to_lat = static_cast<float>(lat);
    command.mine_type = mineLine_.type; command.mine_spacing_yd = mineLine_.spacing_yd;
    if (mineLine_.task == MineTask::Sweep) { command.sweep_mines = 1; command.sweep_gear = mineLine_.gear; command.sweep_passes = mineLine_.passes; }
    else if (mineLine_.task != MineTask::Lay) command.mark_mines = mineLine_.task == MineTask::MarkArea ? 1 : 2;
    sendMineOrder(mineLine_.task == MineTask::Lay ? 1 : 0, command);
    mineLine_ = {};
}

void MainWindow::sendMineOrder(uint8_t order, CommandPacket command) {
    const TrackState* own = canCommand() ? findTrack(mineLine_.unit) : nullptr;
    if (!own || !connected_ || !peer_) return;
    command.controlled_id = mineLine_.unit;
    command.target_heading_deg = std::fmod(own->ordered_heading_deg + 360.0f, 360.0f);
    command.target_speed_kts = own->ordered_speed_kts;
    command.lay_mines = order;
    sendPacket(&command, sizeof(command), "The order was not sent");
}

// The answer comes as a message, and stays in the contact's report.
void MainWindow::askIdentity(uint64_t targetHandle) {
    if (debugView_ || !connected_ || !peer_ || !targetHandle || !controlledId_) return;
    CommandPacket command{};
    command.controlled_id = controlledId_;
    command.target_heading_deg = static_cast<float>(heading_->value());
    command.target_speed_kts = static_cast<float>(speed_->value());
    command.target_contact_handle = targetHandle;
    command.ask_identity = 1;
    if (sendPacket(&command, sizeof(command), "The call was not sent")) statusBar()->showMessage("Calling. An answer takes up to half a minute", 4000);
}

void MainWindow::setContactAffiliation(uint64_t targetHandle, ContactAffiliation affiliation) {
    if (debugView_ || !connected_ || !peer_ || !targetHandle || !controlledId_) return;
    CommandPacket command{};
    command.controlled_id = controlledId_;
    command.target_heading_deg = static_cast<float>(heading_->value());
    command.target_speed_kts = static_cast<float>(speed_->value());
    command.target_contact_handle = targetHandle;
    command.set_contact_affiliation = 1;
    command.contact_affiliation = affiliation;
    ENetPacket* packet = enet_packet_create(&command, sizeof(command), ENET_PACKET_FLAG_RELIABLE);
    if (!packet || enet_peer_send(peer_, 0, packet) != 0) {
        if (packet) enet_packet_destroy(packet);
        statusBar()->showMessage("Failed to update contact assessment", 3000);
        return;
    }
    enet_host_flush(client_);
    statusBar()->showMessage("Contact affiliation assessment updated", 1500);
}

void MainWindow::launchMissile() {
    const int row = weaponTable_ ? weaponTable_->currentRow() : -1;
    if (row < 0 || !weaponTable_->item(row, 0) || !selectedId_) {
        statusBar()->showMessage("Select a weapon and target contact before assigning an engagement", 3000);
        return;
    }
    const uint8_t weaponId = static_cast<uint8_t>(
        weaponTable_->item(row, 0)->data(Qt::UserRole).toUInt());
    const TrackState* own = controlledId_ ? findTrack(controlledId_) : nullptr;
    if (!own) return;
    bool selectable = false;
    const WeaponState* selectedWeapon = nullptr;
    for (uint8_t i = 0; i < own->weapon_count; ++i) {
        const auto& weapon = own->weapons[i];
        if (weapon.weapon_id != weaponId) continue;
        selectedWeapon = &weapon;
        selectable = weapon_is_available(weapon);
    }
    if (!selectable) {
        statusBar()->showMessage("Selected weapon is carried but is not available for this engagement", 4000);
        return;
    }
    const TrackState* target = findTrack(selectedId_);
    if (!weapon_allows_engagement(target, selectedWeapon)) {
        statusBar()->showMessage(QString::fromLatin1(contact_quality_reason(target)), 4000);
        return;
    }
    if (is_bearing_only_launch(target, selectedWeapon))
        statusBar()->showMessage(selectedWeapon->spread ? "Range unknown: fired down the bearing, it may hit any ship along the line"
                                                          : "Bearing-only launch: range unknown; the seeker may lock any ship along the line", 6000);
    sendCommand(1, weaponId, selectedId_);
}
void MainWindow::deployChaff() { sendCommand(2); }
void MainWindow::fireGun() {
    const TrackState* target = selectedId_ ? findTrack(selectedId_) : nullptr;
    if (!contact_quality_allows_engagement(target)) {
        statusBar()->showMessage(QString::fromLatin1(contact_quality_reason(target)), 4000);
        return;
    }
    sendCommand(3, 2, selectedId_);
}

void MainWindow::selectContact(uint64_t id, bool takeCommand) {
    if (debugView_) return;
    selectedId_ = id;
    const TrackState* selected = findTrack(id);
    if (takeCommand && selected && selected->solution == ContactSolution::Exact && !selected->is_missile) groupFor(id);
    if (takeCommand && selected && selected->solution == ContactSolution::Exact && !selected->is_missile && controlledId_ != id) {
        controlledId_ = id;
        syncedOrders_ = false;
        weaponTable_->setRowCount(0);
        handleSnapshot(snapshot_);
    }
    plot_->setSelectedId(id);
    refreshInspector();
    refreshWeaponControls();
    refreshUnitList();
    if (receivedSnapshot_) classic_->update(snapshot_, history_, controlledId_ ? findTrack(controlledId_) : nullptr, findTrack(id), canCommand());
}

// Orders given on a map, whichever of the two it is.
void MainWindow::connectMap(TacticalPlotWidget* map) {
    connect(map, &TacticalPlotWidget::contactSelected, this, &MainWindow::pickOnMap);
    // Queued, because these open a dialog and the mouse event must finish first.
    connect(map, &TacticalPlotWidget::contactActivated, this, &MainWindow::activateOnMap, Qt::QueuedConnection);
    connect(map, &TacticalPlotWidget::contextMenuRequested, this, [this, map](uint64_t id, const QPoint& at) { showTacticalContextMenu(id, at, map); });
    connect(map, &TacticalPlotWidget::coursePlotted, this, &MainWindow::orderCourseTo);
    connect(map, &TacticalPlotWidget::routePlotted, this, &MainWindow::sendRoute);
    connect(map, &TacticalPlotWidget::unitsBoxed, this, [this](std::vector<uint64_t> units, bool add) {
        if (add) for (const uint64_t id : group_) if (std::find(units.begin(), units.end(), id) == units.end()) units.push_back(id);
        if (units.empty()) return setGroup({});
        // Stay with the unit under command when it is one of them.
        if (std::find(units.begin(), units.end(), controlledId_) == units.end()) selectContact(units.front());
        setGroup(std::move(units));
    });
    connect(map, &TacticalPlotWidget::unitToggled, this, [this](uint64_t id) {
        const TrackState* unit = findTrack(id);
        if (!unit || unit->solution != ContactSolution::Exact || unit->is_missile || unit->is_base) return pickOnMap(id);
        auto units = group_;
        if (units.empty() && controlledId_) units.push_back(controlledId_);
        if (const auto at = std::find(units.begin(), units.end(), id); at == units.end()) units.push_back(id);
        else if (id != controlledId_) units.erase(at);
        setGroup(std::move(units));
    });
    // Queued: a dialog must not open inside the map's mouse event.
    connect(map, &TacticalPlotWidget::waypointActivated, this, [this](int index) {
        const TrackState* own = canCommand() ? findTrack(controlledId_) : nullptr;
        if (own) route_editor::askOrders(this, TrackState(*own), static_cast<size_t>(index), [this](const RoutePacket& route) { sendRoute(route); });
    }, Qt::QueuedConnection);
    connect(map, &TacticalPlotWidget::waypointMenuRequested, this, [this](int index, const QPoint& at) {
        const TrackState* own = findTrack(controlledId_);
        if (own) route_editor::showMenu(this, TrackState(*own), static_cast<size_t>(index), at, canCommand(),
            [this](const RoutePacket& route) { sendRoute(route); }, [this](const RoutePacket& kept) { plot_->startRoute(kept); plot_->setFocus(); });
    });
}

void MainWindow::setGroup(std::vector<uint64_t> units, bool tell) {
    // One unit is no group, and orders are given through the one under command.
    if (units.size() < 2 || std::find(units.begin(), units.end(), controlledId_) == units.end()) units.clear();
    const bool ended = units.empty() && !group_.empty();
    group_ = std::move(units);
    groupSaved_ = false;
    plot_->setGroup(group_);
    classic_->unitMap()->setGroup(group_);
    if (tell && !group_.empty()) statusBar()->showMessage(QString("%1 units selected: course, speed, routes, EMCON and rules of engagement go to all of them. F7 keeps them together, Esc lets go").arg(group_.size()), 6000);
    else if (tell && ended) statusBar()->showMessage("Orders go to one unit again", 2500);
}

void MainWindow::groupFor(uint64_t id) {
    if (std::find(group_.begin(), group_.end(), id) != group_.end()) return;
    const TrackState* unit = findTrack(id);
    if (const auto units = group_orders::saved(snapshot_, unit ? unit->group : 0); !units.empty()) {
        const auto take = [this, units] { setGroup(units); groupSaved_ = !group_.empty(); };
        controlledId_ == id ? take() : QTimer::singleShot(0, this, take); // Once it has command.
        return;
    }
    setGroup({}, false);
}

uint8_t MainWindow::savedGroup() const {
    const TrackState* own = controlledId_ ? findTrack(controlledId_) : nullptr;
    return own && !group_orders::saved(snapshot_, own->group).empty() ? own->group : 0;
}

// Another player of the side may have changed the group, or a unit of it has landed or is lost.
void MainWindow::refreshGroup() {
    if (groupNaming_)
        if (auto* field = groupNaming_->findChild<QLineEdit*>("GroupName"); field && savedGroup() && field->property("server").toString() != groupName(savedGroup())) {
            field->setText(groupName(savedGroup())); // The suggestion asked for, or a teammate was faster.
            field->setProperty("server", field->text());
            field->selectAll();
        }
    if (group_.empty()) return;
    const uint8_t number = savedGroup();
    auto units = group_orders::saved(snapshot_, number);
    if (groupSaved_) {
        if (units != group_) { const bool kept = !units.empty(); setGroup(std::move(units), false); groupSaved_ = kept; }
        return;
    }
    auto left = group_;
    std::erase_if(left, [this](uint64_t id) { const TrackState* t = findTrack(id); return !t || t->abandoned; });
    if (left.size() != group_.size() || std::find(left.begin(), left.end(), controlledId_) == left.end()) setGroup(std::move(left), false);
    // Selected and then joined: from now on it is the saved one.
    if (!units.empty() && units.size() == group_.size() && std::is_permutation(units.begin(), units.end(), group_.begin())) { setGroup(std::move(units), false); groupSaved_ = true; }
    if (groupSaved_ && std::exchange(groupNew_, false)) nameGroup();
}

QString MainWindow::groupName(uint8_t number) const {
    for (size_t i = 0; number && i < snapshot_.track_count; ++i)
        if (snapshot_.tracks[i].group == number && snapshot_.tracks[i].group_name[0]) return QString::fromUtf8(snapshot_.tracks[i].group_name);
    return QString("Group %1").arg(number);
}

// GR-098: the field holds the server's suggestion, or the name it has. Another suggestion comes with a later picture.
void MainWindow::nameGroup() {
    const uint8_t number = savedGroup();
    if (!canCommand() || !number) return void(statusBar()->showMessage("Take command of a unit in a group first", 3000));
    if (groupNaming_) groupNaming_->close();
    auto* dialog = new QDialog(this);
    groupNaming_ = dialog;
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowTitle("Name the Group");
    auto* column = new QVBoxLayout(dialog);
    column->addWidget(new QLabel(QString("%1 units").arg(group_orders::saved(snapshot_, number).size()), dialog));
    auto* field = new QLineEdit(groupName(number), dialog);
    field->setObjectName("GroupName");
    field->setMaxLength(23);
    field->setMinimumWidth(260);
    field->setProperty("server", field->text());
    field->selectAll();
    column->addWidget(field);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, dialog);
    auto* another = buttons->addButton("Suggest Another", QDialogButtonBox::ActionRole);
    column->addWidget(buttons);
    const uint64_t unit = controlledId_;
    connect(another, &QPushButton::clicked, this, [this, unit] { orderGroup(unit, GroupOrder::Name); });
    connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
    connect(buttons, &QDialogButtonBox::accepted, dialog, [this, dialog, field, unit] {
        const QString name = field->text().trimmed();
        if (!name.isEmpty() && name != field->property("server").toString()) orderGroup(unit, GroupOrder::Name, 0, name);
        dialog->accept();
    });
    dialog->show();
}

void MainWindow::orderGroup(uint64_t unit, GroupOrder order, uint64_t with, const QString& name) {
    CommandPacket command{};
    command.controlled_id = static_cast<uint32_t>(unit);
    command.group_order = order;
    command.group_with = static_cast<uint32_t>(with);
    std::snprintf(command.name, sizeof(command.name), "%s", name.toUtf8().constData());
    sendPacket(&command, sizeof(command), "Group order not sent");
}

std::vector<const TrackState*> MainWindow::groupUnits() const {
    std::vector<const TrackState*> units;
    if (std::find(group_.begin(), group_.end(), controlledId_) == group_.end()) return units;
    for (const uint64_t id : group_)
        if (const TrackState* t = findTrack(id); t && t->solution == ContactSolution::Exact && !t->is_missile && !t->abandoned) units.push_back(t);
    return units;
}

void MainWindow::joinGroup() {
    if (group_.size() < 2) {
        statusBar()->showMessage("Select several units first: hold Shift and drag a box around them, or Shift-click each", 5000);
        return;
    }
    if (!canCommand()) return;
    groupSaved_ = false; // Until the server has them all together.
    groupNew_ = true;
    orderGroup(controlledId_, GroupOrder::Join, controlledId_);
    for (const uint64_t id : group_) if (id != controlledId_) orderGroup(id, GroupOrder::Join, controlledId_);
    statusBar()->showMessage(QString("%1 units joined: click one of them to command them all, F8 splits them").arg(group_.size()), 5000);
}

// GR-089. The unit under command is the guide, the others of its group take station on it.
void MainWindow::showFormation() {
    const TrackState* own = canCommand() ? findTrack(controlledId_) : nullptr;
    if (!own || own->is_base) {
        statusBar()->showMessage("Take command of the ship the others are to keep station on first", 4000);
        return;
    }
    if (!formation_) formation_ = new FormationEditor([this](const CommandPacket& order) {
        return canCommand() && sendPacket(&order, sizeof(order), "Station not ordered");
    }, this);
    formation_->open(snapshot_, controlledId_, group_, true);
}

void MainWindow::splitGroup() {
    if (!canCommand()) return;
    const uint8_t number = savedGroup();
    if (number) orderGroup(controlledId_, GroupOrder::Split);
    const bool had = number || !group_.empty();
    setGroup({}, false);
    statusBar()->showMessage(number ? groupName(number) + " split" : had ? "Orders go to one unit again" : "This unit is in no group", 3000);
}

// GR-111: own units under their name, their tactical callsign or both, wherever the client shows them.
void MainWindow::labelUnits(SnapshotPacket& picture) const {
    if (unitNames_ == UnitNames::Names) return;
    const auto label = [this](auto& text, const char* callsign) {
        if (!callsign[0]) return;
        const std::string called = unitNames_ == UnitNames::Callsigns ? std::string(callsign) : player_name::clean(text, "", sizeof(text) - 4 - std::strlen(callsign)) + " (" + callsign + ")";
        std::snprintf(text, sizeof(text), "%s", called.c_str());
    };
    for (size_t i = 0; i < picture.track_count; ++i) label(picture.tracks[i].label, picture.tracks[i].tactical);
    for (auto& plane : picture.aircraft) label(plane.name, plane.tactical);
}

void MainWindow::orderCallsign(uint64_t unit, const QString& callsign) {
    CommandPacket command{};
    command.controlled_id = static_cast<uint32_t>(unit);
    command.set_callsign = 1;
    std::snprintf(command.name, sizeof(command.name), "%s", callsign.toUtf8().constData());
    sendPacket(&command, sizeof(command), "Callsign not sent");
}

// For the unit under command, or all that are selected.
void MainWindow::nameCallsign() {
    const TrackState* own = controlledId_ ? findTrack(controlledId_) : nullptr;
    if (!canCommand() || !own) return void(statusBar()->showMessage("Take command of a unit first", 3000));
    std::vector<uint64_t> units;
    for (const TrackState* t : groupUnits()) units.push_back(t->id);
    if (units.empty()) units.push_back(own->id);
    auto* dialog = new QDialog(this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowTitle("Tactical Callsign");
    auto* column = new QVBoxLayout(dialog);
    auto* about = new QLabel(QString("%1. Only your side sees it. [num] counts the units: EAGLE-[num] gives EAGLE-1, EAGLE-2.")
        .arg(units.size() == 1 ? QString::fromUtf8(own->label).toHtmlEscaped() : QString("%1 units").arg(units.size())), dialog);
    about->setWordWrap(true);
    column->addWidget(about);
    auto* field = new QLineEdit(QString::fromUtf8(own->tactical), dialog);
    if (units.size() > 1) field->setText(field->text().section('-', 0, 0) + "-[num]");
    field->setMaxLength(23);
    field->setMinimumWidth(320);
    field->selectAll();
    column->addWidget(field);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, dialog);
    auto* another = buttons->addButton("Suggest Another", QDialogButtonBox::ActionRole);
    auto* rules = buttons->addButton("By the Rules", QDialogButtonBox::ResetRole);
    rules->setToolTip("Back to what callsigns.json says for its country and type");
    column->addWidget(buttons);
    const naming::Named unit{side_, own->nationality, naming::Tradition::Other, static_cast<naming::UnitType>(own->unit_type), own->class_name};
    connect(another, &QPushButton::clicked, dialog, [this, field, unit] {
        std::string problem;
        try {
            const auto all = naming::load(ScenarioEditor::dataRoot(), problem);
            auto asked = unit;
            asked.tradition = naming::tradition_of(all, {unit.country}, side_);
            std::vector<std::string> used;
            for (size_t i = 0; i < snapshot_.track_count; ++i) if (const std::string called = snapshot_.tracks[i].tactical; !called.empty()) used.push_back(called.substr(0, called.find_first_of("- ")));
            field->setText(QString::fromStdString(naming::callsign_word(all, asked, used, QRandomGenerator::global()->generate64())) + "-[num]");
        } catch (const std::exception& error) { statusBar()->showMessage(QString("No suggestion: %1").arg(error.what()), 5000); }
    });
    connect(rules, &QPushButton::clicked, dialog, [this, dialog, units] { for (const uint64_t id : units) orderCallsign(id, {}); dialog->accept(); });
    connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
    connect(buttons, &QDialogButtonBox::accepted, dialog, [this, dialog, field, units] {
        if (const QString text = field->text().trimmed(); !text.isEmpty()) for (const uint64_t id : units) orderCallsign(id, text);
        dialog->accept();
    });
    dialog->show();
}

// A player's own conventions, for the units that no other player commands. The others keep what they are called.
void MainWindow::loadCallsigns() {
    if (!canCommand()) return;
    ClientSettings settings;
    const auto own = player_folder::of(ScenarioEditor::dataRoot());
    const QString path = QFileDialog::getOpenFileName(this, "Load Callsign Rules", settings.value("callsigns/file", QString::fromStdString(media::utf8(own))).toString(), "Callsign rules (*.json)");
    if (path.isEmpty()) return;
    std::vector<naming::CallsignRule> rules;
    naming::Catalog all;
    try {
        std::string problem;
        rules = naming::read_rules(std::filesystem::path(path.toStdU16String()));
        all = naming::load(ScenarioEditor::dataRoot(), problem);
    } catch (const std::exception& error) { QMessageBox::warning(this, "Load Callsign Rules", QString("This file cannot be used.\n\n%1").arg(error.what())); return; }
    settings.setValue("callsigns/file", path);
    int changed = 0;
    const auto apply = [&](uint64_t id, const char* country, uint8_t type, const char* class_name) {
        if (const QString who = commander(id); !who.isEmpty() && who != playerName_ && lobby_.mates().contains(who)) return;
        const auto* rule = naming::rule_for(rules, {side_, country, naming::tradition_of(all, {country}, side_), static_cast<naming::UnitType>(type), class_name});
        if (rule) { orderCallsign(id, QString::fromStdString(rule->callsign)); ++changed; }
    };
    for (size_t i = 0; i < snapshot_.track_count; ++i) if (const auto& t = snapshot_.tracks[i]; t.tactical[0]) apply(t.id, t.nationality, t.unit_type, t.class_name);
    for (const auto& plane : snapshot_.aircraft) if (plane.tactical[0]) apply(plane.id, plane.nationality, plane.unit_type, plane.class_name);
    statusBar()->showMessage(changed ? QString("New callsigns for %1 units").arg(changed) : QString("No rule in this file fits one of your units"), 6000);
}

// GR-114: what is in each tube. Another weapon can be ordered into it.
void MainWindow::addTubeItems(QMenu* menu, const TrackState& boat) {
    const auto name = [&](uint8_t id) {
        for (uint8_t i = 0; i < boat.weapon_count; ++i) if (boat.weapons[i].weapon_id == id) return QString::fromUtf8(boat.weapons[i].name).replace("&", "&&");
        return QString("empty");
    };
    const auto time = [](float sec) { return QString("%1:%2").arg(static_cast<int>(sec) / 60).arg(static_cast<int>(sec) % 60, 2, 10, QChar('0')); };
    for (uint8_t n = 0; n < boat.tube_count; ++n) {
        const TubeState& tube = boat.tubes[n];
        QString text = QString("Tube %1: ").arg(n + 1) + name(tube.loaded);
        if (tube.next != 255) text += QString(" ← %1, %2").arg(name(tube.next), tube.ready_sec > 0.0f ? "in " + time(tube.ready_sec) : QString("waiting for the crew"));
        auto* choices = menu->addMenu(text);
        for (uint8_t i = 0; i < boat.weapon_count; ++i) {
            const auto& weapon = boat.weapons[i];
            if (weapon.weapon_id >= 64 || !(tube.fits >> weapon.weapon_id & 1)) continue;
            auto* action = choices->addAction(QString("%1 (%2 aboard)").arg(name(weapon.weapon_id)).arg(weapon.ammo));
            action->setCheckable(true);
            action->setChecked((tube.next != 255 ? tube.next : tube.loaded) == weapon.weapon_id);
            action->setEnabled(canCommand() && weapon.ammo && !action->isChecked());
            connect(action, &QAction::triggered, this, [this, unit = boat.id, n, id = weapon.weapon_id] {
                CommandPacket command{};
                command.controlled_id = static_cast<uint32_t>(unit);
                command.change_tube = static_cast<uint8_t>(n + 1);
                command.weapon_slot = id;
                sendPacket(&command, sizeof(command), "Order not sent");
            });
        }
    }
    menu->setToolTip("Reloading a tube takes 3 minutes, changing what is in it 9.");
}

void MainWindow::addGroupItems(QMenu* menu) {
    const uint8_t number = savedGroup();
    QAction* join = menu->addAction("Join Group");
    join->setEnabled(canCommand());
    connect(join, &QAction::triggered, this, [this] { joinGroup(); });
    QAction* name = menu->addAction("Name Group…");
    name->setEnabled(canCommand() && number);
    connect(name, &QAction::triggered, this, [this] { nameGroup(); });
    QAction* leave = menu->addAction("Leave Group");
    leave->setEnabled(canCommand() && number);
    connect(leave, &QAction::triggered, this, [this] {
        orderGroup(controlledId_, GroupOrder::Leave);
        setGroup({}, false);
        statusBar()->showMessage("The unit has left its group", 3000);
    });
    QAction* split = menu->addAction("Split Group");
    split->setEnabled(canCommand() && (number || !group_.empty()));
    connect(split, &QAction::triggered, this, [this] { splitGroup(); });
    if (const auto numbers = group_orders::saved_numbers(snapshot_); !numbers.empty()) {
        menu->addSeparator();
        for (const uint8_t n : numbers) {
            const auto units = group_orders::saved(snapshot_, n);
            const TrackState* first = findTrack(units.front());
            const uint64_t taken = n == number ? controlledId_ : units.front();
            QAction* take = menu->addAction(QString("%1: %2 and %3 more").arg(groupName(n).replace("&", "&&")).arg(QString::fromUtf8(first->label).replace("&", "&&")).arg(units.size() - 1));
            take->setCheckable(true);
            take->setChecked(n == number && groupSaved_);
            connect(take, &QAction::triggered, this, [this, taken] { setGroup({}, false); selectContact(taken); });
        }
        menu->addSeparator();
    }
    connect(menu->addAction("Formation Editor…"), &QAction::triggered, this, [this] { showFormation(); });
    menu->addSeparator();
    connect(menu->addAction("Select Units with a Box"), &QAction::triggered, this, [this] { plot_->setTool(MapTool::SelectBox); plot_->setFocus(); });
}

// Each kind of theme remembers its own symbols: silhouettes for Classic, MIL-STD-2525 for the rest.
void MainWindow::applySymbols() {
    const bool classic = theme::current().classic;
    const int stored = ClientSettings().value(classic ? "map/classic_symbols" : "map/symbol_lines", classic ? 2 : 0).toInt();
    const auto fill = static_cast<SymbolFill>(std::clamp(stored, 0, 2));
    plot_->setSymbolFill(fill);
    for (QAction* action : symbolChoices_->actions()) action->setChecked(action->data().toInt() == static_cast<int>(fill));
}

QString MainWindow::layoutKey() const { return classic_->shown() ? "layout/classic" : "layout/panels"; }

std::vector<QDockWidget*> MainWindow::allPanels() const {
    std::vector<QDockWidget*> all(upperPanels_);
    all.insert(all.end(), lowerPanels_.begin(), lowerPanels_.end());
    if (classic_->shown()) all.insert(all.end(), classic_->docks().begin(), classic_->docks().end());
    return all;
}

QMenu* MainWindow::buildControlsMenu() {
    auto* menu = new QMenu("Simple or Advanced", this);
    controlsChoice_ = new QActionGroup(menu);
    for (const auto& [text, simple] : {std::pair{"Simple Controls", true}, {"Advanced Controls", false}}) {
        QAction* action = menu->addAction(text);
        action->setCheckable(true);
        action->setData(simple);
        controlsChoice_->addAction(action);
        connect(action, &QAction::triggered, this, [this, simple = simple] { chooseSimple(simple); });
    }
    return menu;
}

void MainWindow::setSimple(bool simple) {
    simple_ = simple;
    for (QMenu* menu : tornMenus_) menu->hideTearOffMenu(); // It may not belong to these controls.
    for (QAction* action : advancedOnly_) action->setVisible(!simple);
    for (QAction* action : simpleOnly_) action->setVisible(simple);
    sideWeaponsRow_->setVisible(simple);
    sensorTable_->setVisible(!simple);
    doctrineSection_->setVisible(!simple);
    doctrineSection_->setWindowShown(!simple && !mapOnlyAction_->isChecked());
    // Intermittent is left to Advanced; a unit that has it still shows it.
    const int intermittent = static_cast<int>(EmconMode::Intermittent);
    if (auto* model = qobject_cast<QStandardItemModel*>(emcon_->model())) model->item(intermittent)->setEnabled(!simple);
    if (auto* list = qobject_cast<QListView*>(emcon_->view())) list->setRowHidden(intermittent, simple);
    const TrackState* own = controlledId_ ? findTrack(controlledId_) : nullptr;
    refreshElevation(own);
    refreshFlight(own);
    refreshUnitCard(own);
    if (loader_) loader_->setCanEdit(!simple);
    for (QAction* action : controlsChoice_->actions()) action->setChecked(action->data().toBool() == simple);
}

void MainWindow::chooseSimple(bool simple) {
    ClientSettings settings;
    play_view::store(settings, simple);
    setSimple(simple);
    statusBar()->showMessage(simple ? "Simple Controls: the usual orders only. Game > Advanced Controls shows everything again"
        : "Advanced Controls: everything is shown. Game > Simple Controls goes back", 5000);
}

// WRA for the whole side at once, against aircraft, ships and submarines alike.
void MainWindow::orderSideWeapons(int control) {
    if (!canCommand() || control > static_cast<int>(WeaponControlStatus::Free)) return;
    Doctrine wanted = snapshot_.side_doctrine;
    uint32_t set = 0;
    for (const auto field : WEAPON_CONTROLS) { wanted[field] = static_cast<uint8_t>(control); set |= doctrine_bit(field); }
    sendRules(DoctrineScope::Side, 0, set, 0, wanted);
    doctrineEdited_.start();
}

QString MainWindow::customOrders(const TrackState& own) const {
    QStringList custom;
    const auto differs = [&](DoctrineField field) { return own.doctrine[field] != snapshot_.side_doctrine[field]; };
    if (std::any_of(std::begin(WEAPON_CONTROLS), std::end(WEAPON_CONTROLS), differs))
        custom << QString("its own WRA (%1)").arg(QString::fromStdString(game_doctrine::wra_text(own.doctrine)));
    else if (own.doctrine_own) custom << "its own doctrine";
    for (const auto& mission : snapshot_.missions)
        if (own.mission && mission.id == own.mission) custom << "mission " + QString::fromUtf8(mission.name);
    bool intervals = false, unlike = false; // Radar on and sonar quiet is nothing special.
    for (const auto family : {SensorFamily::Radar, SensorFamily::Sonar}) {
        const SensorState* first = nullptr;
        for (uint8_t i = 0; i < own.sensor_count; ++i) {
            const SensorState& sensor = own.sensors[i];
            if (sensor.family != family || !sensor.controllable) continue;
            if (!first) first = &sensor;
            intervals |= sensor.mode == EmconMode::Intermittent;
            unlike |= sensor.mode != first->mode;
        }
    }
    if (unlike) custom << "radars or sonars set one by one";
    else if (intervals) custom << "radar or sonar at intervals";
    return custom.isEmpty() ? QString() : "Custom orders: " + custom.join("; ");
}

void MainWindow::readMapScheme() {
    const ClientSettings settings;
    const bool classic = theme::current().classic;
    // Before themes existed, only ONC and Dark Blue were a choice of their own.
    const int earlier = classic ? -1 : settings.value("map/scheme", -1).toInt();
    mapScheme_ = settings.value(map_scheme_key(classic), earlier == 0 || earlier == 1 ? earlier : -1).toInt();
    if (!map_scheme_choice(mapScheme_)) mapScheme_ = -1;
    for (QAction* action : mapColorChoices_->actions()) action->setChecked(action->data().toInt() == mapScheme_);
}

void MainWindow::applyMapScheme() {
    auto scheme = mapScheme_ < 0 ? theme::current().chart : static_cast<MapColorScheme>(mapScheme_);
    // Paper-chart land goes with filled symbols. Lines need a dark background.
    if (mapScheme_ < 0 && scheme == MapColorScheme::Cmo && plot_->symbolFill() == SymbolFill::Filled) scheme = MapColorScheme::CmoChart;
    plot_->setMapColorScheme(scheme);
    plot_->setCadrgLand(scheme == MapColorScheme::CmoChart);
}

void MainWindow::setTheme(const Theme& choice) {
    if (choice.classic != theme::current().classic) { // Other windows, so each has a layout of its own.
        setMapOnly(false);
        ClientSettings().setValue(layoutKey(), saveState(LayoutVersion));
        theme::apply(*qApp, choice);
        classic_->setShown(choice.classic);
        timeBar_->setVisible(!choice.classic);
        stackPanels();
        restoreLayout(ClientSettings().value(layoutKey()).toByteArray());
        plot_->setOverviewVisible(!choice.classic && ClientSettings().value("map/overview", true).toBool());
        overviewAction_->setEnabled(!choice.classic);
        readMapScheme();
        applySymbols();
    } else theme::apply(*qApp, choice);
    ClientSettings().setValue("theme", choice.key);
    applyMapScheme();
    staffPanel_->refreshTheme();
    takeover_->refreshTheme();
    // Lists carry their own colors: fill them again.
    weaponTable_->setRowCount(0);
    if (receivedSnapshot_) handleSnapshot(snapshot_);
}

// Default arrangement: one column on the right with two stacks of tabs.
void MainWindow::stackPanels() {
    for (auto* group : {&upperPanels_, &lowerPanels_})
        for (QDockWidget* dock : *group) {
            dock->setFloating(false);
            addDockWidget(Qt::RightDockWidgetArea, dock);
            dock->show();
        }
    splitDockWidget(upperPanels_.front(), lowerPanels_.front(), Qt::Vertical);
    for (auto* group : {&upperPanels_, &lowerPanels_}) {
        for (size_t i = 1; i < group->size(); ++i) tabifyDockWidget((*group)[i - 1], (*group)[i]);
    }
    if (classic_->shown()) { // The usual panels wait behind the buttons of the Report window.
        for (auto* group : {&upperPanels_, &lowerPanels_}) for (QDockWidget* dock : *group) dock->hide();
        classic_->arrange();
        return;
    }
    commandDock_->raise(); // Until something is selected.
    unitDock_->raise();
    resizeDocks({unitDock_}, {370}, Qt::Horizontal);
    resizeDocks({unitDock_, commandDock_}, {260, 590}, Qt::Vertical);
}

void MainWindow::showPanel(QDockWidget* dock) {
    setMapOnly(false);
    dock->show();
    dock->raise();
}

void MainWindow::showSection(PanelSection* section) {
    setMapOnly(false);
    if (!section->isPoppedOut()) showPanel(commandDock_);
    section->reveal();
    // The section has its new height only after the layout has run.
    if (!section->isPoppedOut())
        QTimer::singleShot(0, this, [this, section] {
            if (auto* scroll = qobject_cast<QScrollArea*>(commandDock_->widget())) scroll->ensureWidgetVisible(section, 0, 0);
        });
}

void MainWindow::restoreLayout(const QByteArray& state) {
    restoringLayout_ = true;
    restoreState(state, LayoutVersion);
    timeBar_->setVisible(!classic_->shown()); // Whatever the theme was when it was saved.
    restoringLayout_ = false;
}

void MainWindow::setMapOnly(bool on) {
    if (on == mapOnlyState_.isEmpty()) {
        if (on) {
            mapOnlyState_ = saveState(LayoutVersion);
            for (QDockWidget* dock : allPanels()) dock->hide();
            for (PanelSection* section : sections_) section->setWindowShown(false);
        } else {
            restoreLayout(std::exchange(mapOnlyState_, QByteArray{}));
            for (PanelSection* section : sections_) section->setWindowShown(!simple_ || section != doctrineSection_);
        }
    }
    mapOnlyAction_->setChecked(on);
}

// A click on the map. Bring the matching panel forward, but only in place of the
// other one.
void MainWindow::pickOnMap(uint64_t id) {
    if (debugView_) return;
    selectContact(id);
    const TrackState* track = findTrack(id);
    QDockWidget* wanted = track && track->solution == ContactSolution::Exact && !track->is_missile
        ? commandDock_ : contactDock_;
    QDockWidget* other = wanted == contactDock_ ? commandDock_ : contactDock_;
    if (!other->visibleRegion().isEmpty() && tabifiedDockWidgets(other).contains(wanted)) wanted->raise();
}

void MainWindow::activateOnMap(uint64_t id) {
    if (debugView_) return;
    const TrackState* track = findTrack(id);
    if (!track || track->is_missile) return;
    if (id != selectedId_) selectContact(id);
    if (track->solution == ContactSolution::Exact) showPanel(commandDock_);
    else allocateWeapons();
}

void MainWindow::inspectContact(uint64_t id) {
    if (debugView_) return;
    selectContact(id);
    showPanel(contactDock_);
}

// GR-077. A picture only once the server says what the contact is.
void MainWindow::showContactMedia(const TrackState* track) {
    const auto entry = track
        ? pictures_.find(track->catalog_id, track->platform_domain, track->class_name, track->is_missile) : std::nullopt;
    const QString picture = entry ? QString::fromStdString(media::utf8(entry->picture)) : QString{};
    const QString key = !track ? QString{} : picture + "|" + (entry ? QString::fromStdString(media::utf8(entry->description)) : QString{});
    if (key == shownPicture_) return;
    shownPicture_ = key;
    if (track) contactPicture_->showPicture(picture); else contactPicture_->showNothing();
    contactDescription_->clear(); contactDescription_->hide();
    if (!entry) return;
    if (!entry->description.empty()) {
        QFile file(QString::fromStdString(media::utf8(entry->description)));
        if (file.open(QIODevice::ReadOnly)) {
            contactDescription_->setText(QString::fromUtf8(file.read(8000)).trimmed());
            contactDescription_->show();
        }
    }
}

const TrackState* MainWindow::findTrack(uint64_t id) const {
    for (size_t i = 0; i < snapshot_.track_count; ++i)
        if (snapshot_.tracks[i].id == id) return &snapshot_.tracks[i];
    return nullptr;
}

void MainWindow::refreshWeaponControls() {
    if (!weaponTable_ || !engageButton_) return;
    const TrackState* own = controlledId_ ? findTrack(controlledId_) : nullptr;
    const int row = weaponTable_->currentRow();
    bool ready = false;
    const WeaponState* selectedWeapon = nullptr;
    if (own && row >= 0 && weaponTable_->item(row, 0)) {
        const uint32_t weaponId = weaponTable_->item(row, 0)->data(Qt::UserRole).toUInt();
        for (uint8_t i = 0; i < own->weapon_count; ++i) {
            const auto& weapon = own->weapons[i];
            if (weapon.weapon_id == weaponId) {
                selectedWeapon = &weapon;
                ready = weapon_is_available(weapon);
                break;
            }
        }
    }
    plot_->setSelectedWeapon(selectedWeapon ? selectedWeapon->weapon_id : -1); // Its range ring.
    const TrackState* target = selectedId_ ? findTrack(selectedId_) : nullptr;
    const bool targetValid = weapon_allows_engagement(target, selectedWeapon);
    const bool bearingLaunch = is_bearing_only_launch(target, selectedWeapon);
    engageButton_->setText(bearingLaunch ? "Launch Down Bearing…" : "Engage Contact…");
    engageButton_->setEnabled(!debugView_ && connected_ && ready && targetValid);
    contactEngage_->setVisible(target && target->solution != ContactSolution::Exact && !target->is_missile);
    contactEngage_->setEnabled(canCommand());
    engageButton_->setToolTip(!targetValid ? QString::fromLatin1(contact_quality_reason(target))
        : !ready ? QStringLiteral("Select an available weapon")
        : bearingLaunch ? QStringLiteral("Range unknown: the seeker searches along the bearing and may lock any ship it finds")
        : QStringLiteral("Server validates the command"));
}

void MainWindow::refreshInspector() {
    if (!selectedId_ || !inspectorText_) { showContactMedia(nullptr); return; }
    const TrackState* track = findTrack(selectedId_);
    bool historical = false;
    TrackState historicTrack{};
    if (!track) {
        const auto it = history_.records.find(selectedId_);
        if (it != history_.records.end()) {
            historicTrack = it->second.track;
            track = &historicTrack;
            historical = true;
        }
    }
    showContactMedia(track);
    if (!track) {
        inspectorText_->setText("Contact is no longer available.");
        return;
    }

    const bool friendly = track->solution == ContactSolution::Exact;
    const bool bearingOnly = track->solution == ContactSolution::BearingOnly;
    const bool passiveFix = track->solution == ContactSolution::PassiveFix;
    const TrackState* own = controlledId_ ? findTrack(controlledId_) : nullptr;

    const QString affiliation = friendly ? "FRIENDLY" :
        track->affiliation == ContactAffiliation::Friendly ? "FRIENDLY" :
        track->affiliation == ContactAffiliation::Neutral ? "NEUTRAL" :
        track->affiliation == ContactAffiliation::Hostile ? "HOSTILE" : "UNKNOWN";
    const QString solutionName = friendly ? "OWN UNIT" :
                                 bearingOnly ? "ESM BEARING" :
                                 passiveFix ? "PASSIVE FIX" :
                                  track->solution == ContactSolution::ActiveSonarEcho ? "SONAR ECHO OR MAGNETIC CONTACT" :
                                 track->solution == ContactSolution::RadarTrack ?
                                     "RADAR TRACK" :
                                 "CONTACT";

    QString bearingRange = "Bearing: UNKNOWN<br>Range: UNKNOWN";
    if (bearingOnly) {
        // A single ESM observation supplies bearing but no range. Do not
        // derive distance from the display-only placeholder position.
        bearingRange = QString("Bearing (LOB): %1°<br>Range: UNKNOWN")
                           .arg(track->bearing_deg, 0, 'f', 1);
    } else if (own) {
        // For positional contacts, x/y is already the viewer-owned contact
        // estimate. Computing range/bearing from it cannot reveal truth state.
        const double range = geo::distance(*own, *track), bearing = geo::bearing(*own, *track);
        bearingRange = QString("Bearing: %1°<br>%2: %3 nm")
                           .arg(bearing, 0, 'f', 1)
                           .arg(friendly ? "Range" : "Estimated range")
                           .arg(range, 0, 'f', 1);
    }

    QString details;
    details += QString("<b>%1</b><br>").arg(QString::fromUtf8(track->label).toHtmlEscaped());
    // Non-friendly TrackState.id is a random side-scoped public handle.
    // Never display it; own-unit IDs remain authoritative to their owner.
    if (friendly)
        details += QString("Own-unit ID: %1<br>").arg(static_cast<qulonglong>(track->id));
    if (track->claim[0]) {
        const int minutes = static_cast<int>(track->claim_age_sec / 60.0f);
        details += QString("<b>Says it is: \"%1\"</b> <i>(not confirmed, %2)</i><br>").arg(QString::fromUtf8(track->claim).toHtmlEscaped(), minutes ? QString("%1 min ago").arg(minutes) : QString("just now"));
    }
    if (!friendly && !historical && track->has_transponder) { // GR-103.
        const QString kind = track->platform_domain == PlatformDomain::Air ? "IFF" : track->platform_domain == PlatformDomain::Surface ? "AIS" : "Transponder";
        const int minutes = static_cast<int>(track->signal_age_sec / 60.0f);
        details += !track->signal[0] ? QString("%1: nothing received<br>").arg(kind)
            : QString("<b>%1: \"%2\"</b> <i>(not confirmed%3)</i><br>").arg(kind, QString::fromUtf8(track->signal).toHtmlEscaped(), minutes ? QString(", %1 min ago").arg(minutes) : QString{});
    }
    details += QString("Affiliation: %1<br>Status: %2<br>Solution: %3<br>")
                   .arg(affiliation)
                   .arg(track->lost ? QString::fromStdString("CONTACT LOST, " + contact_aging::text(*track).substr(5) + " ago") : QString("CURRENT"))
                   .arg(solutionName);
    details += bearingRange + "<br>";

    if (!friendly) {
        const TrackState* seer = track->seen_by ? findTrack(track->seen_by) : nullptr; // GR-082.
        if (const auto source = link_presentation::source(*track, seer ? seer->label : ""); !source.empty()) details += QString::fromStdString(source).toHtmlEscaped() + "<br>";
        if (track->unshared) details += "Not shared: some of your units have had no report of it, and cannot fire at it<br>";
        details += QString("Game track quality: %1<br>")
                       .arg(QString::fromLatin1(contact_quality_name(track->fcs_quality)));
        if (!historical)
            details += QString("%1<br>").arg(QString::fromLatin1(contact_quality_reason(track)));
        details += QString("%1: %2 s ago<br>")
                       .arg("Last report")
                       .arg(track->solution_age_sec, 0, 'f', 1);
        const auto esmState = esm_presentation_state(*track);
        details += QString("ESM evidence: %1 (%2 live / %3 retained LOBs)<br>")
                       .arg(QString::fromLatin1(esm_inspector_status(esmState)))
                       .arg(static_cast<int>(track->esm_live_bearing_count))
                       .arg(static_cast<int>(track->esm_bearing_count));
        if (track->emitter[0])
            details += QString("Emitter: %1<br>").arg(QString::fromUtf8(track->emitter,
                static_cast<int>(strnlen(track->emitter, sizeof(track->emitter)))).toHtmlEscaped());
    }

    if (!friendly && track->elevation_known)
        details += QString("Measured altitude: about %1 ft<br>")
                       .arg(std::round(track->elevation_m / 0.3048 / 100.0) * 100.0, 0, 'f', 0);
    if (passiveFix || track->solution == ContactSolution::RadarTrack ||
        track->solution == ContactSolution::ActiveSonarEcho) {
        details += QString("Uncertainty: ±%1 / %2 nm<br>")
                       .arg(track->uncertainty_major_nm, 0, 'f', 2)
                       .arg(track->uncertainty_minor_nm, 0, 'f', 2);
        if (track->settling_sec > 5.0f && !track->lost) // GR-083.
            details += QString("Still settling: track it for another %1<br>").arg(QString::fromStdString(link_presentation::span(track->settling_sec)));
    }

    if (track->motion_known) {
        details += QString("Course: %1°<br>Speed: %2 kt<br>")
                       .arg(track->heading_deg, 0, 'f', 1)
                       .arg(track->speed_kts, 0, 'f', 1);
    } else {
        details += "Course: UNKNOWN<br>Speed: UNKNOWN<br>";
    }

    const auto arrival = [](const TrackState& weapon) {
        return weapon.missile_estimated_impact_sec < 0.0f ? QString("unknown")
            : "about " + QString::fromStdString(staff::clock_text(weapon.missile_estimated_impact_sec));
    };
    const auto shown = [](const TrackState* named) {
        return named ? QString::fromStdString(staff::track_name(*named)).toHtmlEscaped() : QString("UNKNOWN");
    };
    if (!historical && friendly && track->is_missile) {
        details += QString("Target: %1<br><b>Time to impact: %2</b><br>")
                       .arg(shown(staff::track_with_id(snapshot_, track->weapon_target_id)), arrival(*track));
        if (track->seeker != SeekerState::Silent)
            details += QString("Seeker: %1, %2° to each side, reaches %3 nm%4<br>").arg(track->seeker == SeekerState::Locked ? "<b>locked on</b>" : "searching")
                .arg(track->seeker_half_deg, 0, 'f', 0).arg(track->seeker_nm, 0, 'f', 1).arg(track->is_submarine || track->elevation_m < 0.0f ? "" : " against a large ship");
        if (track->torpedo_speed != TorpedoSpeed::Automatic)
            details += QString("Speed setting: %1%2<br>").arg(track->torpedo_speed == TorpedoSpeed::Fast ? "fast" : track->torpedo_speed == TorpedoSpeed::Medium ? "medium" : "slow",
                track->on_wire ? ", on its wire" : "");
    } else if (!historical && track->inbound != InboundThreat::None) {
        details += QString("%1: %2<br>").arg(track->inbound == InboundThreat::Inbound ? "Heading for" : "Within weapon range of",
            shown(staff::track_with_id(snapshot_, track->weapon_target_id)));
        if (track->inbound == InboundThreat::Inbound)
            details += QString("<b>Time to impact: %1</b><br>").arg(arrival(*track));
    }
    // Every weapon on its way to the same place, or to the unit selected.
    const bool weapon = track->is_missile || track->inbound == InboundThreat::Inbound;
    const auto salvo = historical ? std::vector<const TrackState*>{}
        : staff::weapons_at(snapshot_, weapon ? track->weapon_target_id : track->id);
    if (salvo.size() > (weapon ? 1u : 0u)) {
        constexpr size_t Listed = 12;
        details += QString("<b>%1 (%2)</b><br>").arg(weapon ? "All weapons at this target" : friendly ? "Inbound weapons" : "Weapons in flight at it")
                       .arg(salvo.size());
        for (size_t i = 0; i < salvo.size() && i < Listed; ++i)
            details += QString("&nbsp;&nbsp;%1%2: %3<br>").arg(shown(salvo[i]),
                salvo[i]->solution == ContactSolution::Exact ? QString(" #%1").arg(static_cast<qulonglong>(salvo[i]->id)) : QString{},
                arrival(*salvo[i]));
        if (salvo.size() > Listed) details += QString("&nbsp;&nbsp;and %1 more<br>").arg(salvo.size() - Listed);
    }

    if (friendly && track->is_missile) {
        // A weapon in flight has no hull, EMCON or ammunition to report.
    } else if (friendly) {
        const auto emconSummary = summarize_ship_emcon(track->sensors, track->sensor_count);
        const QString emconText = emconSummary == EmconDisplayMode::Mixed ? QStringLiteral("Mixed") :
            emconSummary == EmconDisplayMode::Unavailable
                ? QString::fromLatin1(emcon_mode_name(track->radar_emcon))
                : QString::fromLatin1(emcon_mode_name(static_cast<EmconMode>(emconSummary)));
        if (track->tactical[0]) details += "Tactical callsign: " + QString::fromUtf8(track->tactical).toHtmlEscaped() + "<br>";
        if (track->callsign[0] && track->is_aircraft) details += "On the radio: " + QString::fromUtf8(track->callsign).toHtmlEscaped() + "<br>";
        details += QString("Ship EMCON: %1<br>Radar emission: %2<br>Hull: %3 / %4<br>"
                           "Missile ammunition: %5<br>Secondary ammunition: %6<br>Gun ammunition: %7")
                       .arg(emconText)
                       .arg(track->radar_damaged ? "Unavailable (damaged)" :
                            track->radar_active ? "Transmitting" : "Not transmitting")
                       .arg(track->dp).arg(track->max_dp)
                       .arg(track->missile_ammo).arg(track->alt_missile_ammo).arg(track->gun_ammo);
    } else {
        details += QString("Emitter observed: %1<br>Platform ID: %2")
                       .arg(historical ? "HISTORICAL ONLY" : track->radar_active ? "ACTIVE" : "NO CURRENT EMISSION")
                       .arg(track->platform_identified ? "POSITIVE" : "NOT ESTABLISHED");
        if (track->class_name[0]) details += "<br>Class: " + QString::fromUtf8(track->class_name).toHtmlEscaped();
        if (track->nationality[0]) details += "<br>Nationality: " + QString::fromUtf8(track->nationality).toHtmlEscaped();
        if (const QString voyage = voyage_of(*track); !voyage.isEmpty()) details += "<br>Voyage: " + voyage.toHtmlEscaped();
    }

    inspectorText_->setText(details);
}

void MainWindow::appendEvent(const QString& event) {
    const QString line = QDateTime::currentDateTime().toString("HH:mm:ss") + "  " + event;
    eventLog_->appendPlainText(line);
    std::fprintf(stderr, "[EVENT] %s\n", line.toUtf8().constData()); // Client log file.
}

void MainWindow::showDatabaseMaintenance() {
    QDialog dialog(this);
    dialog.setWindowTitle("Database Maintenance");
    auto* layout = new QVBoxLayout(&dialog);
    auto* operation = new QComboBox(&dialog);
    operation->addItem("Recalculate derived data of your own radars", 1);
    layout->addWidget(new QLabel("Maintenance operation:", &dialog));
    layout->addWidget(operation);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, &dialog);
    auto* runButton = buttons->addButton("Run", QDialogButtonBox::AcceptRole);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    connect(runButton, &QPushButton::clicked, &dialog, [&]() {
        try {
            // The game's own radars are right already.
            const auto sensors = player_folder::database(client_root()) / "sensors";
            if (!std::filesystem::is_directory(sensors)) throw std::runtime_error("You have no sensors of your own. The ones that come with the game need no recalculation.");
            const auto result = database_maintenance::recalculate_derived_radar_data(sensors);
            QMessageBox::information(&dialog, "Database Maintenance",
                QString("Recalculated %1 radar record(s).\nScanned: %2  Skipped: %3")
                    .arg(result.updated).arg(result.scanned).arg(result.skipped));
            dialog.accept();
        } catch (const std::exception& ex) {
            QMessageBox::critical(&dialog, "Database Maintenance Failed", QString::fromUtf8(ex.what()));
        }
    });
    dialog.exec();
}

void MainWindow::showTacticalContextMenu(uint64_t id, const QPoint& globalPosition, const TacticalPlotWidget* map) {
    if (debugView_) return;
    if (id) pickOnMap(id);
    QMenu menu(this);
    const TrackState* track = id ? findTrack(id) : nullptr;
    if (!track) {
        const QPointF here = (map ? map : plot_)->worldFromGlobal(globalPosition);
        QAction* course = menu.addAction("Set Course Here");
        course->setEnabled(canCommand());
        connect(course, &QAction::triggered, this, [this, here] { orderCourseTo(here.x(), here.y()); });
        QAction* waypoint = menu.addAction("Add Waypoint Here");
        waypoint->setEnabled(canCommand());
        connect(waypoint, &QAction::triggered, this, [this, here] { addWaypoint(here.x(), here.y()); });
        addMineMarkItems(menu);
        menu.addSeparator();
        connect(menu.addAction("Range / Bearing From Here"), &QAction::triggered, this,
                [this, here] { plot_->startMeasurement(here); });
        connect(menu.addAction("Center Map Here"), &QAction::triggered, this, [this, here] { plot_->centerOn(here); });
        connect(menu.addAction("Show All Units"), &QAction::triggered, this, [this] { plot_->showAllUnits(); });
        menu.exec(globalPosition);
        return;
    }

    menu.addAction(QString::fromUtf8(track->label))->setEnabled(false);
    menu.addSeparator();
    const bool own = track->solution == ContactSolution::Exact;
    const bool positional = is_positional_display_solution(track->solution);
    const QPointF position(track->lon, track->lat);

    if (!simple_ && own && track->is_missile && track->torpedo_speed != TorpedoSpeed::Automatic) {
        for (const auto& [setting, name] : {std::pair{TorpedoSpeed::Slow, "Slow"}, std::pair{TorpedoSpeed::Medium, "Medium"}, std::pair{TorpedoSpeed::Fast, "Fast"}}) {
            if (setting == track->torpedo_speed || (setting == TorpedoSpeed::Medium && !track->torpedo_has_medium)) continue;
            QAction* speed = menu.addAction(QString("Torpedo to %1 Speed").arg(name));
            speed->setEnabled(canCommand() && track->on_wire);
            connect(speed, &QAction::triggered, this, [this, setting = setting, torpedo = static_cast<uint32_t>(track->id)] {
                pendingTorpedoId_ = torpedo;
                pendingTorpedoSpeed_ = setting;
                sendCommand();
            });
        }
    }
    if (!simple_ && own && track->is_missile && track->on_wire) {
        for (const auto& [layer, name] : {std::pair{SearchLayer::Above, "Search Above the Layer"}, std::pair{SearchLayer::Below, "Search Below the Layer"}}) {
            QAction* depth = menu.addAction(name);
            depth->setEnabled(canCommand());
            connect(depth, &QAction::triggered, this, [this, layer = layer, torpedo = static_cast<uint32_t>(track->id)] {
                pendingTorpedoId_ = torpedo;
                pendingPath_.search_layer = layer;
                sendCommand();
            });
        }
        QAction* path = menu.addAction("Plot New Path…");
        path->setEnabled(canCommand() && track->weapon_target_id && findTrack(track->weapon_target_id));
        connect(path, &QAction::triggered, this, [this, torpedo = uint64_t{track->id}] { plotTorpedoPath(torpedo); });
    }
    if (own && !track->is_missile) {
        addCommandItems(&menu, *track);
        QMenu* movement = menu.addMenu("Course and Speed");
        connect(movement->addAction("Draw Route on Map"), &QAction::triggered, this, [this] { beginPlotCourse(); });
        connect(movement->addAction("Set Course…"), &QAction::triggered, this, [this] { askCourse(); });
        QAction* clear = movement->addAction("Clear Route");
        clear->setEnabled(track->route_count > 0);
        connect(clear, &QAction::triggered, this, [this] { clearRoute(); });
        addLaneItems(movement, *track);
        if (!simple_) route_editor::addRepeatItem(*movement, *track, [this](const RoutePacket& route) { sendRoute(route); });
        QMenu* followed = menu.addMenu("Follow");
        addFollowItems(followed, *track);
        followed->setEnabled(canCommand());
        QAction* computer = menu.addAction("Computer Commands This Unit");
        computer->setCheckable(true);
        computer->setChecked(track->computer_commanded != 0);
        computer->setEnabled(canCommand());
        connect(computer, &QAction::triggered, this, [this](bool on) { orderComputer(on); });
        if (!simple_) connect(movement->addAction("Set Speed…"), &QAction::triggered, this, [this] { askSpeed(); });
        movement->addSeparator();
        addSpeedChoices(movement, *track);
        movement->setEnabled(canCommand());
        if (elevation_->isEnabled()) {
            QMenu* elevation = menu.addMenu(elevationIsDepth_ ? "Depth" : "Altitude");
            for (int i = 1; i < elevationPreset_->count(); ++i) {
                const double value = elevationPreset_->itemData(i).toDouble();
                connect(elevation->addAction(elevationPreset_->itemText(i)), &QAction::triggered, this,
                        [this, value] { if (canCommand()) elevation_->setValue(value); });
            }
            if (elevationIsDepth_)
                connect(elevation->addAction("Emergency Blow"), &QAction::triggered, this, [this] { emergencyBlow(); });
            if (const TrackState* own = findTrack(controlledId_); own && own->can_crash_dive)
                connect(elevation->addAction("Crash Dive"), &QAction::triggered, this, [this] { crashDive(); });
            if (const TrackState* own = findTrack(controlledId_); !simple_ && own && own->can_call_up == 1)
                connect(elevation->addAction("Call Up to Report"), &QAction::triggered, this, [this] { callUp(); });
        }
        addChoiceMenu(&menu, simple_ ? "Radar and Sonar" : "EMCON", emcon_, simple_ ? 2 : 3);
        if (!simple_) {
            addSensorItems(menu.addMenu("Sensors"));
            addDoctrineItems(menu.addMenu("Rules of Engagement"));
            addMissionItems(menu.addMenu("Mission"), *track);
        }
        QAction* chaff = menu.addAction("Deploy Chaff");
        chaff->setEnabled(canCommand());
        connect(chaff, &QAction::triggered, this, &MainWindow::deployChaff);
        addMineItems(menu, *track);
        addSweepItems(menu, *track);
        if (track->has_flight) {
            if (track->has_buoys)
                for (const auto& [text, kind, left] : {std::tuple{"Drop Passive Sonobuoy (%1 left)", BuoyKind::Passive, track->buoys_passive}, {"Drop Active Sonobuoy (%1 left)", BuoyKind::Active, track->buoys_active}}) {
                    QAction* drop = menu.addAction(QString(text).arg(left));
                    drop->setEnabled(canCommand() && left > 0);
                    connect(drop, &QAction::triggered, this, [this, aircraft = static_cast<uint32_t>(id), kind = kind] { dropBuoy(aircraft, kind); });
                }
            QAction* back = menu.addAction("Return and Land");
            back->setEnabled(canCommand() && !track->returning_to);
            connect(back, &QAction::triggered, this, [this, aircraft = static_cast<uint32_t>(id)] { orderAircraft(aircraft, AirOrder::Return); });
            if (track->can_refuel && !simple_) {
                QMenu* fuel = menu.addMenu("Refuel From");
                fuel->setEnabled(canCommand());
                std::vector<const TrackState*> ships;
                for (size_t i = 0; i < snapshot_.track_count; ++i) {
                    const TrackState& t = snapshot_.tracks[i];
                    if (t.solution == ContactSolution::Exact && !t.is_missile && t.id != id && (t.gives_fuel ? (t.gives_fuel & track->can_refuel) != 0 && !t.refuel_from
                            : (track->can_refuel & game_flight::FROM_SHIP) && !t.is_aircraft && !t.is_submarine && !t.is_base && !t.abandoned && !t.unmanned_control)) ships.push_back(&t);
                }
                const auto away = [&](const TrackState* t) { return geo::distance(*track, *t); };
                std::sort(ships.begin(), ships.end(), [&](const TrackState* a, const TrackState* b) { return away(a) < away(b); });
                if (ships.size() > 15) ships.resize(15);
                if (ships.empty()) fuel->addAction(track->can_refuel & game_flight::FROM_SHIP ? "No ship" : "No tanker in the air")->setEnabled(false);
                for (const TrackState* t : ships)
                    connect(fuel->addAction(QString("%1 (%2 nm)").arg(QString::fromUtf8(t->label).replace('&', "&&")).arg(away(t), 0, 'f', 1)), &QAction::triggered, this,
                        [this, aircraft = static_cast<uint32_t>(id), ship = static_cast<uint32_t>(t->id)] { orderAircraft(aircraft, AirOrder::Refuel, false, ship); });
            }
        }
        if (track->air_capacity)
            connect(menu.addAction("Air Operations…"), &QAction::triggered, this, [this, host = static_cast<uint32_t>(id)] { showAirOperations(host); });
        if (simple_ && !track->follow_count) followed->menuAction()->setVisible(false);
        if (simple_ && !track->computer_commanded) computer->setVisible(false);
        if (track->is_base) { movement->setEnabled(false); followed->setEnabled(false); computer->setEnabled(false); }
        const auto units = groupUnits();
        const QString title = savedGroup() ? QString("Group %1").arg(savedGroup()) : QString("Group");
        if (const TrackState* boat = findTrack(controlledId_); boat && boat->tube_count) addTubeItems(menu.addMenu("Torpedo Tubes"), *boat);
        connect(menu.addAction("Tactical Callsign…"), &QAction::triggered, this, [this] { nameCallsign(); });
        addGroupItems(menu.addMenu(units.empty() ? title : title + QString(" (%1 units)").arg(units.size())));
        menu.addSeparator();
        connect(menu.addAction("Unit Status"), &QAction::triggered, this, [this] { showPanel(commandDock_); });
    } else if (!own) {
        QAction* engage = menu.addAction("Engage Contact…");
        engage->setEnabled(canCommand());
        connect(engage, &QAction::triggered, this, [this] { allocateWeapons(); });
        // GR-102. Offered by what the side knows, never by what it is.
        if (!track->is_base && track->platform_domain != PlatformDomain::Land) {
            QAction* ask = menu.addAction("Ask Who It Is");
            ask->setToolTip(track->platform_domain == PlatformDomain::Subsurface ? "By radio. Only a submarine on the surface can answer" : "By radio. Others hear the call too");
            ask->setEnabled(canCommand() && !track->lost);
            connect(ask, &QAction::triggered, this, [this, id] { askIdentity(id); });
        }
        QAction* course = menu.addAction("Set Course Toward Contact");
        course->setEnabled(canCommand() && positional);
        connect(course, &QAction::triggered, this, [this, position] { orderCourseTo(position.x(), position.y()); });
        const TrackState* self = findTrack(controlledId_);
        QAction* ram = menu.addAction("Ram Contact");
        ram->setEnabled(canCommand() && positional && self && !self->is_aircraft && !self->is_base &&
            track->platform_domain != PlatformDomain::Air && track->platform_domain != PlatformDomain::Land);
        connect(ram, &QAction::triggered, this, [this, id] { ramContact(id); });
        ram->setVisible(!simple_);
        QMenu* follow = menu.addMenu(self ? QString("%1 Follows This Contact").arg(QString::fromUtf8(self->label).replace('&', "&&")) : QString("Follow This Contact"));
        follow->setEnabled(canCommand() && positional && self);
        if (self) {
            for (const double nm : {1.0, 2.0, 5.0, 10.0, 20.0, 30.0})
                connect(follow->addAction(QString("At %1 nm").arg(nm)), &QAction::triggered, this, [this, id, nm] { orderFollow({id}, nm); });
            std::vector<uint64_t> also(self->follow, self->follow + std::min<size_t>(self->follow_count, MAX_FOLLOWED));
            if (!also.empty() && std::find(also.begin(), also.end(), id) == also.end()) {
                also.push_back(id);
                follow->addSeparator();
                connect(follow->addAction("As Well as the Others"), &QAction::triggered, this, [this, also, nm = self->follow_nm] { orderFollow(also, nm); });
            }
        }
        follow->menuAction()->setVisible(!simple_);
        QMenu* mark = menu.addMenu("Mark Contact");
        auto addAffiliation = [this, mark, id, track](const QString& text, ContactAffiliation affiliation) {
            QAction* action = mark->addAction(text);
            action->setCheckable(true);
            action->setChecked(track->affiliation == affiliation);
            connect(action, &QAction::triggered, this, [this, id, affiliation]() {
                setContactAffiliation(id, affiliation);
            });
        };
        addAffiliation("Unknown", ContactAffiliation::Unknown);
        addAffiliation("Friendly", ContactAffiliation::Friendly);
        addAffiliation("Neutral", ContactAffiliation::Neutral);
        addAffiliation("Hostile", ContactAffiliation::Hostile);
        menu.addSeparator();
        connect(menu.addAction("Contact Report"), &QAction::triggered, this, [this, id] { inspectContact(id); });
    }

    menu.addSeparator();
    QAction* measure = menu.addAction("Range / Bearing From Here");
    measure->setEnabled(positional);
    connect(measure, &QAction::triggered, this, [this, position, id] { plot_->startMeasurement(position, id); });
    QAction* center = menu.addAction("Center on Map");
    center->setEnabled(positional);
    connect(center, &QAction::triggered, this, [this] { centerOnSelected(); });
    QAction* follow = menu.addAction("Keep Centered on Map");
    follow->setEnabled(positional);
    follow->setCheckable(true);
    follow->setChecked(plot_->followedId() == id);
    connect(follow, &QAction::triggered, this, [this, id](bool on) { followUnit(on ? id : 0); });
    menu.exec(globalPosition);
}

bool MainWindow::canCommand() const {
    return connected_ && !debugView_ && syncedOrders_ && controlledId_ != 0;
}

// Speeds by name, as in Harpoon. The server holds a ship to what it can do, so
// Flank asks for the most and the panel then shows the speed it really makes.
void MainWindow::addSpeedItems(QMenu* menu) {
    for (const auto& [text, knots] : SPEED_PRESETS) {
        QAction* action = menu->addAction(text);
        connect(action, &QAction::triggered, this, [this, knots = knots] {
            if (canCommand()) speed_->setValue(knots < 0.0 ? speed_->maximum() : knots);
        });
        connect(menu, &QMenu::aboutToShow, action, [this, action] { action->setEnabled(canCommand()); });
    }
}

// Menu items that mirror a panel control, so both always agree and the control
// remains the only place that sends the order.
void MainWindow::addChoiceMenu(QMenu* parent, const QString& title, QComboBox* source, int count) {
    QMenu* menu = parent->addMenu(title);
    auto* group = new QActionGroup(menu);
    for (int i = 0; i < count; ++i) {
        QAction* action = menu->addAction(source->itemText(i));
        action->setCheckable(true);
        group->addAction(action);
        connect(action, &QAction::triggered, this, [this, source, i] {
            if (canCommand() && source->isEnabled()) source->setCurrentIndex(i);
        });
    }
    group->setExclusionPolicy(QActionGroup::ExclusionPolicy::ExclusiveOptional);
    connect(menu, &QMenu::aboutToShow, this, [this, group, source] {
        const auto actions = group->actions();
        for (int i = 0; i < actions.size(); ++i) {
            actions[i]->setEnabled(canCommand() && source->isEnabled());
            actions[i]->setChecked(i == source->currentIndex());
        }
    });
}

// Which mission a unit is on (GR-044).
void MainWindow::addMissionItems(QMenu* menu, const TrackState& unit) {
    menu->setEnabled(canCommand());
    const uint32_t id = static_cast<uint32_t>(unit.id);
    const auto item = [&](const QString& text, uint8_t mission) {
        QAction* action = menu->addAction(text);
        action->setCheckable(true);
        action->setChecked(unit.mission == mission);
        connect(action, &QAction::triggered, this, [this, id, mission] {
            StrategyPacket order;
            order.order = MissionOrder::Assign; order.unit = id; order.mission = mission;
            if (!canCommand() || !sendPacket(&order, sizeof(order), "Mission order not sent")) return;
            if (id != controlledId_) return;
            for (const TrackState* other : groupUnits()) {
                if (other->id == id) continue;
                order.unit = static_cast<uint32_t>(other->id);
                sendPacket(&order, sizeof(order), "Mission order not sent");
            }
        });
    };
    item("None: the side's own doctrine", 0);
    for (const auto& mission : snapshot_.missions) item(QString::fromUtf8(mission.name).replace("&", "&&"), mission.id);
    menu->addSeparator();
    connect(menu->addAction("New Mission with This Unit…"), &QAction::triggered, this, [this, id] {
        orders_->suggestPoint(plot_->viewCenter());
        orders_->showMissions();
        orders_->update(snapshot_, canCommand());
        orders_->newMissionFor(id);
    });
    connect(menu->addAction("Missions…"), &QAction::triggered, this, [this] {
        orders_->suggestPoint(plot_->viewCenter());
        orders_->showMissions();
        orders_->update(snapshot_, canCommand());
    });
}

void MainWindow::addDoctrineItems(QMenu* menu) {
    addChoiceMenu(menu, "Applies To", doctrineScope_, doctrineScope_->count());
    menu->addSeparator();
    for (const auto field : {DoctrineField::WeaponsAir, DoctrineField::WeaponsSurface, DoctrineField::WeaponsSubsurface})
        addChoiceMenu(menu, QString("%1 ").arg(game_doctrine::WRA) + QString(game_doctrine::info(field).label).toLower(),
                      rules_->value(field), 3);
    menu->addSeparator();
    for (const auto field : {DoctrineField::SelfDefense, DoctrineField::AutoChaff, DoctrineField::AutoPointDefense,
                             DoctrineField::RadarWhenAttacked, DoctrineField::ReturnFire, DoctrineField::Evade, DoctrineField::AutoGuns}) {
        QComboBox* source = rules_->value(field);
        addChoiceMenu(menu, game_doctrine::info(field).label, source, source->count());
    }
}

// Sends only what changed, so two quick edits never undo each other.
void MainWindow::sendRules(DoctrineScope scope, uint32_t id, uint32_t set, uint32_t reset, const Doctrine& values) {
    if (!canCommand() || !peer_) return;
    CommandPacket command{};
    command.controlled_id = id;
    command.doctrine_scope = scope;
    command.doctrine_set = set;
    command.doctrine_reset = scope == DoctrineScope::Side ? 0 : reset;
    command.doctrine = values;
    if (!sendPacket(&command, sizeof(command), "Rules of engagement not sent")) return;
    if (scope != DoctrineScope::Unit || id != controlledId_) return;
    for (const TrackState* other : groupUnits()) {
        if (other->id == id) continue;
        command.controlled_id = static_cast<uint32_t>(other->id);
        sendPacket(&command, sizeof(command), "Rules of engagement not sent");
    }
}

void MainWindow::refreshDoctrine(const TrackState* controlled) {
    const int scope = doctrineScope_->currentIndex();
    QString mission;
    if (controlled) for (const auto& m : snapshot_.missions) if (m.id == controlled->mission) mission = QString::fromUtf8(m.name);
    const QString second = !controlled || mission.isEmpty() ? QString("Units without a mission") : "Mission: " + mission;
    if (doctrineScope_->itemText(1) != second) doctrineScope_->setItemText(1, second);
    rules_->setEnabled(canCommand() && controlled);
    sideWeapons_->setEnabled(canCommand());
    // Leave a fresh edit alone until the server has answered.
    if (!controlled || (doctrineEdited_.isValid() && doctrineEdited_.elapsed() < 1000)) return;
    if (!sideWeapons_->view()->isVisible()) {
        const Doctrine& side = snapshot_.side_doctrine;
        const auto same = [&](DoctrineField field) { return side[field] == side[WEAPON_CONTROLS[0]]; };
        const QSignalBlocker block(sideWeapons_);
        sideWeapons_->setCurrentIndex(std::all_of(std::begin(WEAPON_CONTROLS), std::end(WEAPON_CONTROLS), same) ? side[WEAPON_CONTROLS[0]] : 3);
    }
    const Strategy& orders = snapshot_.orders_of(controlled->mission);
    if (scope == 2) rules_->displaySide(snapshot_.side_doctrine);
    else if (scope == 1) rules_->displayMission(orders, snapshot_.side_doctrine);
    else rules_->displayUnit(controlled->doctrine, controlled->doctrine_own, orders, mission);
}

// One submenu for each sensor of the ship under command, rebuilt when opened
// because another ship may be in command by then.
void MainWindow::addSensorItems(QMenu* menu) {
    connect(menu, &QMenu::aboutToShow, this, [this, menu] {
        menu->clear();
        const TrackState* own = controlledId_ ? findTrack(controlledId_) : nullptr;
        for (uint8_t i = 0; own && i < own->sensor_count; ++i) {
            const auto& sensor = own->sensors[i];
            if (!sensor.controllable) continue;
            QMenu* choices = menu->addMenu(QString::fromUtf8(sensor.name).replace("&", "&&"));
            const std::pair<const char*, EmconMode> modes[] = {
                {"Active", EmconMode::Active}, {"Passive", EmconMode::Passive}, {"Intermittent", EmconMode::Intermittent}};
            for (const auto& [text, mode] : modes) {
                QAction* action = choices->addAction(text);
                action->setCheckable(true);
                action->setChecked(sensor.mode == mode);
                action->setEnabled(canCommand());
                connect(action, &QAction::triggered, this,
                        [this, ship = controlledId_, family = sensor.family, id = sensor.sensor_id, mode = mode] {
                    if (canCommand() && controlledId_ == ship)
                        sendCommand(0, 0, 0, EmconModeOrder::Preserve, family, id, mode);
                });
            }
        }
        if (menu->isEmpty()) menu->addAction("No controllable sensors")->setEnabled(false);
    });
}

void MainWindow::beginPlotCourse() {
    if (!canCommand()) {
        statusBar()->showMessage("No ship under command", 3000);
        return;
    }
    if (plot_->tool() == MapTool::PlotCourse) plot_->setTool(MapTool::Select); // The key again finishes it.
    else plot_->startRoute();
    plot_->setFocus();
}

void MainWindow::orderCourseTo(double lon, double lat) {
    const TrackState* own = controlledId_ ? findTrack(controlledId_) : nullptr;
    if (!canCommand() || !own) {
        statusBar()->showMessage("No ship under command", 3000);
        return;
    }
    const double course = staff::orderable_course(
        staff::range_bearing(own->lon, own->lat, lon, lat).bearing_deg);
    if (own->route_count > 0 && std::abs(heading_->value() - course) < 0.05) { // Ends the route even so.
        pendingCourse_ = true;
        sendCommand();
    }
    heading_->setValue(course); // Sends the order when it changes.
    statusBar()->showMessage(QString("%1: course %2°%3").arg(QString::fromUtf8(own->label))
        .arg(course, 5, 'f', 1, QChar('0'))
        .arg(speed_->value() > 0.0 ? QString() : QStringLiteral(" — ship is stopped, press F2 to set speed")), 5000);
}

bool MainWindow::sendPacket(const void* data, size_t size, const char* failure) {
    ENetPacket* packet = connected_ && peer_ ? enet_packet_create(data, size, ENET_PACKET_FLAG_RELIABLE) : nullptr;
    if (!packet || enet_peer_send(peer_, 0, packet) != 0) {
        if (packet) enet_packet_destroy(packet);
        statusBar()->showMessage(failure, 3000);
        return false;
    }
    enet_host_flush(client_);
    // GR-101: what a teammate commands is asked for instead.
    if (size == sizeof(CommandPacket)) { CommandPacket order; std::memcpy(&order, data, size); if (order.type == PacketType::CommandOrder) askedInstead(UnitCommand::unit_of(order)); }
    else if (size == sizeof(RoutePacket)) { RoutePacket order; std::memcpy(&order, data, size); if (order.type == PacketType::Route) askedInstead(UnitCommand::unit_of(order)); }
    return true;
}

void MainWindow::addWaypoint(double lon, double lat) {
    const TrackState* own = canCommand() ? findTrack(controlledId_) : nullptr;
    if (!own) {
        statusBar()->showMessage("No ship under command", 3000);
        return;
    }
    if (own->route_count >= MAX_ROUTE_POINTS) {
        statusBar()->showMessage(QString("A route has at most %1 points").arg(MAX_ROUTE_POINTS), 3000);
        return;
    }
    RoutePacket route{};
    route.controlled_id = controlledId_;
    route.append = 1;
    route.count = 1;
    route.lon[0] = static_cast<float>(lon);
    route.lat[0] = static_cast<float>(lat);
    if (!sendPacket(&route, sizeof(route), "Waypoint not sent")) return;
    sendGroupRoute(route);
    statusBar()->showMessage(QString("%1: waypoint added").arg(QString::fromUtf8(own->label)), 3000);
}

// GR-095. The others of a group sail beside it, or keep their stations.
void MainWindow::addLaneItems(QMenu* menu, const TrackState& unit) {
    if (unit.is_base || (unit.platform_domain != PlatformDomain::Surface && unit.platform_domain != PlatformDomain::Subsurface)) return;
    lane_menu::add(*menu, plot_->seaUse(), geo::place(unit), [this]() -> const Coastline* {
        if (coast_) return coast_.get();
        QGuiApplication::setOverrideCursor(Qt::WaitCursor);
        auto coast = std::make_unique<Coastline>();
        std::string problem;
        const bool read = coast->load(ScenarioEditor::dataRoot() / "maps" / "regional" / "ne_10m_land.geojson", problem);
        QGuiApplication::restoreOverrideCursor();
        if (read) coast_ = std::move(coast);
        else statusBar()->showMessage("The coastline cannot be read: " + QString::fromStdString(problem), 8000);
        return coast_.get();
    }, [this, id = unit.id](const lane_menu::Way& way) {
        if (way.empty()) { statusBar()->showMessage("There is land between the ship and the lane", 6000); return; }
        RoutePacket route{};
        route.controlled_id = static_cast<uint32_t>(id);
        for (size_t i = 1; i < way.size() && route.count < MAX_ROUTE_POINTS; ++i) {
            route.lon[route.count] = static_cast<float>(way[i].lon); route.lat[route.count++] = static_cast<float>(way[i].lat);
        }
        sendRoute(route);
    });
}

void MainWindow::sendGroupRoute(const RoutePacket& route) {
    const TrackState* own = route.controlled_id == controlledId_ ? findTrack(controlledId_) : nullptr;
    if (!own) return;
    const auto group = groupUnits();
    for (const TrackState* unit : group)
        if (const auto next = group_orders::route_for(route, *own, *unit, group)) sendPacket(&*next, sizeof(*next), "Route for the group not sent");
}

void MainWindow::sendRoute(const RoutePacket& route) {
    // Not canCommand(): another unit may just have been taken, which ends the drawing.
    const TrackState* own = connected_ && !debugView_ ? findTrack(route.controlled_id) : nullptr;
    if (!own) {
        statusBar()->showMessage("No ship under command", 3000);
        return;
    }
    if (!sendPacket(&route, sizeof(route), "Route not sent")) return;
    sendGroupRoute(route);
    const bool still = !own->is_aircraft && own->ordered_speed_kts == 0.0f && own->route_hold_min <= 0.0f;
    statusBar()->showMessage(route.count == 0 ? QString("Route cleared, holding course")
        : QString("%1: route of %2 waypoint%3%4").arg(QString::fromUtf8(own->label)).arg(route.count).arg(route.count == 1 ? "" : "s",
            still ? QStringLiteral(" — ship is stopped, press F2 to set speed") : QString()), 5000);
}

void MainWindow::clearRoute() {
    if (!canCommand()) return;
    RoutePacket route{};
    route.controlled_id = controlledId_;
    if (!sendPacket(&route, sizeof(route), "Order not sent")) return;
    sendGroupRoute(route);
    statusBar()->showMessage("Route cleared, holding course", 3000);
}

void MainWindow::emergencyBlow() {
    const TrackState* own = canCommand() ? findTrack(controlledId_) : nullptr;
    if (!own || !own->is_submarine) {
        statusBar()->showMessage("Only a submarine can blow its tanks", 3000);
        return;
    }
    pendingBlow_ = true;
    sendCommand();
}

void MainWindow::callUp() {
    const TrackState* own = canCommand() ? findTrack(controlledId_) : nullptr;
    if (!own || own->can_call_up != 1) {
        statusBar()->showMessage(own && own->can_call_up == 2 ? "It is already coming up" : "Only for a submerged vehicle with a modem, within 20 nm of its ship", 4000);
        return;
    }
    pendingCallUp_ = true;
    sendCommand();
}

void MainWindow::crashDive() {
    const TrackState* own = canCommand() ? findTrack(controlledId_) : nullptr;
    if (!own || !own->can_crash_dive) {
        statusBar()->showMessage("This unit is not built for a crash dive", 3000);
        return;
    }
    pendingCrashDive_ = true;
    sendCommand();
}

void MainWindow::ramContact(uint64_t handle) {
    if (!canCommand()) return;
    pendingRam_ = true;
    sendCommand(0, 0, handle);
}

void MainWindow::orderFollow(const std::vector<uint64_t>& whom, double distanceNm) {
    if (!canCommand()) return;
    if (whom.size() > MAX_FOLLOWED) {
        statusBar()->showMessage(QString("A unit can follow %1 others at most").arg(MAX_FOLLOWED), 4000);
        return;
    }
    followNm_ = distanceNm;
    pendingFollow_ = whom;
    sendCommand();
}

void MainWindow::orderComputer(bool on) {
    if (!canCommand()) return;
    pendingComputer_ = on ? SwitchOrder::On : SwitchOrder::Off;
    sendCommand();
}

// Everybody this unit could follow, nearest first; tick several to stay with the middle of them.
void MainWindow::addFollowItems(QMenu* menu, const TrackState& own) {
    const std::vector<uint64_t> now(own.follow, own.follow + std::min<size_t>(own.follow_count, MAX_FOLLOWED));
    if (!now.empty()) followNm_ = own.follow_nm;
    std::vector<const TrackState*> others;
    for (size_t i = 0; i < snapshot_.track_count; ++i) {
        const TrackState& t = snapshot_.tracks[i];
        if (t.id != own.id && !t.is_missile && !t.abandoned && is_positional_display_solution(t.solution)) others.push_back(&t);
    }
    const auto away = [&](const TrackState* t) { return geo::distance(own, *t); };
    std::sort(others.begin(), others.end(), [&](const TrackState* a, const TrackState* b) { return away(a) < away(b); });
    if (others.size() > 25) others.resize(25);
    if (others.empty()) menu->addAction("Nobody to follow")->setEnabled(false);
    for (const TrackState* t : others) {
        QAction* action = menu->addAction(QString("%1 (%2 nm)").arg(QString::fromUtf8(t->label).replace('&', "&&")).arg(away(t), 0, 'f', 1));
        action->setCheckable(true);
        action->setChecked(std::find(now.begin(), now.end(), t->id) != now.end());
        connect(action, &QAction::triggered, this, [this, now, id = t->id](bool on) {
            auto whom = now;
            if (on) whom.push_back(id); else std::erase(whom, id);
            orderFollow(whom, followNm_);
        });
    }
    menu->addSeparator();
    QMenu* distance = menu->addMenu(QString("Distance (%1 nm)").arg(followNm_));
    for (const double nm : {0.5, 1.0, 2.0, 5.0, 10.0, 20.0, 30.0}) {
        QAction* action = distance->addAction(QString("%1 nm").arg(nm));
        action->setCheckable(true);
        action->setChecked(std::abs(nm - followNm_) < 0.01);
        connect(action, &QAction::triggered, this, [this, now, nm] {
            followNm_ = nm;
            if (!now.empty()) orderFollow(now, nm);
            else statusBar()->showMessage(QString("Units will follow at %1 nm").arg(nm), 3000);
        });
    }
    QAction* stop = menu->addAction("Stop Following");
    stop->setEnabled(!now.empty());
    connect(stop, &QAction::triggered, this, [this] { orderFollow({}, followNm_); });
}

void MainWindow::requestTimeRate(int rate) {
    TimeRatePacket request{};
    request.rate = static_cast<uint8_t>(rate);
    sendPacket(&request, sizeof(request), "No server connection — time unchanged");
}

void MainWindow::stepTimeRate(int direction) {
    requestTimeRate(GameClock::next(snapshot_.time_rate_wanted, direction));
}

void MainWindow::askCourse() {
    if (!canCommand()) return;
    const uint32_t ship = controlledId_;
    bool accepted = false;
    const double course = QInputDialog::getDouble(this, "Set Course", "Course (degrees true):",
        heading_->value(), 0.0, 359.9, 1, &accepted);
    if (accepted && canCommand() && controlledId_ == ship) heading_->setValue(course);
}

void MainWindow::addSpeedChoices(QMenu* menu, const TrackState& own) {
    if (!simple_ || !own.has_flight) return addSpeedItems(menu);
    for (int i = 0; i < static_cast<int>(throttles_.size()); ++i) {
        if (i == 3 && own.afterburner_kts <= 0.0f) continue;
        QAction* action = menu->addAction(throttles_[i]->text());
        action->setEnabled(canCommand());
        connect(action, &QAction::triggered, this, [this, i] { orderThrottle(i); });
    }
}

void MainWindow::askSpeed() {
    if (!canCommand()) return;
    if (const TrackState* own = findTrack(controlledId_); simple_ && own && (!own->is_aircraft || own->has_flight)) {
        QMenu menu(this);
        addSpeedChoices(&menu, *own);
        menu.exec(QCursor::pos());
        return;
    }
    const uint32_t ship = controlledId_;
    bool accepted = false;
    const double speed = QInputDialog::getDouble(this, "Set Speed", "Speed (knots):",
        speed_->value(), speed_->minimum(), speed_->maximum(), 1, &accepted);
    if (accepted && canCommand() && controlledId_ == ship) speed_->setValue(speed);
}

void MainWindow::centerOnSelected() {
    if (debugView_) return;
    const uint64_t id = selectedId_ ? selectedId_ : controlledId_;
    if (id && !plot_->centerOnTrack(id))
        statusBar()->showMessage("This contact has no position yet", 3000);
}

void MainWindow::followUnit(uint64_t id) {
    if (debugView_) id = 0;
    if (id && !plot_->centerOnTrack(id)) {
        statusBar()->showMessage("This contact has no position yet", 3000);
        id = 0;
    }
    plot_->setFollowedId(id);
    followAction_->setChecked(plot_->followedId() != 0);
}

// Contacts and own units are stepped separately, because selecting an own unit
// changes which one is under command.
void MainWindow::stepSelection(int step, bool ownUnits) {
    if (debugView_) return;
    auto order = staff::unit_order(snapshot_);
    order.erase(std::remove_if(order.begin(), order.end(), [this, ownUnits](uint64_t id) {
        const TrackState* track = findTrack(id);
        return !track || (track->solution == ContactSolution::Exact) != ownUnits;
    }), order.end());
    const uint64_t id = staff::step_unit(order, ownUnits ? controlledId_ : selectedId_, step);
    if (!id) return;
    selectContact(id);
    plot_->ensureTrackVisible(id);
}

// GR-047: another way for a torpedo that is still on its wire.
void MainWindow::plotTorpedoPath(uint64_t torpedo) {
    const TrackState* track = canCommand() ? findTrack(torpedo) : nullptr;
    if (!track || !track->on_wire) return;
    const WeaponPlot plot{torpedo, track->weapon_target_id, game_weapon_path::WIRE_POINTS, 0.0, 0.0};
    engagement_.reset();
    plot_->plotWeaponPath(plot);
    pathTorpedo_ = static_cast<uint32_t>(torpedo);
    plot_->setFocus();
}

void MainWindow::weaponPathPlotted(const WeaponPath& path) {
    if (const uint32_t torpedo = std::exchange(pathTorpedo_, 0u)) {
        pendingTorpedoId_ = torpedo;
        pendingSetPath_ = true;
        pendingPath_ = path;
        sendCommand();
        return;
    }
    if (!engagement_) return;
    if (!canCommand() || controlledId_ != engagement_->shooter || !findTrack(engagement_->target)) {
        statusBar()->showMessage("Not fired: the ship or the contact is no longer there", 5000);
        engagement_.reset();
        return;
    }
    const uint8_t popup = engagement_->path.popup;
    const SearchLayer layer = engagement_->path.search_layer;
    const BasePart part = engagement_->path.aim_part;
    engagement_->path = path;
    engagement_->path.popup = popup;
    engagement_->path.search_layer = layer;
    engagement_->path.aim_part = part;
    selectContact(engagement_->target, false);
    allocateWeapons();
}

void MainWindow::allocateWeapons() {
    if (!canCommand()) return;
    const uint64_t targetId = selectedId_;
    const uint32_t shooterId = controlledId_;
    const TrackState* own = findTrack(shooterId);
    const TrackState* target = findTrack(targetId);
    if (!own || !target || target->solution == ContactSolution::Exact) {
        statusBar()->showMessage("Select a contact to engage first", 4000);
        return;
    }
    auto resumed = std::exchange(engagement_, std::nullopt);
    if (resumed && (resumed->shooter != shooterId || resumed->target != targetId)) resumed.reset();
    WeaponPath path = resumed ? resumed->path : WeaponPath();
    // How far it goes at a torpedo setting. Automatic can fall back on the slowest.
    const auto reachAt = [](const WeaponState& weapon, TorpedoSpeed speed) -> double {
        return speed == TorpedoSpeed::Fast && weapon.fast_range_nm > 0.0f ? weapon.fast_range_nm
            : speed == TorpedoSpeed::Medium && weapon.medium_range_nm > 0.0f ? weapon.medium_range_nm : weapon.air_run_nm > 0.0f ? weapon.surface_range_nm : weapon.range_nm;
    };
    // GR-054: a missile against aircraft that is aimed at a ship has a shorter range of its own.
    const auto flying = [](const WeaponState& weapon, const TrackState& at) {
        return weapon.air_run_nm > 0.0f && at.platform_domain != PlatformDomain::Surface && at.platform_domain != PlatformDomain::Land;
    };
    // GR-054: against aircraft it depends on how both move.
    const auto airReach = [](const WeaponState& weapon, const TrackState& ship, const TrackState& at) -> double {
        return game_missile_reach::launch_limit_nm({ship.lon, ship.lat, ship.speed_kts, 0.0, ship.is_aircraft != 0},
            {at.lon, at.lat, at.heading_deg, at.speed_kts, at.motion_known != 0}, weapon.air_run_nm, weapon.speed_kts);
    };
    const bool below = target->platform_domain == PlatformDomain::Land || target->platform_domain == PlatformDomain::Surface;
    auto employable = [below](const WeaponState& weapon) { return weapon.weapon_type == 1 || weapon.weapon_type == 2 || weapon.weapon_type == 4 || (weapon.weapon_type == 6 && weapon.bomb && below); }; // GR-122.

    QDialog dialog(this);
    dialog.setWindowTitle("Engage " + QString::fromUtf8(target->label));
    auto* form = new QFormLayout(&dialog);
    auto* situation = new QLabel(&dialog);
    auto* weaponChoice = new QComboBox(&dialog);
    auto* quantity = new QSpinBox(&dialog);
    auto* assessment = new QLabel(&dialog);
    assessment->setWordWrap(true);
    assessment->setMinimumWidth(330);
    form->addRow("Target", situation);
    form->addRow("Weapon", weaponChoice);
    auto* torpedoSpeed = new QComboBox(&dialog);
    torpedoSpeed->addItem("Automatic", static_cast<int>(TorpedoSpeed::Automatic));
    torpedoSpeed->addItem("Slow, long range", static_cast<int>(TorpedoSpeed::Slow));
    torpedoSpeed->addItem("Fast, short range", static_cast<int>(TorpedoSpeed::Fast));
    torpedoSpeed->setToolTip("Automatic takes the fastest speed that reaches the target with something to spare. Every torpedo speeds up once it finds a target.");
    form->addRow("Torpedo speed", torpedoSpeed);
    auto* searchLayer = new QComboBox(&dialog); // GR-087.
    searchLayer->addItem("Automatic", static_cast<int>(SearchLayer::Automatic));
    searchLayer->addItem("Above the layer", static_cast<int>(SearchLayer::Above));
    searchLayer->addItem("Below the layer", static_cast<int>(SearchLayer::Below));
    searchLayer->setToolTip("Where the torpedo looks for its target. It hears only half as far through the layer. Makes no difference where there is none.");
    form->addRow("Search depth", searchLayer);
    // GR-047. Left alone, the weapon goes straight there and searches when it usually does.
    auto* pathRow = new QWidget(&dialog);
    auto* pathLayout = new QHBoxLayout(pathRow);
    pathLayout->setContentsMargins(0, 0, 0, 0);
    auto* pathText = new QLabel(pathRow);
    auto* plotPath = new QPushButton("Plot on Map…", pathRow);
    auto* straight = new QPushButton("Straight", pathRow);
    plotPath->setAutoDefault(false); straight->setAutoDefault(false);
    pathLayout->addWidget(pathText, 1); pathLayout->addWidget(plotPath); pathLayout->addWidget(straight);
    form->addRow("Path", pathRow);
    auto* searchRow = new QWidget(&dialog);
    auto* searchLayout = new QHBoxLayout(searchRow);
    searchLayout->setContentsMargins(0, 0, 0, 0);
    auto* search = new QComboBox(searchRow);
    auto* searchNm = new QDoubleSpinBox(searchRow);
    searchNm->setRange(1.0, 200.0); searchNm->setDecimals(0); searchNm->setSuffix(" nm"); searchNm->setValue(10.0);
    search->setToolTip("When the weapon starts to look for its target. Early finds one that has moved, but warns the enemy sooner and may take another ship.");
    searchLayout->addWidget(search, 1); searchLayout->addWidget(searchNm);
    form->addRow("Seeker on", searchRow);
    search->addItem("Automatic", int(SEEKER_AUTOMATIC));
    for (int i = 1; i <= path.count; ++i) search->addItem(QString("At waypoint %1").arg(i), i);
    search->addItem("Before the target", int(SEEKER_AT_DISTANCE));
    auto* popUp = new QCheckBox("Pop-up attack", &dialog); // GR-051.
    popUp->setToolTip("Climbs before the target and dives onto it. Close defence then has no penalty against a sea-skimmer, and the missile gets no second chance.");
    popUp->setChecked(path.popup != 0);
    form->addRow(popUp);
    auto* aimPart = new QComboBox(&dialog); // GR-117.
    for (const auto& [text, part] : {std::pair{"Automatic: a runway, or the buildings", BasePart::Automatic}, {"Runway: aircraft cannot use it until it is filled", BasePart::Runway}, {"Aircraft shelters", BasePart::Shelters},
        {"Buildings", BasePart::Buildings}, {"Air defences", BasePart::Defences}, {"Radar", BasePart::Radar}}) aimPart->addItem(text, static_cast<int>(part));
    aimPart->setCurrentIndex(std::max(0, aimPart->findData(static_cast<int>(path.aim_part))));
    aimPart->setToolTip("Small parts are hit less often than large ones.");
    form->addRow("Aim at", aimPart);
    form->addRow("Fire", quantity);
    form->addRow(assessment);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, &dialog);
    QPushButton* fire = buttons->addButton("Fire", QDialogButtonBox::AcceptRole);
    fire->setDefault(true);
    form->addRow(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);

    const int row = weaponTable_->currentRow();
    const QVariant chosen = row >= 0 && weaponTable_->item(row, 0) ? weaponTable_->item(row, 0)->data(Qt::UserRole) : QVariant();
    // Start on a weapon that can be fired now; keep the panel's choice if it can.
    const double targetRange = is_positional_display_solution(target->solution)
        ? staff::range_bearing(own->lon, own->lat, target->lon, target->lat).range_nm : 0.0;
    int preferred = -1;
    bool chosenUsable = false;
    for (uint8_t i = 0; i < own->weapon_count; ++i) {
        const auto& weapon = own->weapons[i];
        if (!employable(weapon) || weapon.ammo == 0) continue;
        weaponChoice->addItem(QString::fromUtf8(weapon.name), static_cast<uint>(weapon.weapon_id));
        const bool usable = weapon.ready && weapon_allows_engagement(target, &weapon) && (weapon.bomb || targetRange <= (flying(weapon, *target) ? airReach(weapon, *own, *target) : reachAt(weapon, TorpedoSpeed::Automatic)));
        if (chosen.isValid() && chosen.toUInt() == weapon.weapon_id) {
            weaponChoice->setCurrentIndex(weaponChoice->count() - 1);
            chosenUsable = usable;
        }
        if (preferred < 0 && usable) preferred = weaponChoice->count() - 1;
    }
    if (!weaponChoice->count()) {
        statusBar()->showMessage("No weapon with ammunition can engage a contact", 4000);
        return;
    }
    if (!chosenUsable && preferred >= 0) weaponChoice->setCurrentIndex(preferred);
    if (resumed) {
        weaponChoice->setCurrentIndex(std::max(0, weaponChoice->findData(static_cast<uint>(resumed->weapon))));
        torpedoSpeed->setCurrentIndex(std::max(0, torpedoSpeed->findData(static_cast<int>(resumed->speed))));
        searchLayer->setCurrentIndex(std::max(0, searchLayer->findData(static_cast<int>(resumed->path.search_layer))));
    }
    // The panel follows this choice, and the range ring follows the panel.
    const auto showChoice = [&] {
        for (int r = 0; r < weaponTable_->rowCount(); ++r)
            if (const auto* item = weaponTable_->item(r, 0); item && item->data(Qt::UserRole).isValid() &&
                    item->data(Qt::UserRole).toUInt() == weaponChoice->currentData().toUInt()) weaponTable_->selectRow(r);
    };
    showChoice();
    connect(weaponChoice, &QComboBox::currentIndexChanged, &dialog, showChoice);

    // The game keeps running while this is open, so everything is looked up
    // again each time instead of being remembered.
    int bombsShown = -1;
    auto refresh = [&] {
        const TrackState* ship = findTrack(shooterId);
        const TrackState* contact = findTrack(targetId);
        const WeaponState* weapon = nullptr;
        if (ship)
            for (uint8_t i = 0; i < ship->weapon_count; ++i)
                if (ship->weapons[i].weapon_id == weaponChoice->currentData().toUInt()) weapon = &ship->weapons[i];
        QString problem;
        QString outlook;
        const bool twoSpeeds = weapon && weapon->fast_range_nm > 0.0f;
        // Simple Controls leave torpedo speed, search, path and pop-up to the weapon.
        torpedoSpeed->setVisible(twoSpeeds && !simple_);
        form->labelForField(torpedoSpeed)->setVisible(twoSpeeds && !simple_);
        const bool medium = twoSpeeds && weapon->medium_range_nm > 0.0f;
        const int mediumItem = torpedoSpeed->findData(static_cast<int>(TorpedoSpeed::Medium));
        if (medium && mediumItem < 0) torpedoSpeed->insertItem(2, "Medium", static_cast<int>(TorpedoSpeed::Medium));
        else if (!medium && mediumItem >= 0) torpedoSpeed->removeItem(mediumItem);
        const auto wantedSpeed = static_cast<TorpedoSpeed>(torpedoSpeed->currentData().toInt());
        const auto runSpeed = [&](double range) -> double {
            const auto within = [&](float reach) { return range <= reach * game_weapon_employment::TORPEDO_FAST_MARGIN; };
            if (twoSpeeds && (wantedSpeed == TorpedoSpeed::Fast || (wantedSpeed == TorpedoSpeed::Automatic && within(weapon->fast_range_nm)))) return weapon->fast_speed_kts;
            if (medium && (wantedSpeed == TorpedoSpeed::Medium || (wantedSpeed == TorpedoSpeed::Automatic && within(weapon->medium_range_nm)))) return weapon->medium_speed_kts;
            return weapon->speed_kts;
        };
        const double reach = !weapon ? 0.0 : ship && contact && flying(*weapon, *contact) ? airReach(*weapon, *ship, *contact) : reachAt(*weapon, wantedSpeed);
        const bool plots = !simple_ && weapon && weapon->path_points > 0 && contact && is_positional_display_solution(contact->solution);
        for (QWidget* part : {pathRow, searchRow}) { part->setVisible(plots); form->labelForField(part)->setVisible(plots); }
        if (plots && contact->platform_domain == PlatformDomain::Land) { // Nothing to switch on: only missiles without a seeker reach a base.
            searchRow->setVisible(false);
            form->labelForField(searchRow)->setVisible(false);
        }
        popUp->setVisible(!simple_ && weapon && weapon->popup == 1);
        const bool ashore = !simple_ && weapon && (weapon->weapon_type == 1 || weapon->weapon_type == 6) && contact && contact->platform_domain == PlatformDomain::Land;
        aimPart->setVisible(ashore); form->labelForField(aimPart)->setVisible(ashore);
        const bool homes = !simple_ && weapon && weapon->weapon_type == 4 && weapon->spread == 0;
        searchLayer->setVisible(homes); form->labelForField(searchLayer)->setVisible(homes);
        searchNm->setVisible(search->currentData().toInt() == SEEKER_AT_DISTANCE);
        straight->setVisible(path.count > 0);
        game_weapon_path::Shape way;
        if (plots && ship) {
            const WeaponPlot shown{shooterId, targetId, weapon->path_points, reach, weapon->weapon_type == 4 ? 0.0 : game_weapon_path::SHARPEST_TURN_DEG};
            way = game_weapon_path::measure(path, ship->lon, ship->lat, contact->lon, contact->lat);
            pathText->setText(path.count == 0 ? QString("Straight there") : QString("%1 waypoint%2, %3 nm").arg(path.count).arg(path.count == 1 ? "" : "s").arg(way.length_nm, 0, 'f', 1));
            if (path.count > 0) plot_->showWeaponPath(shown, path); else plot_->hideWeaponPath();
        } else plot_->hideWeaponPath();
        if (!canCommand() || controlledId_ != shooterId || !ship) problem = "The firing ship is no longer under command.";
        else if (!contact) problem = "The contact has been lost.";
        else if (!weapon || weapon->ammo == 0) problem = "No ammunition left.";
        else if (!weapon->ready) problem = "This weapon is reloading.";
        else if (!weapon_allows_engagement(contact, weapon)) problem = "The track is not good enough for this weapon.";
        if (contact && ship) {
            const bool ranged = is_positional_display_solution(contact->solution);
            const auto line = staff::range_bearing(ship->lon, ship->lat, contact->lon, contact->lat);
            situation->setText(QString::fromUtf8(contact->label) + (ranged
                ? QString("   %1°   %2 nm (estimated)").arg(line.bearing_deg, 0, 'f', 0).arg(line.range_nm, 0, 'f', 1)
                : QString("   bearing %1°, range unknown").arg(contact->bearing_deg, 0, 'f', 0)));
            if (weapon && problem.isEmpty()) {
                if (is_bearing_only_launch(contact, weapon))
                    outlook = weapon->spread ? "Fired down the bearing: it may hit any ship along the line." : "Bearing-only launch: the seeker may lock any ship along the line.";
                else if (weapon->bomb)
                    outlook = weapon->weapon_type == 6 ? "The aircraft goes down and strafes the target once. A new course breaks it off." : "The aircraft flies to the target and drops them. A new course breaks off the run."; // GR-118.
                else if (ranged && line.range_nm > reach)
                    problem = QString(flying(*weapon, *contact) ? "Out of range: fire within %1 nm." : "Out of range: this weapon reaches %1 nm.").arg(reach, 0, 'f', 1);
                else if (const std::string why = plots && path.count ? game_weapon_path::problem(path, way, weapon->path_points, reach,
                             weapon->weapon_type == 4 ? 0.0 : game_weapon_path::SHARPEST_TURN_DEG) : std::string(); !why.empty())
                    problem = QString::fromStdString("It " + why + ".");
                else {
                    outlook = QString(flying(*weapon, *contact) ? "Fire within %1 nm." : "Maximum range %1 nm.").arg(reach, 0, 'f', 1);
                    if (path.count && !plots) outlook += " This weapon goes straight there; the path is not used.";
                    const double run = plots && path.count ? way.length_nm : line.range_nm;
                    const double minutes = staff::travel_minutes(run, runSpeed(run));
                    if (weapon->weapon_type != 2 && minutes >= 0.0)
                        outlook += QString(weapon->weapon_type == 4 ? " Run time about %1 min %2 s." : " Flight time about %1 min %2 s.").arg(static_cast<int>(minutes))
                            .arg(static_cast<int>(minutes * 60.0) % 60);
                }
            }
        }
        if (weapon) {
            const bool gun = weapon->weapon_type == 2 || weapon->weapon_type == 6; // One order fires one gun salvo, then it reloads.
            quantity->setRange(1, gun ? 1 : weapon->spread ? std::max<int>(weapon->spreads_ready, 1) : std::clamp<int>(weapon->ammo, 1, weapon->bomb ? 50 : 8));
            if (const int chosen = weapon->bomb && !gun ? weapon->weapon_id : -1; chosen != bombsShown) { // GR-118: usually all in one run.
                bombsShown = chosen;
                if (weapon->bomb && !gun) quantity->setValue(quantity->maximum());
            }
            quantity->setSuffix(gun ? QString(weapon->weapon_type == 6 ? " pass" : " salvo") : weapon->spread ? QString(" of %1 loaded mounts, %2 tubes each").arg(weapon->spreads_ready).arg(weapon->spread)
                                                       : QString(" of %1").arg(weapon->ammo));
        }
        assessment->setText(problem.isEmpty() ? outlook : problem);
        assessment->setStyleSheet(problem.isEmpty() ? QString() : QString("color: %1; font-weight: bold;").arg(theme::current().warning.name()));
        fire->setEnabled(problem.isEmpty());
    };
    refresh();
    connect(weaponChoice, qOverload<int>(&QComboBox::currentIndexChanged), &dialog, [&](int) { refresh(); });
    connect(torpedoSpeed, qOverload<int>(&QComboBox::currentIndexChanged), &dialog, [&](int) { refresh(); });
    if (resumed) quantity->setValue(resumed->quantity);
    connect(search, qOverload<int>(&QComboBox::currentIndexChanged), &dialog, [&](int) { refresh(); });
    connect(straight, &QPushButton::clicked, &dialog, [&] {
        path = WeaponPath();
        const bool before = search->currentData().toInt() == SEEKER_AT_DISTANCE;
        while (search->count() > 2) search->removeItem(1);
        search->setCurrentIndex(before ? 1 : 0);
        refresh();
    });
    constexpr int PlotFirst = 2;
    connect(plotPath, &QPushButton::clicked, &dialog, [&] { dialog.done(PlotFirst); });
    QTimer live;
    connect(&live, &QTimer::timeout, &dialog, [&] { refresh(); });
    live.start(250);

    const int answer = dialog.exec();
    live.stop();
    if (answer == QDialog::Accepted) refresh(); // Before the path is taken off the map.
    plot_->hideWeaponPath();
    if (answer == PlotFirst) {
        const TrackState* ship = findTrack(shooterId);
        const WeaponState* weapon = nullptr;
        for (uint8_t i = 0; ship && i < ship->weapon_count; ++i)
            if (ship->weapons[i].weapon_id == weaponChoice->currentData().toUInt()) weapon = &ship->weapons[i];
        if (!weapon) return;
        const auto speed = static_cast<TorpedoSpeed>(torpedoSpeed->currentData().toInt());
        plot_->plotWeaponPath({shooterId, targetId, weapon->path_points, reachAt(*weapon, speed),
            weapon->weapon_type == 4 ? 0.0 : game_weapon_path::SHARPEST_TURN_DEG});
        engagement_ = Engagement{shooterId, targetId, weapon->weapon_id, quantity->value(), speed, WeaponPath()};
        engagement_->path.popup = popUp->isChecked() ? 1 : 0;
        engagement_->path.aim_part = static_cast<BasePart>(aimPart->currentData().toInt());
        engagement_->path.search_layer = static_cast<SearchLayer>(searchLayer->currentData().toInt());
        pathTorpedo_ = 0;
        plot_->setFocus();
        return;
    }
    if (answer != QDialog::Accepted) return;
    if (!fire->isEnabled()) {
        statusBar()->showMessage("Not fired: " + assessment->text(), 5000);
        return;
    }
    const auto weaponId = static_cast<uint8_t>(weaponChoice->currentData().toUInt());
    const bool pathed = !pathRow->isHidden(); // Otherwise the weapon cannot follow one.
    for (int i = 0; i < quantity->value(); ++i) {
        pendingTorpedoSpeed_ = static_cast<TorpedoSpeed>(torpedoSpeed->currentData().toInt());
        if (pathed) {
            pendingPath_ = path;
            pendingPath_.seeker_at = static_cast<uint8_t>(search->currentData().toInt());
            pendingPath_.seeker_nm = pendingPath_.seeker_at == SEEKER_AT_DISTANCE ? static_cast<float>(searchNm->value()) : 0.0f;
        }
        pendingPath_.popup = !popUp->isHidden() && popUp->isChecked() ? 1 : 0;
        pendingPath_.aim_part = aimPart->isHidden() ? BasePart::Automatic : static_cast<BasePart>(aimPart->currentData().toInt());
        pendingPath_.search_layer = searchLayer->isHidden() ? SearchLayer::Automatic : static_cast<SearchLayer>(searchLayer->currentData().toInt());
        sendCommand(1, weaponId, targetId);
    } // The server checks each round.
}

void MainWindow::postAlert(const staff::Alert& alert) {
    using staff::AlertKind;
    const bool threat = alert.kind == AlertKind::IncomingMissile || alert.kind == AlertKind::OwnDamage;
    const bool wanted = threat ? staffOptions_.threats
        : alert.kind == AlertKind::Notice ? true
        : alert.kind == AlertKind::NewContact ? staffOptions_.contacts
        : alert.kind == AlertKind::WeaponResult ? staffOptions_.weapons : staffOptions_.refused;
    if (!wanted || debugView_) return;
    staffPanel_->post(alert);
    if (threat && staffOptions_.sound) QApplication::beep();
}

void MainWindow::refreshUnitList() {
    const auto order = debugView_ ? std::vector<uint64_t>{} : staff::unit_order(snapshot_);
    const TrackState* own = controlledId_ ? findTrack(controlledId_) : nullptr;
    const auto groups = group_orders::saved_numbers(snapshot_);
    const QSignalBlocker blocker(unitTable_);
    if (unitTable_->rowCount() != static_cast<int>(order.size())) unitTable_->setRowCount(static_cast<int>(order.size()));
    int selectedRow = -1;
    for (int row = 0; row < unitTable_->rowCount(); ++row) {
        const TrackState* track = findTrack(order[static_cast<size_t>(row)]);
        if (!track) continue;
        const bool friendly = track->solution == ContactSolution::Exact;
        QString bearing = "—", range = "—";
        if (track->solution == ContactSolution::BearingOnly) {
            bearing = QString::number(track->bearing_deg, 'f', 0) + "°";
        } else if (own && own != track) {
            const auto line = staff::range_bearing(own->lon, own->lat, track->lon, track->lat);
            bearing = QString::number(line.bearing_deg, 'f', 0) + "°";
            range = QString::number(line.range_nm, 'f', 1);
        }
        const QString cells[] = {QString::fromStdString(map_contact_short_name(*track)) + (unitNames_ == UnitNames::Names && track->tactical[0] ? " · " + QString::fromUtf8(track->tactical) : QString()) + (track->group && std::count(groups.begin(), groups.end(), track->group) ? " · " + (track->group_name[0] ? QString::fromUtf8(track->group_name) : QString("G%1").arg(track->group)) : QString())
            + (friendly && lobby_.mates().contains(commander(track->id)) ? " · " + commander(track->id) : QString()), bearing, range,
                                 track->motion_known ? QString::number(track->speed_kts, 'f', 0) : QString("—")};
        QColor color = friendly || track->affiliation == ContactAffiliation::Friendly ? theme::current().listFriendly
            : track->affiliation == ContactAffiliation::Hostile || staff::is_missile_contact(*track) ? theme::current().listHostile
            : track->affiliation == ContactAffiliation::Neutral ? theme::current().listNeutral : theme::current().listUnknown;
        color.setAlphaF(color.alphaF() * std::max(0.5, contact_aging::opacity(*track))); // Dimmed as on the map.
        for (int column = 0; column < 4; ++column) {
            auto* item = unitTable_->item(row, column);
            if (!item) unitTable_->setItem(row, column, item = new QTableWidgetItem);
            if (item->text() != cells[column]) item->setText(cells[column]);
            if (item->foreground().color() != color) item->setForeground(color);
            const Qt::Alignment side = (column ? Qt::AlignRight : Qt::AlignLeft) | Qt::AlignVCenter;
            if (item->textAlignment() != static_cast<int>(side)) item->setTextAlignment(side);
        }
        auto* name = unitTable_->item(row, 0);
        name->setData(Qt::UserRole, static_cast<qulonglong>(track->id));
        QFont font = name->font();
        if (font.bold() != (track == own)) { font.setBold(track == own); name->setFont(font); }
        if (track->id == selectedId_) selectedRow = row;
    }
    if (selectedRow < 0) unitTable_->clearSelection();
    else if (unitTable_->currentRow() != selectedRow || !unitTable_->item(selectedRow, 0)->isSelected())
        unitTable_->selectRow(selectedRow);
}

void MainWindow::showKeyboardShortcuts() {
    QString rows;
    const auto add = [&](const QString& key, const QString& text) {
        rows += "<tr><td><b>" + key + "</b>&nbsp;&nbsp;&nbsp;</td><td>" + text + "</td></tr>";
    };
    const auto heading = [&](const QString& text) { rows += "<tr><td colspan=2><br><i>" + text + "</i></td></tr>"; };
    const auto advanced = [&](const QString& key, const QString& text) { if (!simple_) add(key, text); };
    const QString ctrl = QKeySequence("Ctrl+F").toString(QKeySequence::NativeText).chopped(1); // Shows the Mac symbol there.
    heading("Mouse on the map");
    add("Click", "Command an own ship, or select a contact");
    add("Double-click", "Engage a contact; open an own ship's panel; center on open water");
    add("Drag from an own ship", "Set its course");
    add("Drag a waypoint, or a line between two", "Move it, or add one there; Delete removes the one pointed at");
    add("Engage, then Plot on Map", "Give a weapon waypoints of its own on the way to the target");
    add("Double-click a waypoint", "Orders to carry out there: speed, depth, radar, sonar, weapons, hold");
    add("Drag open water", "Move the map");
    add("Shift+drag, or B then drag", "Select own units with a box; orders then go to all of them. " + ctrl + "drag adds to them");
    add("Shift-click an own unit", "Add it to the selected units, or take it out");
    add("Right-click", "All orders for that unit or place");
    add("Point at a unit", "Show its details");
    add("Wheel", "Zoom");
    heading("Orders");
    add("F1 or " + ctrl + "1", "Engage the selected contact");
    advanced("Shift+F1", "Fire the selected weapon once, without the dialog");
    add("F2 or " + ctrl + "2", "Set speed");
    add("F3 or " + ctrl + "3", "Draw a route: click each waypoint, double-click the last");
    add("Shift+F3", "Type a course");
    add("F4 or " + ctrl + "4", "Formation editor: give the others places around this unit");
    add("F7 / F8", "Join the selected units into a group / split it");
    advanced("F9 or " + ctrl + "9", "Sensors and EMCON, in Unit Status");
    heading("Map (click the map or press Esc first)");
    add("Space / Backspace", "Next / previous contact");
    add("U", "Command the next own unit");
    add("C or 5", "Center on the selected unit");
    add("F", "Follow the selected unit");
    add("A or Home", "Show all units");
    add("Z / X", "Zoom in / out");
    add("Arrow keys", "Move the map");
    heading(simple_ ? "Scenario" : "Doctrine and scenarios");
    advanced(ctrl + "D", "Missions: what your side is to do, and who does it");
    advanced(ctrl + "R", "Rules of engagement for the side or one unit");
    add(ctrl + "I", "Briefing");
    add(ctrl + "O", "Load a scenario");
    advanced(ctrl + "E", "Scenario editor");
    advanced(ctrl + "Shift+D", "Database editor");
    heading("Players");
    add(ctrl + "T", "Players and chat: write to your side or to everyone");
    add("Pause or " + ctrl + "P", "Pause the game for everybody, or go on");
    heading("Tools");
    add(ctrl + "F", "Measure range and bearing");
    add(ctrl + "B", "Order of battle");
    add(ctrl + "M", "Overview map");
    add("F11 or " + ctrl + "0", "Map only: hide or restore all panels");
    add("Esc", "Cancel a drag or tool, clear a measurement, let go of a group or dismiss a staff message");
    advanced(QKeySequence("Ctrl+Shift+G").toString(QKeySequence::NativeText), "God Mode (server truth), when the server allows it");
    QMessageBox box(QMessageBox::NoIcon, "Keyboard Shortcuts", "<table>" + rows + "</table>", QMessageBox::Close, this);
    box.setTextFormat(Qt::RichText);
    box.exec();
}
