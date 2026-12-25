#include "MainWindow.hpp"
#include "../../shared/game_vertical_motion.hpp"
#include "TacticalPlotWidget.hpp"
#include "database_maintenance.hpp"
#include "contact_presentation.hpp"

#include <enet/enet.h>
#include <QDockWidget>
#include <QDialog>
#include <QAction>
#include <QActionGroup>
#include <QKeySequence>
#include <QFormLayout>
#include <QGroupBox>
#include <QLabel>
#include <QPlainTextEdit>
#include <QDoubleSpinBox>
#include <QScrollArea>
#include <QComboBox>
#include <QStandardItemModel>
#include <QCheckBox>
#include <QTableWidget>
#include <QHeaderView>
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

MainWindow::MainWindow(Side side, const QString& host, QWidget* parent)
    : QMainWindow(parent), side_(side) {
    buildInterface();
    connectToServer(host);
    connect(&networkTimer_, &QTimer::timeout, this, &MainWindow::pollNetwork);
    networkTimer_.start(20);
}

MainWindow::~MainWindow() {
    networkTimer_.stop();
    if (peer_) enet_peer_disconnect_now(peer_, 0);
    if (client_) enet_host_destroy(client_);
    if (enetInitialized_) enet_deinitialize();
}

void MainWindow::buildInterface() {
    const char* sideTitle = side_ == Side::Blue ? "BLUE" : side_ == Side::Red ? "RED" : "NEUTRAL";
    setWindowTitle(QStringLiteral("Harpoon MP — Version " HARPOON_MP_VERSION " — ") + QString::fromLatin1(sideTitle));
    resize(1440, 900);
    setMinimumSize(1000, 650);

    plot_ = new TacticalPlotWidget(this);
    setCentralWidget(plot_);
    connect(plot_, &TacticalPlotWidget::contactSelected, this, &MainWindow::inspectContact);
    connect(plot_, &TacticalPlotWidget::contextMenuRequested,
            this, &MainWindow::showTacticalContextMenu);

    auto* commandDock = new QDockWidget("Ship Status & Command", this);
    commandDock_ = commandDock;
    commandDock->setObjectName("ShipCommandDock");
    auto* panel = new QWidget(commandDock);
    auto* layout = new QVBoxLayout(panel);

    auto* statusGroup = new QGroupBox("Own Ship", panel);
    auto* statusForm = new QFormLayout(statusGroup);
    heading_ = new QDoubleSpinBox(statusGroup);
    heading_->setRange(0.0, 359.9); heading_->setDecimals(1); heading_->setSuffix(" °");
    speed_ = new QDoubleSpinBox(statusGroup);
    speed_->setRange(0.0, 60.0); speed_->setDecimals(1); speed_->setSuffix(" kt");
    emcon_ = new QComboBox(statusGroup);
    emcon_->addItems({"Active", "Passive", "Intermittent", "Mixed"});
    if (auto* model = qobject_cast<QStandardItemModel*>(emcon_->model()); model && model->item(3))
        model->item(3)->setEnabled(false);
    emcon_->setCurrentIndex(static_cast<int>(EmconMode::Passive));
    emcon_->setEnabled(false);
    radarEmission_ = new QLabel("No controlled ship", statusGroup);
    statusForm->addRow("Course", heading_);
    statusForm->addRow("Speed", speed_);
    elevationPreset_ = new QComboBox(statusGroup);
    elevation_ = new QDoubleSpinBox(statusGroup);
    elevation_->setDecimals(0); elevation_->setSuffix(" m"); elevation_->setSingleStep(10);
    elevation_->setKeyboardTracking(false); // Order the finished number, not each digit.
    elevationStatus_ = new QLabel("Surface", statusGroup);
    mast_ = new QCheckBox("Raise mast (periscope depth only)", statusGroup);
    mast_->setToolTip("Needed for radar and ESM at periscope depth. Lowered automatically when the submarine leaves it.");
    statusForm->addRow("Go to", elevationPreset_);
    statusForm->addRow("Depth / altitude", elevation_);
    statusForm->addRow("Current", elevationStatus_);
    statusForm->addRow(mast_);
    refreshElevation(nullptr);
    statusForm->addRow("EMCON", emcon_);
    emcon_->setToolTip("Ship-level EMCON for fitted radars and active-capable sonars. Mixed is a derived status, not an order.");
    statusForm->addRow("Radar emission", radarEmission_);
    layout->addWidget(statusGroup);

    auto* doctrineGroup = new QGroupBox("Weapons & Doctrine", panel);
    auto* doctrineForm = new QFormLayout(doctrineGroup);
    defensePosture_ = new QComboBox(doctrineGroup);
    defensePosture_->addItems({"HOLD", "DEFENSIVE", "FREE"});
    weaponControl_ = new QComboBox(doctrineGroup);
    weaponControl_->addItems({"HOLD", "TIGHT", "FREE"});
    salvoSize_ = new QDoubleSpinBox(doctrineGroup); salvoSize_->setRange(1, 4); salvoSize_->setDecimals(0);
    maxRange_ = new QDoubleSpinBox(doctrineGroup); maxRange_->setRange(25, 100); maxRange_->setSuffix(" %");
    chaffReserve_ = new QDoubleSpinBox(doctrineGroup); chaffReserve_->setRange(0, 5); chaffReserve_->setDecimals(0);
    missileReserve_ = new QDoubleSpinBox(doctrineGroup); missileReserve_->setRange(0, 3); missileReserve_->setDecimals(0);
    autoChaff_ = new QCheckBox("Automatic chaff", doctrineGroup);
    autoCiws_ = new QCheckBox("Automatic point defense", doctrineGroup);
    autoGuns_ = new QCheckBox("Automatic guns", doctrineGroup);
    doctrineForm->addRow("Defense posture", defensePosture_);
    doctrineForm->addRow("Weapon control", weaponControl_);
    doctrineForm->addRow("Missile salvo", salvoSize_);
    doctrineForm->addRow("Max release range", maxRange_);
    doctrineForm->addRow("Chaff reserve", chaffReserve_);
    doctrineForm->addRow("Missile reserve", missileReserve_);
    doctrineForm->addRow("", autoChaff_);
    doctrineForm->addRow("", autoCiws_);
    doctrineForm->addRow("", autoGuns_);
    layout->addWidget(doctrineGroup);

    layout->addStretch(1);
    // Scroll rather than overlap the docks below when the window is short.
    auto* commandScroll = new QScrollArea(commandDock);
    commandScroll->setWidgetResizable(true);
    commandScroll->setFrameShape(QFrame::NoFrame);
    commandScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    commandScroll->setWidget(panel);
    commandScroll->setMinimumWidth(panel->minimumSizeHint().width());
    commandDock->setWidget(commandScroll);
    addDockWidget(Qt::RightDockWidgetArea, commandDock);

    // Keep the catalogue-backed inventory in its own wide dock. This gives
    // long weapon names and all four column headers room on the first paint.
    auto* weaponDock = new QDockWidget("Weapons & Defensive Stores", this);
    weaponDock->setObjectName("WeaponInventoryDock");
    auto* weapons = new QWidget(weaponDock);
    auto* weaponLayout = new QVBoxLayout(weapons);
    weaponTable_ = new QTableWidget(0, 4, weapons);
    weaponTable_->setHorizontalHeaderLabels({"Weapon / Store", "Magazine", "Range", "Status"});
    weaponTable_->verticalHeader()->setVisible(false);
    weaponTable_->setSelectionBehavior(QAbstractItemView::SelectRows);
    weaponTable_->setSelectionMode(QAbstractItemView::SingleSelection);
    weaponTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    weaponTable_->setAlternatingRowColors(true);
    weaponTable_->setMinimumSize(560, 230);
    weaponTable_->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    weaponTable_->horizontalHeader()->setMinimumSectionSize(90);
    weaponTable_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    weaponTable_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    weaponTable_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    weaponTable_->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    auto* engageButton = new QPushButton("Engage Selected Target", weapons);
    engageButton_ = engageButton;
    engageButton_->setEnabled(false);
    auto* chaffButton = new QPushButton("Deploy Chaff", weapons);
    weaponLayout->addWidget(weaponTable_);
    weaponLayout->addWidget(engageButton);
    weaponLayout->addWidget(chaffButton);
    connect(engageButton, &QPushButton::clicked, this, &MainWindow::launchMissile);
    connect(chaffButton, &QPushButton::clicked, this, &MainWindow::deployChaff);
    connect(weaponTable_, &QTableWidget::itemSelectionChanged,
            this, &MainWindow::refreshWeaponControls);
    weaponDock->setWidget(weapons);
    addDockWidget(Qt::RightDockWidgetArea, weaponDock);
    splitDockWidget(commandDock, weaponDock, Qt::Vertical);
    resizeDocks({commandDock, weaponDock}, {330, 330}, Qt::Vertical);

    // Independent dock: do not bury the sensor list below the command form
    // and magazine on a laptop-sized display.
    auto* sensorDock = new QDockWidget("Sensors / EMCON", this);
    sensorDock_ = sensorDock;
    sensorDock->setObjectName("SensorDock");
    auto* sensors = new QWidget(sensorDock);
    auto* sensorLayout = new QVBoxLayout(sensors);
    sensorShipLabel_ = new QLabel("No controlled ship", sensors);
    sensorShipLabel_->setTextFormat(Qt::PlainText);
    sensorShipLabel_->setWordWrap(true);
    sensorLayout->addWidget(sensorShipLabel_);
    sensorTable_ = new QTableWidget(0, 3, sensors);
    sensorTable_->setHorizontalHeaderLabels({"Sensor", "Type", "EMCON"});
    sensorTable_->verticalHeader()->setVisible(false);
    sensorTable_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    sensorTable_->setSelectionMode(QAbstractItemView::NoSelection);
    sensorTable_->setAlternatingRowColors(true);
    sensorTable_->setMinimumHeight(110);
    sensorTable_->setMinimumWidth(240);
    sensorTable_->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    sensorTable_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    sensorTable_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    sensorTable_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    sensorLayout->addWidget(sensorTable_);
    sensorDock->setWidget(sensors);
    addDockWidget(Qt::LeftDockWidgetArea, sensorDock);
    resizeDocks({sensorDock}, {270}, Qt::Horizontal);

    auto* logDock = new QDockWidget("Message & Event Log", this);
    logDock->setObjectName("EventLogDock");
    eventLog_ = new QPlainTextEdit(logDock);
    eventLog_->setReadOnly(true);
    eventLog_->setMaximumBlockCount(1000);
    eventLog_->setStyleSheet("QPlainTextEdit { background: #07131b; color: #b8d5df; font-family: monospace; }");
    logDock->setWidget(eventLog_);
    addDockWidget(Qt::BottomDockWidgetArea, logDock);
    resizeDocks({logDock}, {180}, Qt::Vertical);

    // Keep the contact inspector in a separate top-level window. Docking it
    // beside the command panel caused Qt to split the same narrow area and
    // cover/reduce the magazine table on smaller displays.
    inspectorDialog_ = new QDialog(this, Qt::Window);
    inspectorDialog_->setWindowTitle("Contact Inspector");
    inspectorDialog_->setModal(false);
    inspectorDialog_->setMinimumWidth(340);
    auto* inspectorLayout = new QVBoxLayout(inspectorDialog_);
    inspectorText_ = new QLabel("Select a contact on the tactical display.", inspectorDialog_);
    inspectorText_->setWordWrap(true);
    inspectorText_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    inspectorLayout->addWidget(inspectorText_);
    inspectorDialog_->resize(380, 240);
    inspectorDialog_->hide();

    // Keep the game menu inside the Harpoon-MP window on every platform.
    // Qt otherwise exports it to the global macOS menu bar.
    menuBar()->setNativeMenuBar(false);

    // Stable top-level command structure. Future functions are intentionally
    // visible but disabled so new features have an obvious home as they are built.
    auto addFutureAction = [](QMenu* menu, const QString& text) {
        QAction* action = menu->addAction(text);
        action->setEnabled(false);
        return action;
    };

    auto* gameMenu = menuBar()->addMenu("&Game");
    addFutureAction(gameMenu, "Load Scenario…");
    addFutureAction(gameMenu, "Connect…");
    addFutureAction(gameMenu, "Disconnect");
    gameMenu->addSeparator();
    QAction* exitAction = gameMenu->addAction("Exit");
    connect(exitAction, &QAction::triggered, this, &QWidget::close);

    auto* ordersMenu = menuBar()->addMenu("&Orders");
    addFutureAction(ordersMenu, "Plot Course…");
    addFutureAction(ordersMenu, "Set Course…");
    addFutureAction(ordersMenu, "Set Speed…");
    ordersMenu->addSeparator();
    QAction* engageMenuAction = ordersMenu->addAction("Engage Selected Contact");
    engageMenuAction->setEnabled(false);
    connect(engageMenuAction, &QAction::triggered, this, &MainWindow::launchMissile);
    connect(ordersMenu, &QMenu::aboutToShow, this, [this, engageMenuAction]() {
        const TrackState* target = selectedId_ ? findTrack(selectedId_) : nullptr;
        const TrackState* own = controlledId_ ? findTrack(controlledId_) : nullptr;
        bool weaponReady = false;
        const int row = weaponTable_ ? weaponTable_->currentRow() : -1;
        if (own && row >= 0 && weaponTable_->item(row, 0)) {
            const uint32_t weaponId = weaponTable_->item(row, 0)->data(Qt::UserRole).toUInt();
            for (uint8_t i = 0; i < own->weapon_count; ++i) {
                if (own->weapons[i].weapon_id == weaponId) {
                    weaponReady = (own->weapons[i].weapon_type == 1 || own->weapons[i].weapon_type == 2) &&
                                  own->weapons[i].ready && own->weapons[i].ammo > 0;
                    break;
                }
            }
        }
        engageMenuAction->setEnabled(!debugView_ && weaponReady && target && target->solution != ContactSolution::Exact && !target->is_missile);
    });
    addFutureAction(ordersMenu, "Disengage");
    ordersMenu->addSeparator();
    addFutureAction(ordersMenu, "Hold Position");

    auto* sensorsMenu = menuBar()->addMenu("&Sensors");
    auto* emconMenu = sensorsMenu->addMenu("EMCON");
    auto* emconActions = new QActionGroup(emconMenu);
    for (int i = 0; i < emcon_->count(); ++i) {
        auto* action = emconMenu->addAction(emcon_->itemText(i));
        emconActions->addAction(action);
        action->setCheckable(true);
        connect(action, &QAction::triggered, this, [this, i] {
            if (syncedOrders_ && i >= 0 && i < 3) emcon_->setCurrentIndex(i);
        });
    }
    connect(emconMenu, &QMenu::aboutToShow, this, [this, emconActions] {
        const auto actions = emconActions->actions();
        for (int i = 0; i < actions.size(); ++i) {
            actions[i]->setEnabled(i < 3 && !debugView_ && connected_ && syncedOrders_ && emcon_->isEnabled());
            actions[i]->setChecked(i == emcon_->currentIndex());
        }
    });
    auto* sonarMenu = sensorsMenu->addMenu("Sonar");
    addFutureAction(sonarMenu, "Active");
    addFutureAction(sonarMenu, "Intermittent");
    addFutureAction(sonarMenu, "Passive");
    addFutureAction(sensorsMenu, "ESM");
    addFutureAction(sensorsMenu, "ECM");

    auto* doctrineMenu = menuBar()->addMenu("&Doctrine");
    auto* wcsMenu = doctrineMenu->addMenu("Weapons Control");
    addFutureAction(wcsMenu, "HOLD");
    addFutureAction(wcsMenu, "TIGHT");
    addFutureAction(wcsMenu, "FREE");
    auto* postureMenu = doctrineMenu->addMenu("Defensive Posture");
    addFutureAction(postureMenu, "HOLD");
    addFutureAction(postureMenu, "DEFENSIVE");
    addFutureAction(postureMenu, "FREE");
    doctrineMenu->addSeparator();
    addFutureAction(doctrineMenu, "Automatic Chaff");
    addFutureAction(doctrineMenu, "Automatic Point Defense");
    addFutureAction(doctrineMenu, "Automatic Guns");

    auto* viewMenu = menuBar()->addMenu("&View");
    viewMenu->addAction(commandDock->toggleViewAction());
    viewMenu->addAction(sensorDock->toggleViewAction());
    viewMenu->addAction(logDock->toggleViewAction());
    QAction* godModeAction = viewMenu->addAction("Toggle God Mode (Server Truth)");
    godModeAction->setShortcut(QKeySequence(Qt::Key_G));
    godModeAction->setShortcutContext(Qt::ApplicationShortcut);
    godModeAction->setAutoRepeat(false);
    connect(godModeAction, &QAction::triggered, this, &MainWindow::toggleDebugView);
    QAction* inspectorAction = viewMenu->addAction("Contact Inspector");
    connect(inspectorAction, &QAction::triggered, this, [this]() {
        refreshInspector();
        inspectorDialog_->adjustSize();
        inspectorDialog_->show();
        inspectorDialog_->raise();
        inspectorDialog_->activateWindow();
    });

    viewMenu->addSeparator();
    auto* rangeMenu = viewMenu->addMenu("Range Rings");
    auto rangeToggle = [this, rangeMenu](const QString& text, bool RangeDisplayOptions::*field) {
        auto* action = rangeMenu->addAction(text);
        action->setCheckable(true);
        action->setChecked(plot_->rangeDisplayOptions().*field);
        connect(action, &QAction::toggled, this, [this, field](bool enabled) {
            auto options = plot_->rangeDisplayOptions();
            options.*field = enabled;
            plot_->setRangeDisplayOptions(options);
        });
    };
    rangeToggle("Show Radar Ring", &RangeDisplayOptions::radar);
    rangeToggle("Show Sonar Ring", &RangeDisplayOptions::sonar);
    rangeToggle("Show Gun Ring", &RangeDisplayOptions::gun);
    rangeToggle("Show Weapon-limit Ring", &RangeDisplayOptions::weapon_limit);
    addFutureAction(viewMenu, "Track History");
    addFutureAction(viewMenu, "Map Layers");
    auto* contactDisplayMenu = viewMenu->addMenu("Contact Display");
    auto displayToggle = [this, contactDisplayMenu](const QString& text, bool ContactDisplayOptions::*field) {
        auto* action = contactDisplayMenu->addAction(text);
        action->setCheckable(true);
        action->setChecked(plot_->contactDisplayOptions().*field);
        connect(action, &QAction::toggled, this, [this, field](bool enabled) {
            auto options = plot_->contactDisplayOptions();
            options.*field = enabled;
            plot_->setContactDisplayOptions(options);
        });
    };
    displayToggle("Show Uncertainty Areas", &ContactDisplayOptions::uncertainty_areas);
    displayToggle("Show Bearing-only Contacts", &ContactDisplayOptions::bearing_only_contacts);
    displayToggle("Show Contributing ESM Bearings", &ContactDisplayOptions::contributing_bearings);
    displayToggle("Show Bearing-error Boundaries", &ContactDisplayOptions::bearing_error_boundaries);
    displayToggle("Show Course and Speed Vectors", &ContactDisplayOptions::course_vectors);
    displayToggle("Show Historical Contacts", &ContactDisplayOptions::historical_contacts);
    auto* styleMenu = viewMenu->addMenu("Map Style");
    auto* styleGroup = new QActionGroup(styleMenu);
    styleGroup->setExclusive(true);
    for (const auto style : {MapStyle::Tactical, MapStyle::Topographic, MapStyle::Bathymetric}) {
        QAction* action = styleMenu->addAction(QString::fromLatin1(MapPalette::style_name(style)));
        action->setCheckable(true);
        styleGroup->addAction(action);
        action->setChecked(style == MapStyle::Tactical);
        connect(action, &QAction::triggered, this, [this, style]() { plot_->setMapStyle(style); });
    }
    auto* symbolMenu = viewMenu->addMenu("Contact Symbology");
    auto* symbolGroup = new QActionGroup(symbolMenu);
    symbolGroup->setExclusive(true);
    const std::pair<QString, ContactSymbolStyle> symbolChoices[] = {
        {QStringLiteral("Existing Harpoon Symbols"), ContactSymbolStyle::Existing},
        {QStringLiteral("MIL-STD-2525 Style"), ContactSymbolStyle::MilStd2525}
    };
    for (const auto& choice : symbolChoices) {
        QAction* action = symbolMenu->addAction(choice.first);
        action->setCheckable(true);
        symbolGroup->addAction(action);
        action->setChecked(choice.second == ContactSymbolStyle::MilStd2525);
        connect(action, &QAction::triggered, this, [this, style = choice.second]() {
            plot_->setContactSymbolStyle(style);
        });
    }

    auto* colorSchemeMenu = viewMenu->addMenu("Map Colour Scheme");
    auto* colorSchemeGroup = new QActionGroup(colorSchemeMenu);
    colorSchemeGroup->setExclusive(true);
    for (const auto scheme : {MapColorScheme::DefaultMap, MapColorScheme::ONC}) {
        const QString label = scheme == MapColorScheme::ONC ? "ONC" : "Default Map";
        QAction* action = colorSchemeMenu->addAction(label);
        action->setCheckable(true);
        colorSchemeGroup->addAction(action);
        action->setChecked(scheme == MapColorScheme::ONC);
        connect(action, &QAction::triggered, this, [this, scheme]() {
            plot_->setMapColorScheme(scheme);
        });
    }
    QAction* reloadPalette = viewMenu->addAction("Reload Map Palette");
    connect(reloadPalette, &QAction::triggered, this, [this]() {
        QString error;
        if (!plot_->reloadMapPalette(error))
            QMessageBox::warning(this, "Map Palette", "Keeping the previous palette.\n" + error);
    });

    auto* reportsMenu = menuBar()->addMenu("&Reports");
    addFutureAction(reportsMenu, "Own Ship Status");
    addFutureAction(reportsMenu, "Contact Report");
    addFutureAction(reportsMenu, "Damage Report");
    addFutureAction(reportsMenu, "Weapons Expenditure");
    addFutureAction(reportsMenu, "Detection Report");

    auto* editorMenu = menuBar()->addMenu("&Editor");
    addFutureAction(editorMenu, "Scenario Properties…");
    addFutureAction(editorMenu, "Sides…");
    addFutureAction(editorMenu, "Units…");
    addFutureAction(editorMenu, "Weather…");
    addFutureAction(editorMenu, "Events…");

    auto* maintenanceMenu = menuBar()->addMenu("&Maintenance");
    QAction* databaseMaintenanceAction = maintenanceMenu->addAction("Database Maintenance…");
    connect(databaseMaintenanceAction, &QAction::triggered, this, &MainWindow::showDatabaseMaintenance);

    auto* helpMenu = menuBar()->addMenu("&Help");
    addFutureAction(helpMenu, "Keyboard Shortcuts");
    QAction* aboutAction = helpMenu->addAction("About Harpoon-MP");
    connect(aboutAction, &QAction::triggered, this, [this]() {
        QMessageBox::about(this, "About Harpoon-MP",
            QStringLiteral("Harpoon-MP Version ") + QStringLiteral(HARPOON_MP_VERSION));
    });
    connectionLabel_ = new QLabel("Not connected", this);
    statusBar()->addPermanentWidget(connectionLabel_);
    statusBar()->showMessage(QStringLiteral("Version ") + QStringLiteral(HARPOON_MP_VERSION) + QStringLiteral(" Qt client — waiting for server"));

    // Real-time control: every user adjustment immediately sends the current
    // ship settings. Initial values are populated with signals blocked above.
    connect(heading_, qOverload<double>(&QDoubleSpinBox::valueChanged), this,
            [this](double) { if (syncedOrders_) sendCommand(); });
    connect(speed_, qOverload<double>(&QDoubleSpinBox::valueChanged), this,
            [this](double) { if (syncedOrders_) sendCommand(); });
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
    connect(emcon_, qOverload<int>(&QComboBox::currentIndexChanged), this,
            [this](int i) {
                if (syncedOrders_ && connected_ && i >= 0 && i <= 2)
                    sendCommand(0, 0, 0, emcon_order_for_mode(static_cast<EmconMode>(i)));
            });
    connect(defensePosture_, qOverload<int>(&QComboBox::currentIndexChanged), this,
            [this](int) { if (syncedOrders_) sendCommand(); });
    connect(weaponControl_, qOverload<int>(&QComboBox::currentIndexChanged), this,
            [this](int) { if (syncedOrders_) sendCommand(); });
    connect(salvoSize_, qOverload<double>(&QDoubleSpinBox::valueChanged), this,
            [this](double) { if (syncedOrders_) sendCommand(); });
    connect(maxRange_, qOverload<double>(&QDoubleSpinBox::valueChanged), this,
            [this](double) { if (syncedOrders_) sendCommand(); });
    connect(chaffReserve_, qOverload<double>(&QDoubleSpinBox::valueChanged), this,
            [this](double) { if (syncedOrders_) sendCommand(); });
    connect(missileReserve_, qOverload<double>(&QDoubleSpinBox::valueChanged), this,
            [this](double) { if (syncedOrders_) sendCommand(); });
    connect(autoChaff_, &QCheckBox::toggled, this,
            [this](bool) { if (syncedOrders_) sendCommand(); });
    connect(autoCiws_, &QCheckBox::toggled, this,
            [this](bool) { if (syncedOrders_) sendCommand(); });
    connect(autoGuns_, &QCheckBox::toggled, this,
            [this](bool) { if (syncedOrders_) sendCommand(); });
}

void MainWindow::connectToServer(const QString& host) {
    if (enet_initialize() != 0) {
        connectionLabel_->setText("ENet initialization failed");
        return;
    }
    enetInitialized_ = true;
    client_ = enet_host_create(nullptr, 1, 2, 0, 0);
    if (!client_) {
        connectionLabel_->setText("Could not create ENet client");
        return;
    }
    ENetAddress address{};
    const QByteArray hostBytes = host.toUtf8();
    if (enet_address_set_host(&address, hostBytes.constData()) != 0) {
        connectionLabel_->setText("Could not resolve server: " + host);
        return;
    }
    address.port = 7777;
    peer_ = enet_host_connect(client_, &address, 2, 0);
    if (!peer_) connectionLabel_->setText("Could not start server connection");
    else connectionLabel_->setText("Connecting to " + host + ":7777…");
}

void MainWindow::pollNetwork() {
    if (!client_) return;
    ENetEvent event{};
    while (enet_host_service(client_, &event, 0) > 0) {
        if (event.type == ENET_EVENT_TYPE_CONNECT) {
            connected_ = false;
            connectionLabel_->setText("Transport connected — awaiting side acceptance");
            QTimer::singleShot(5000, this, [this] {
                if (!connected_ && connectionLabel_->text() == "Transport connected — awaiting side acceptance")
                    connectionLabel_->setText("No join reply — check server version and connection");
            });
            JoinPacket join{PacketType::JoinSide, side_};
            ENetPacket* packet = enet_packet_create(&join, sizeof(join), ENET_PACKET_FLAG_RELIABLE);
            if (packet && enet_peer_send(peer_, 0, packet) != 0) enet_packet_destroy(packet);
            enet_host_flush(client_);
        } else if (event.type == ENET_EVENT_TYPE_RECEIVE) {
            if (event.packet->dataLength == sizeof(JoinResultPacket) &&
                event.packet->data[0] == static_cast<uint8_t>(PacketType::JoinResult)) {
                JoinResultPacket reply{};
                std::memcpy(&reply, event.packet->data, sizeof(reply));
                if (reply.protocol_version != NETWORK_PROTOCOL_VERSION ||
                    reply.result == JoinResultCode::ProtocolMismatch) {
                    connected_ = false;
                    connectionLabel_->setText("Server protocol version mismatch");
                } else if (reply.result == JoinResultCode::Accepted && reply.side == side_) {
                    connected_ = true;
                    debugViewAvailable_ = reply.debug_view_available == 1;
                    const char* name = side_ == Side::Blue ? "BLUE" : side_ == Side::Red ? "RED" : "NEUTRAL";
                    connectionLabel_->setText("Joined — " + QString::fromLatin1(name));
                } else if (!connected_) {
                    connectionLabel_->setText("Server rejected side selection");
                }
            } else if (connected_ && event.packet->dataLength > 0 &&
                       event.packet->data[0] == static_cast<uint8_t>(PacketType::WorldSnapshot)) {
                SnapshotPacket incoming{};
                if (!decode_snapshot(event.packet->data, event.packet->dataLength, incoming)) {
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
                handleSnapshot(incoming);
            } else if (connected_ && debugView_ && event.packet->dataLength > 0 &&
                       event.packet->data[0] == static_cast<uint8_t>(PacketType::DebugTruthSnapshot)) {
                SnapshotPacket truth{};
                if (decode_snapshot(event.packet->data, event.packet->dataLength, truth,
                                    PacketType::DebugTruthSnapshot)) {
                    for (auto& track : truth.tracks) track.label[sizeof(track.label) - 1] = 0;
                    plot_->setDebugTruth(truth);
                }
            } else if (connected_ && event.packet->dataLength == sizeof(SideEventPacket) &&
                       event.packet->data[0] == static_cast<uint8_t>(PacketType::SideEvent)) {
                SideEventPacket incoming{};
                std::memcpy(&incoming, event.packet->data, sizeof(incoming));
                incoming.text[sizeof(incoming.text) - 1] = '\0';
                if (incoming.protocol_version == NETWORK_PROTOCOL_VERSION &&
                    incoming.sequence > lastEventSequence_) {
                    if (incoming.sequence - lastEventSequence_ > 1)
                        appendEvent(QString("Event history gap: %1 event(s) unavailable").arg(
                            static_cast<qulonglong>(incoming.sequence - lastEventSequence_ - 1)));
                    lastEventSequence_ = incoming.sequence;
                    appendEvent(QString::fromUtf8(incoming.text));
                }
            }
            enet_packet_destroy(event.packet);
        } else if (event.type == ENET_EVENT_TYPE_DISCONNECT) {
            connected_ = false;
            debugViewAvailable_ = false;
            resetDebugView();
            receivedSnapshot_ = false;
            syncedOrders_ = false;
            emcon_->setEnabled(false);
            radarEmission_->setText("Disconnected");
            sensorTable_->setRowCount(0);
            sensorShipLabel_->setText("Disconnected");
            lastEventSequence_ = 0;
            snapshot_ = SnapshotPacket{};
            history_.clear();
            pictureDiagnostics_.clear();
            plot_->setControlledId(0);
            plot_->setWorldState(snapshot_, history_);
            connectionLabel_->setText("Disconnected from server");
            refreshWeaponControls();
        }
    }
}

void MainWindow::resetDebugView() {
    debugView_ = false;
    plot_->setDebugView(false);
    commandDock_->setEnabled(true);
    sensorDock_->setEnabled(true);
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
        plot_->setDebugView(true);
        inspectorDialog_->hide();
        commandDock_->setEnabled(false);
        sensorDock_->setEnabled(false);
        refreshWeaponControls();
    } else {
        resetDebugView();
    }
}

void MainWindow::handleSnapshot(const SnapshotPacket& incoming) {
    if (!snapshot_matches_viewer(incoming, side_)) {
        std::fprintf(stderr, "Rejected snapshot with foreign exact tracks for %s player\n",
                     player_side_name(side_));
        snapshot_ = SnapshotPacket{};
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
        sensorShipLabel_->setText("Contact picture rejected");
        inspectorDialog_->hide();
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
    connectionLabel_->setText("Joined — " + QString::fromLatin1(player_side_name(side_)));
    plot_->setWorldState(snapshot_, history_);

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
            return type == 2 ? 0 : type == 4 ? 2 : type == 5 ? 3 : 1;
        };
        std::vector<const WeaponState*> ordered;
        ordered.reserve(own.weapon_count);
        for (uint8_t w = 0; w < own.weapon_count; ++w) ordered.push_back(&own.weapons[w]);
        std::stable_sort(ordered.begin(), ordered.end(), [&](const auto* a, const auto* b) {
            return categoryOrder(a->weapon_type) < categoryOrder(b->weapon_type);
        });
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
            const QString status = weapon->weapon_type == 5 ? "Defensive store" :
                weapon->weapon_type == 4 ? "Torpedo — not yet employable" :
                weapon->weapon_type == 3 ? "Carried — not yet employable" :
                (weapon->ready && weapon->ammo ? "Ready" : "Unavailable");
            const QString magazine = weapon->max_ammo > 0
                ? QString("%1/%2").arg(weapon->ammo).arg(weapon->max_ammo)
                : QString("—");
            rebuild = rebuild || !nameItem || !magazineItem || !rangeItem || !statusItem ||
                nameItem->data(Qt::UserRole).toUInt() != weapon->weapon_id ||
                nameItem->text() != QString::fromUtf8(weapon->name) ||
                magazineItem->text() != magazine ||
                rangeItem->text() != (weapon->range_nm > 0 ? QString("%1 nm").arg(weapon->range_nm, 0, 'f', 1) : QString("—")) ||
                statusItem->text() != status;
            ++compareRow;
        }

        if (rebuild) {
            const QSignalBlocker blocker(weaponTable_);
            weaponTable_->setRowCount(desiredRows);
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
                    group->setBackground(QColor(48, 58, 68));
                    group->setForeground(QColor(220, 230, 238));
                    weaponTable_->setItem(row, 0, group);
                    for (int col = 1; col < 4; ++col) {
                        auto* blank = new QTableWidgetItem();
                        blank->setFlags(Qt::ItemIsEnabled);
                        weaponTable_->setItem(row, col, blank);
                    }
                    ++row;
                }
                auto* nameItem = new QTableWidgetItem(QString::fromUtf8(weapon.name));
                nameItem->setData(Qt::UserRole, weapon.weapon_id);
                const bool unavailable = weapon.weapon_type == 3 || weapon.weapon_type == 4 || weapon.weapon_type == 5;
                if (unavailable)
                    nameItem->setToolTip(weapon.weapon_type == 5
                        ? "Defensive store retained separately from weapon employment."
                        : weapon.weapon_type == 4
                            ? "Torpedo inventory is present; torpedo employment is not implemented yet."
                            : "Carried aboard; this missile role is not supported by the current employment model.");
                else if (!weapon.ready || weapon.ammo == 0)
                    nameItem->setToolTip("Unavailable, empty, or reloading");
                weaponTable_->setItem(row, 0, nameItem);
                weaponTable_->setItem(row, 1,
                    new QTableWidgetItem(weapon.max_ammo > 0
                        ? QString("%1/%2").arg(weapon.ammo).arg(weapon.max_ammo)
                        : QString("—")));
                weaponTable_->setItem(row, 2,
                    new QTableWidgetItem(weapon.range_nm > 0
                        ? QString("%1 nm").arg(weapon.range_nm, 0, 'f', 1) : QString("—")));
                const QString status = weapon.weapon_type == 5 ? "Defensive store" :
                    weapon.weapon_type == 4 ? "Not yet employable" :
                    weapon.weapon_type == 3 ? "Not yet employable" :
                    (weapon.ready && weapon.ammo ? "Ready" : "Unavailable");
                weaponTable_->setItem(row, 3, new QTableWidgetItem(status));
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
        sensorShipLabel_->setText(QString::fromUtf8(own.label) +
            (own.sensor_count ? QString(" — %1 fitted sensors").arg(own.sensor_count) :
                                QString(" — no fitted sensors reported")));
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
                sensorTable_->setItem(i, 1, new QTableWidgetItem(sensor.family == SensorFamily::Radar ? "Radar" : sensor.family == SensorFamily::Sonar ? "Sonar" : "ESM"));
                auto* button = new QPushButton(sensorTable_); sensorTable_->setCellWidget(i, 2, button);
                const uint32_t id = sensor.sensor_id; const SensorFamily family = sensor.family;
                connect(button, &QPushButton::clicked, this, [this, id, family] {
                    if (!syncedOrders_ || !connected_ || family == SensorFamily::ESM) return;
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
                .arg(sensor.controllable ? "Click to cycle ON / OFF / INT" : "Read only"));
            if (!sensor.controllable) { button->setText(sensor.family == SensorFamily::Radar ? "UNAVAILABLE" : "PASSIVE"); button->setStyleSheet("QPushButton { background-color: #667085; color: white; font-weight: bold; }"); }
            else if (sensor.mode == EmconMode::Active) { button->setText("ON"); button->setStyleSheet("QPushButton { background-color: #238636; color: white; font-weight: bold; }"); }
            else if (sensor.mode == EmconMode::Intermittent) { button->setText("INT"); button->setStyleSheet("QPushButton { background-color: #d29922; color: black; font-weight: bold; }"); }
            else { button->setText("OFF"); button->setStyleSheet("QPushButton { background-color: #da3633; color: white; font-weight: bold; }"); }
        }
    } else {
        sensorTable_->setRowCount(0);
        sensorShipLabel_->setText("No controlled ship");
    }
    refreshWeaponControls();

    if (!syncedOrders_) {
        for (size_t i = 0; i < snapshot_.track_count; ++i) {
            const auto& t = snapshot_.tracks[i];
            if (t.id == controlledId_ && t.solution == ContactSolution::Exact && !t.is_missile) {
                const QSignalBlocker b1(heading_);
                const QSignalBlocker b2(speed_);
                const QSignalBlocker b3(emcon_);
                const QSignalBlocker b4(defensePosture_);
                const QSignalBlocker b5(autoChaff_);
                const QSignalBlocker b6(autoCiws_);
                const QSignalBlocker b7(chaffReserve_);
                const QSignalBlocker b8(weaponControl_);
                const QSignalBlocker b9(salvoSize_);
                const QSignalBlocker b10(maxRange_);
                const QSignalBlocker b11(missileReserve_);
                const QSignalBlocker b12(autoGuns_);
                heading_->setValue(t.heading_deg);
                speed_->setMaximum(t.is_aircraft ? 1000.0 : 60.0);
                speed_->setValue(t.speed_kts);
                configureElevation(t);
                emcon_->setCurrentIndex(static_cast<int>(t.radar_emcon));
                defensePosture_->setCurrentIndex(static_cast<int>(t.defense.posture));
                autoChaff_->setChecked(t.defense.auto_chaff != 0);
                autoCiws_->setChecked(t.defense.auto_ciws != 0);
                chaffReserve_->setValue(t.defense.chaff_reserve);
                weaponControl_->setCurrentIndex(static_cast<int>(t.offense.wcs));
                salvoSize_->setValue(t.offense.missile_salvo_size);
                maxRange_->setValue(t.offense.max_range_pct);
                missileReserve_->setValue(t.offense.missile_reserve);
                autoGuns_->setChecked(t.offense.auto_guns != 0);
                syncedOrders_ = true;
                break;
            }
        }
    }

    refreshElevation(controlled);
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

    // Event history is delivered independently as ordered, reliable packets.
    // Snapshot.recent_event is legacy-only and intentionally ignored here.
    statusBar()->showMessage(QString("T+%1 s   |   %2 tracks")
        .arg(snapshot_.sim_time_sec, 0, 'f', 1).arg(snapshot_.track_count)
        + (snapshot_.truncated() ? QString(" / %1 visible — snapshot limit reached").arg(snapshot_.total_visible_tracks) : QString()));
    refreshInspector();
}

void MainWindow::sendCommand(uint8_t action, uint8_t weaponSlot, uint64_t targetHandle, EmconModeOrder emconOrder,
                             SensorFamily sensorFamily, uint32_t sensorId, EmconMode sensorMode) {
    const auto elevation = std::exchange(pendingElevation_, std::nullopt);
    const auto mast = std::exchange(pendingMast_, MastOrder::Preserve);
    if (debugView_) return;
    if (!connected_ || !peer_) {
        statusBar()->showMessage("No server connection — command not sent", 3000);
        return;
    }
    if (!syncedOrders_ || !controlledId_) return;
    CommandPacket command{};
    command.controlled_id = controlledId_;
    command.target_heading_deg = static_cast<float>(heading_->value());
    command.target_speed_kts = static_cast<float>(speed_->value());
    command.set_elevation = elevation ? 1 : 0;
    command.target_elevation_m = elevation.value_or(0.0f);
    command.mast_order = mast;
    command.target_contact_handle = targetHandle;
    command.emcon_order = emconOrder;
    command.sensor_family = sensorFamily; command.set_sensor_emcon = sensorFamily != SensorFamily::None;
    command.sensor_id = sensorId; command.sensor_emcon = sensorMode;
    command.fire_missile = action == 1 ? 1 : 0;
    command.weapon_slot = weaponSlot;
    command.deploy_chaff = action == 2 ? 1 : 0;
    command.fire_gun = action == 3 ? 1 : 0;
    command.defense.posture = static_cast<DoctrinePosture>(defensePosture_->currentIndex());
    command.defense.auto_chaff = autoChaff_->isChecked() ? 1 : 0;
    command.defense.auto_ciws = autoCiws_->isChecked() ? 1 : 0;
    command.defense.chaff_reserve = static_cast<uint8_t>(chaffReserve_->value());
    command.offense.wcs = static_cast<WeaponControlStatus>(weaponControl_->currentIndex());
    command.offense.missile_salvo_size = static_cast<uint8_t>(salvoSize_->value());
    command.offense.max_range_pct = static_cast<uint8_t>(maxRange_->value());
    command.offense.missile_reserve = static_cast<uint8_t>(missileReserve_->value());
    command.offense.auto_guns = autoGuns_->isChecked() ? 1 : 0;

    ENetPacket* packet = enet_packet_create(&command, sizeof(command), ENET_PACKET_FLAG_RELIABLE);
    if (!packet || enet_peer_send(peer_, 0, packet) != 0) {
        if (packet) enet_packet_destroy(packet);
        statusBar()->showMessage("Failed to queue command", 3000);
        return;
    }
    enet_host_flush(client_);
    if (action == 0) statusBar()->showMessage("Ship control updated", 1200);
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
        add("Surface", 0); add("Periscope", game_vertical_motion::PERISCOPE_DEPTH_M); add("Shallow", 60); add("Deep", 200);
        add("Maximum depth", elevation_->maximum());
    } else {
        elevation_->setRange(std::ceil(own.min_elevation_m * elevationUnitsPerMetre_),
                             std::floor(own.max_elevation_m * elevationUnitsPerMetre_));
        add("Very low", 100); add("Low", 500); add("Medium", 3000); add("High", 10000);
        add("Ceiling", elevation_->maximum());
    }
    elevation_->setValue(std::abs(own.ordered_elevation_m) * elevationUnitsPerMetre_);
}

void MainWindow::refreshElevation(const TrackState* own) {
    const bool controllable = own && own->elevation_controllable && connected_ && !debugView_;
    elevation_->setEnabled(controllable);
    elevationPreset_->setEnabled(controllable);
    const bool submarine = own && own->is_submarine;
    const bool periscope = submarine &&
        game_vertical_motion::domain_at_depth(-own->elevation_m) == OperatingDomain::Periscope;
    {
        const QSignalBlocker block(mast_);
        mast_->setChecked(own && own->em_mast_deployed);
    }
    mast_->setEnabled(controllable && periscope);
    if (!own) elevationStatus_->setText("No controlled unit");
    else if (!own->elevation_controllable) elevationStatus_->setText("Surface");
    else {
        const double scale = submarine ? 1.0 : 1.0 / 0.3048;
        const QString unit = submarine ? "m" : "ft";
        const double rate = own->vertical_rate_mps;
        const QString motion = std::abs(rate) < 0.05 ? QString("level")
            : submarine ? QString("%1 %2 m/s").arg(rate > 0 ? "rising" : "diving").arg(std::abs(rate), 0, 'f', 1)
            : QString("%1 %2 ft/min").arg(rate > 0 ? "climbing" : "descending").arg(std::abs(rate) * scale * 60, 0, 'f', 0);
        elevationStatus_->setText(QString("%1 %2 %3, %4").arg(std::abs(own->elevation_m) * scale, 0, 'f', 0)
            .arg(unit).arg(submarine ? "deep" : "high").arg(motion));
    }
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
    command.defense.posture = static_cast<DoctrinePosture>(defensePosture_->currentIndex());
    command.defense.auto_chaff = autoChaff_->isChecked() ? 1 : 0;
    command.defense.auto_ciws = autoCiws_->isChecked() ? 1 : 0;
    command.defense.chaff_reserve = static_cast<uint8_t>(chaffReserve_->value());
    command.offense.wcs = static_cast<WeaponControlStatus>(weaponControl_->currentIndex());
    command.offense.missile_salvo_size = static_cast<uint8_t>(salvoSize_->value());
    command.offense.max_range_pct = static_cast<uint8_t>(maxRange_->value());
    command.offense.missile_reserve = static_cast<uint8_t>(missileReserve_->value());
    command.offense.auto_guns = autoGuns_->isChecked() ? 1 : 0;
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
        selectable = (weapon.weapon_type == 1 || weapon.weapon_type == 2) && weapon.ready && weapon.ammo > 0;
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
        statusBar()->showMessage("Bearing-only launch: range unknown; the seeker may lock any ship along the line", 6000);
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

void MainWindow::inspectContact(uint64_t id) {
    if (debugView_) return;
    selectedId_ = id;
    const TrackState* selected = findTrack(id);
    if (selected && selected->solution == ContactSolution::Exact && !selected->is_missile && controlledId_ != id) {
        controlledId_ = id;
        syncedOrders_ = false;
        weaponTable_->setRowCount(0);
        handleSnapshot(snapshot_);
    }
    plot_->setSelectedId(id);
    refreshInspector();
    refreshWeaponControls();
    inspectorDialog_->adjustSize();
    inspectorDialog_->show();
    inspectorDialog_->raise();
    inspectorDialog_->activateWindow();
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
                ready = (weapon.weapon_type == 1 || weapon.weapon_type == 2) && weapon.ready && weapon.ammo > 0;
                break;
            }
        }
    }
    const TrackState* target = selectedId_ ? findTrack(selectedId_) : nullptr;
    const bool targetValid = weapon_allows_engagement(target, selectedWeapon);
    const bool bearingLaunch = is_bearing_only_launch(target, selectedWeapon);
    engageButton_->setText(bearingLaunch ? "Launch Down Bearing" : "Engage Selected Target");
    engageButton_->setEnabled(!debugView_ && connected_ && ready && targetValid);
    engageButton_->setToolTip(!targetValid ? QString::fromLatin1(contact_quality_reason(target))
        : !ready ? QStringLiteral("Select an available weapon")
        : bearingLaunch ? QStringLiteral("Range unknown: the seeker searches along the bearing and may lock any ship it finds")
        : QStringLiteral("Server validates the command"));
}

void MainWindow::refreshInspector() {
    if (!selectedId_ || !inspectorText_) return;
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
                                  track->solution == ContactSolution::ActiveSonarEcho ? "ACTIVE SONAR ECHO" :
                                 track->solution == ContactSolution::RadarTrack ?
                                     (radar_position_stale(*track) ? "RADAR TRACK (STALE)" : "RADAR TRACK") :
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
        const double dx = static_cast<double>(track->x_nm) - own->x_nm;
        const double dy = static_cast<double>(track->y_nm) - own->y_nm;
        const double range = std::hypot(dx, dy);
        double bearing = std::atan2(dx, dy) * 180.0 / 3.14159265358979323846;
        if (bearing < 0.0) bearing += 360.0;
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
    details += QString("Affiliation: %1<br>Status: %2<br>Solution: %3<br>")
                   .arg(affiliation)
                   .arg(historical ? "CONTACT LOST" : radar_position_stale(*track) ? "STALE POSITION" : "CURRENT")
                   .arg(solutionName);
    details += bearingRange + "<br>";

    if (!friendly) {
        details += QString("Game track quality: %1<br>")
                       .arg(QString::fromLatin1(contact_quality_name(track->fcs_quality)));
        if (!historical)
            details += QString("%1<br>").arg(QString::fromLatin1(contact_quality_reason(track)));
        details += QString("%1: %2 s<br>")
                       .arg(historical ? "Solution age at last report" : "Solution age")
                       .arg(track->solution_age_sec, 0, 'f', 1);
        const auto esmState = esm_presentation_state(*track);
        details += QString("ESM evidence: %1 (%2 live / %3 retained LOBs)<br>")
                       .arg(QString::fromLatin1(esm_inspector_status(esmState)))
                       .arg(static_cast<int>(track->esm_live_bearing_count))
                       .arg(static_cast<int>(track->esm_bearing_count));
    }

    if (passiveFix || track->solution == ContactSolution::RadarTrack ||
        track->solution == ContactSolution::ActiveSonarEcho) {
        details += QString("Uncertainty: ±%1 / %2 nm<br>")
                       .arg(track->uncertainty_major_nm, 0, 'f', 2)
                       .arg(track->uncertainty_minor_nm, 0, 'f', 2);
    }

    if (track->motion_known) {
        details += QString("Course: %1°<br>Speed: %2 kt<br>")
                       .arg(track->heading_deg, 0, 'f', 1)
                       .arg(track->speed_kts, 0, 'f', 1);
    } else {
        details += "Course: UNKNOWN<br>Speed: UNKNOWN<br>";
    }

    if (friendly) {
        const auto emconSummary = summarize_ship_emcon(track->sensors, track->sensor_count);
        const QString emconText = emconSummary == EmconDisplayMode::Mixed ? QStringLiteral("Mixed") :
            emconSummary == EmconDisplayMode::Unavailable
                ? QString::fromLatin1(emcon_mode_name(track->radar_emcon))
                : QString::fromLatin1(emcon_mode_name(static_cast<EmconMode>(emconSummary)));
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
    operation->addItem("Recalculate derived radar data", 1);
    layout->addWidget(new QLabel("Maintenance operation:", &dialog));
    layout->addWidget(operation);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, &dialog);
    auto* runButton = buttons->addButton("Run", QDialogButtonBox::AcceptRole);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    connect(runButton, &QPushButton::clicked, &dialog, [&]() {
        try {
            const auto databaseRoot = database_maintenance::find_database_root(
                QCoreApplication::applicationFilePath().toStdString());
            const auto result = database_maintenance::recalculate_derived_radar_data(databaseRoot / "sensors");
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

void MainWindow::showTacticalContextMenu(uint64_t id, const QPoint& globalPosition) {
    if (debugView_) return;
    QMenu menu(this);
    auto future = [](QMenu* parent, const QString& text) {
        QAction* action = parent->addAction(text);
        action->setEnabled(false);
        return action;
    };

    const TrackState* track = id ? findTrack(id) : nullptr;
    if (!track) {
        future(&menu, "Plot Course Here");
        menu.addSeparator();
        future(&menu, "Range / Bearing From Here");
        menu.addSeparator();
        future(&menu, "Center Map Here");
        future(&menu, "Place Reference Point");
        menu.exec(globalPosition);
        return;
    }

    QAction* title = menu.addAction(QString::fromUtf8(track->label));
    title->setEnabled(false);
    menu.addSeparator();

    if (track->solution == ContactSolution::Exact && !track->is_missile) {
        QMenu* engage = menu.addMenu("Engage Target…");
        QAction* selectedWeapon = engage->addAction("Engage selected target with selected weapon");
        const TrackState* target = selectedId_ ? findTrack(selectedId_) : nullptr;
        selectedWeapon->setEnabled(target && engageButton_ && engageButton_->isEnabled());
        connect(selectedWeapon, &QAction::triggered, this, &MainWindow::launchMissile);
        future(&menu, "Cease Engagement");
        menu.addSeparator();

        QMenu* movement = menu.addMenu("Course & Speed");
        future(movement, "Plot Course…");
        future(movement, "Set Course…");
        future(movement, "Set Speed…");
        future(movement, "Stop / Hold Position");
        menu.addSeparator();

        QMenu* sensors = menu.addMenu("Sensors");
        QMenu* emconMenu = sensors->addMenu("EMCON");
        auto* emconActions = new QActionGroup(emconMenu);
        for (int i = 0; i < emcon_->count(); ++i) {
            auto* action = emconMenu->addAction(emcon_->itemText(i));
            emconActions->addAction(action);
            action->setCheckable(true);
            action->setChecked(id == controlledId_ && i == emcon_->currentIndex());
            action->setEnabled(i < 3 && id == controlledId_ && syncedOrders_ && emcon_->isEnabled());
            connect(action, &QAction::triggered, this, [this, id, i] {
                if (id == controlledId_ && syncedOrders_ && i >= 0 && i < 3) emcon_->setCurrentIndex(i);
            });
        }
        QMenu* sonar = sensors->addMenu("Sonar");
        future(sonar, "Active");
        future(sonar, "Intermittent");
        future(sonar, "Passive");
        future(sensors, "ESM");
        future(sensors, "ECM");

        QMenu* doctrine = menu.addMenu("Doctrine");
        QMenu* wcs = doctrine->addMenu("Weapons Control");
        future(wcs, "HOLD"); future(wcs, "TIGHT"); future(wcs, "FREE");
        QMenu* posture = doctrine->addMenu("Defensive Posture");
        future(posture, "HOLD"); future(posture, "DEFENSIVE"); future(posture, "FREE");
        doctrine->addSeparator();
        future(doctrine, "Automatic Chaff");
        future(doctrine, "Automatic Point Defense");
        future(doctrine, "Automatic Guns");
        menu.addSeparator();

        QAction* status = menu.addAction("Ship Status…");
        connect(status, &QAction::triggered, this, [this, id]() { inspectContact(id); });
        future(&menu, "Weapons & Magazines…");
        future(&menu, "Sensor Status…");
        future(&menu, "Damage Report…");
    } else {
        QMenu* engage = menu.addMenu("Engage With…");
        QAction* selectedWeapon = engage->addAction("Controlled ship / selected weapon");
        bool weaponAvailable = false;
        const TrackState* own = controlledId_ ? findTrack(controlledId_) : nullptr;
        if (own && weaponTable_ && weaponTable_->currentRow() >= 0 &&
            weaponTable_->item(weaponTable_->currentRow(), 0)) {
            const uint32_t slot = weaponTable_->item(weaponTable_->currentRow(), 0)
                ->data(Qt::UserRole).toUInt();
            for (uint8_t i = 0; i < own->weapon_count; ++i) {
                const auto& weapon = own->weapons[i];
                if (weapon.weapon_id == slot)
                    weaponAvailable = (weapon.weapon_type == 1 || weapon.weapon_type == 2) && weapon.ready && weapon.ammo > 0;
            }
        }
        selectedWeapon->setEnabled(weaponAvailable);
        connect(selectedWeapon, &QAction::triggered, this, [this, id]() {
            selectedId_ = id;
            plot_->setSelectedId(id);
            launchMissile();
        });
        menu.addSeparator();

        QAction* report = menu.addAction("Contact Report…");
        connect(report, &QAction::triggered, this, [this, id]() { inspectContact(id); });
        future(&menu, "Sensor / Emitter Information…");
        menu.addSeparator();
        future(&menu, "Range / Bearing");
        future(&menu, "Center on Contact");
        future(&menu, "Track Contact");
        menu.addSeparator();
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
    }

    menu.addSeparator();
    future(&menu, "Range / Bearing Tool");
    future(&menu, track->solution == ContactSolution::Exact ? "Center on Ship" : "Center on Contact");
    future(&menu, track->solution == ContactSolution::Exact ? "Track Ship" : "Track Contact");
    menu.exec(globalPosition);
}
