#include "MainWindow.hpp"
#include "TacticalPlotWidget.hpp"

#include <enet/enet.h>
#include <QDockWidget>
#include <QFormLayout>
#include <QGroupBox>
#include <QLabel>
#include <QPlainTextEdit>
#include <QDoubleSpinBox>
#include <QComboBox>
#include <QCheckBox>
#include <QPushButton>
#include <QStatusBar>
#include <QSignalBlocker>
#include <QMenuBar>
#include <QVBoxLayout>
#include <QWidget>
#include <QDateTime>
#include <algorithm>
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
    setWindowTitle(side_ == Side::Blue ? "Harpoon MP — Version 2 — BLUE" : "Harpoon MP — Version 2 — RED");
    resize(1440, 900);
    setMinimumSize(1000, 650);

    plot_ = new TacticalPlotWidget(this);
    setCentralWidget(plot_);
    connect(plot_, &TacticalPlotWidget::contactSelected, this, &MainWindow::inspectContact);

    auto* commandDock = new QDockWidget("Ship Status & Command", this);
    commandDock->setObjectName("ShipCommandDock");
    auto* panel = new QWidget(commandDock);
    auto* layout = new QVBoxLayout(panel);

    auto* statusGroup = new QGroupBox("Own Ship", panel);
    auto* statusForm = new QFormLayout(statusGroup);
    heading_ = new QDoubleSpinBox(statusGroup);
    heading_->setRange(0.0, 359.9); heading_->setDecimals(1); heading_->setSuffix(" °");
    speed_ = new QDoubleSpinBox(statusGroup);
    speed_->setRange(0.0, 60.0); speed_->setDecimals(1); speed_->setSuffix(" kt");
    radar_ = new QCheckBox("Active radar enabled", statusGroup);
    statusForm->addRow("Course", heading_);
    statusForm->addRow("Speed", speed_);
    statusForm->addRow("", radar_);
    layout->addWidget(statusGroup);

    auto* doctrineGroup = new QGroupBox("Weapons & Doctrine", panel);
    auto* doctrineForm = new QFormLayout(doctrineGroup);
    defensePosture_ = new QComboBox(doctrineGroup);
    defensePosture_->addItems({"HOLD", "DEFENSIVE", "FREE"});
    weaponControl_ = new QComboBox(doctrineGroup);
    weaponControl_->addItems({"HOLD", "TIGHT", "FREE"});
    salvoSize_ = new QDoubleSpinBox(doctrineGroup); salvoSize_->setRange(1, 4); salvoSize_->setDecimals(0);
    maxRange_ = new QDoubleSpinBox(doctrineGroup); maxRange_->setRange(10, 100); maxRange_->setSuffix(" %");
    chaffReserve_ = new QDoubleSpinBox(doctrineGroup); chaffReserve_->setRange(0, 20); chaffReserve_->setDecimals(0);
    missileReserve_ = new QDoubleSpinBox(doctrineGroup); missileReserve_->setRange(0, 20); missileReserve_->setDecimals(0);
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

    auto* weapons = new QGroupBox("Manual Actions", panel);
    auto* weaponLayout = new QVBoxLayout(weapons);
    missileSelection_ = new QComboBox(weapons);
    missileSelection_->setMinimumContentsLength(24);
    auto* missileButton = new QPushButton("Engage Selected Target", weapons);
    missileButton_ = missileButton;
    auto* chaffButton = new QPushButton("Deploy Chaff", weapons);
    weaponLayout->addWidget(missileSelection_);
    weaponLayout->addWidget(missileButton);
    weaponLayout->addWidget(chaffButton);
    connect(missileButton, &QPushButton::clicked, this, &MainWindow::launchMissile);
    connect(chaffButton, &QPushButton::clicked, this, &MainWindow::deployChaff);
    layout->addWidget(weapons);
    layout->addStretch(1);
    commandDock->setWidget(panel);
    addDockWidget(Qt::RightDockWidgetArea, commandDock);

    auto* logDock = new QDockWidget("Message & Event Log", this);
    logDock->setObjectName("EventLogDock");
    eventLog_ = new QPlainTextEdit(logDock);
    eventLog_->setReadOnly(true);
    eventLog_->setMaximumBlockCount(1000);
    eventLog_->setStyleSheet("QPlainTextEdit { background: #07131b; color: #b8d5df; font-family: monospace; }");
    logDock->setWidget(eventLog_);
    addDockWidget(Qt::BottomDockWidgetArea, logDock);
    resizeDocks({logDock}, {180}, Qt::Vertical);

    auto* inspectorDock = new QDockWidget("Contact Inspector", this);
    inspectorDock->setObjectName("ContactInspectorDock");
    inspectorText_ = new QLabel("Select a contact on the tactical display.", inspectorDock);
    inspectorText_->setWordWrap(true);
    inspectorText_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    inspectorText_->setMinimumWidth(230);
    inspectorDock->setWidget(inspectorText_);
    addDockWidget(Qt::RightDockWidgetArea, inspectorDock);
    inspectorDock->hide();

    auto* viewMenu = menuBar()->addMenu("&View");
    viewMenu->addAction(commandDock->toggleViewAction());
    viewMenu->addAction(logDock->toggleViewAction());
    viewMenu->addAction(inspectorDock->toggleViewAction());
    connectionLabel_ = new QLabel("Not connected", this);
    statusBar()->addPermanentWidget(connectionLabel_);
    statusBar()->showMessage("Version 2 Qt client — waiting for server");

    // Real-time control: every user adjustment immediately sends the current
    // ship settings. Initial values are populated with signals blocked above.
    connect(heading_, qOverload<double>(&QDoubleSpinBox::valueChanged), this,
            [this](double) { if (syncedOrders_) sendCommand(); });
    connect(speed_, qOverload<double>(&QDoubleSpinBox::valueChanged), this,
            [this](double) { if (syncedOrders_) sendCommand(); });
    connect(radar_, &QCheckBox::toggled, this,
            [this](bool) { if (syncedOrders_) sendCommand(); });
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
            connected_ = true;
            connectionLabel_->setText("Connected — " + QString(side_ == Side::Blue ? "BLUE" : "RED"));
            JoinPacket join{PacketType::JoinSide, side_};
            ENetPacket* packet = enet_packet_create(&join, sizeof(join), ENET_PACKET_FLAG_RELIABLE);
            if (packet && enet_peer_send(peer_, 0, packet) != 0) enet_packet_destroy(packet);
            enet_host_flush(client_);
        } else if (event.type == ENET_EVENT_TYPE_RECEIVE) {
            if (event.packet->dataLength == sizeof(SnapshotPacket) &&
                event.packet->data[0] == static_cast<uint8_t>(PacketType::WorldSnapshot)) {
                SnapshotPacket incoming{};
                std::memcpy(&incoming, event.packet->data, sizeof(incoming));
                incoming.track_count = std::min<uint8_t>(incoming.track_count, 16);
                incoming.recent_event[sizeof(incoming.recent_event) - 1] = 0;
                for (auto& track : incoming.tracks) {
                    track.label[sizeof(track.label) - 1] = 0;
                    track.weapon_count = std::min<uint8_t>(track.weapon_count, MAX_TRACK_WEAPONS);
                    for (auto& weapon : track.weapons)
                        weapon.name[sizeof(weapon.name) - 1] = 0;
                }
                handleSnapshot(incoming);
            }
            enet_packet_destroy(event.packet);
        } else if (event.type == ENET_EVENT_TYPE_DISCONNECT) {
            connected_ = false;
            receivedSnapshot_ = false;
            syncedOrders_ = false;
            snapshot_ = SnapshotPacket{};
            history_.clear();
            plot_->setWorldState(snapshot_, history_);
            connectionLabel_->setText("Disconnected from server");
        }
    }
}

void MainWindow::handleSnapshot(const SnapshotPacket& incoming) {
    snapshot_ = incoming;
    history_.update(snapshot_);
    receivedSnapshot_ = true;
    plot_->setWorldState(snapshot_, history_);

    // The server publishes a per-platform inventory; the selector is rebuilt from it.
    for (uint8_t i = 0; i < snapshot_.track_count; ++i) {
        const auto& own = snapshot_.tracks[i];
        if (own.side != side_ || own.is_missile) continue;
        const int previousId = missileSelection_->currentData().isValid()
            ? missileSelection_->currentData().toInt() : 0;
        bool rebuild = missileSelection_->count() != own.weapon_count;
        for (uint8_t w = 0; !rebuild && w < own.weapon_count; ++w) {
            const auto& weapon = own.weapons[w];
            const QString label = QString("%1 | %2/%3 | %4 nm")
                .arg(QString::fromUtf8(weapon.name)).arg(weapon.ammo).arg(weapon.max_ammo)
                .arg(weapon.range_nm, 0, 'f', 1);
            rebuild = missileSelection_->itemText(w) != label ||
                      missileSelection_->itemData(w).toInt() != weapon.weapon_id;
        }
        if (rebuild) {
            const QSignalBlocker blocker(missileSelection_);
            missileSelection_->clear();
            for (uint8_t w = 0; w < own.weapon_count; ++w) {
                const auto& weapon = own.weapons[w];
                const QString label = QString("%1 | %2/%3 | %4 nm")
                    .arg(QString::fromUtf8(weapon.name)).arg(weapon.ammo).arg(weapon.max_ammo)
                    .arg(weapon.range_nm, 0, 'f', 1);
                missileSelection_->addItem(label, weapon.weapon_id);
            }
            const int restore = missileSelection_->findData(previousId);
            missileSelection_->setCurrentIndex(restore >= 0 ? restore : 0);
        }
        const int selectedWeaponId = missileSelection_->currentData().toInt();
        bool ready = false;
        for (uint8_t w = 0; w < own.weapon_count; ++w) {
            if (own.weapons[w].weapon_id == selectedWeaponId) {
                ready = own.weapons[w].ready && own.weapons[w].ammo > 0;
                break;
            }
        }
        const TrackState* target = selectedId_ ? findTrack(selectedId_) : nullptr;
        const bool targetValid = target && target->side != side_ && !target->is_missile;
        missileButton_->setEnabled(ready && targetValid);
        break;
    }

    if (!syncedOrders_) {
        for (uint8_t i = 0; i < snapshot_.track_count; ++i) {
            const auto& t = snapshot_.tracks[i];
            if (t.side == side_ && !t.is_missile) {
                const QSignalBlocker b1(heading_);
                const QSignalBlocker b2(speed_);
                const QSignalBlocker b3(radar_);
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
                speed_->setValue(t.speed_kts);
                radar_->setChecked(t.radar_active != 0);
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

    const QString event = QString::fromUtf8(snapshot_.recent_event);
    if (!event.isEmpty() && event != lastEvent_) {
        lastEvent_ = event;
        appendEvent(event);
    }
    statusBar()->showMessage(QString("T+%1 s   |   %2 tracks")
        .arg(snapshot_.sim_time_sec, 0, 'f', 1).arg(snapshot_.track_count));
    refreshInspector();
}

void MainWindow::sendCommand(uint8_t action, uint8_t weaponSlot, uint32_t targetId) {
    if (!connected_ || !peer_) {
        statusBar()->showMessage("No server connection — command not sent", 3000);
        return;
    }
    CommandPacket command{};
    command.target_heading_deg = static_cast<float>(heading_->value());
    command.target_speed_kts = static_cast<float>(speed_->value());
    command.target_id = targetId;
    command.radar_active = radar_->isChecked() ? 1 : 0;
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

void MainWindow::launchMissile() {
    if (!missileSelection_ || missileSelection_->currentIndex() < 0 || !selectedId_) {
        statusBar()->showMessage("Select a target contact before assigning a weapon", 3000);
        return;
    }
    sendCommand(1, static_cast<uint8_t>(missileSelection_->currentData().toUInt()), selectedId_);
}
void MainWindow::deployChaff() { sendCommand(2); }
void MainWindow::fireGun() { sendCommand(3, 2, selectedId_); }

void MainWindow::inspectContact(uint32_t id) {
    selectedId_ = id;
    plot_->setSelectedId(id);
    refreshInspector();
    for (auto* dock : findChildren<QDockWidget*>()) {
        if (dock->objectName() == "ContactInspectorDock") {
            dock->show();
            dock->raise();
            break;
        }
    }
}

const TrackState* MainWindow::findTrack(uint32_t id) const {
    for (uint8_t i = 0; i < snapshot_.track_count; ++i)
        if (snapshot_.tracks[i].id == id) return &snapshot_.tracks[i];
    return nullptr;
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
    const QString side = track->side == Side::Blue ? "BLUE" :
                         track->side == Side::Red ? "RED" : "UNKNOWN / ESM";
    const QString state = historical ? "CONTACT LOST (last known position)" :
                          (track->max_dp > 0 ? QString("HULL %1 / %2").arg(track->dp).arg(track->max_dp)
                                             : "HULL STATUS UNKNOWN");
    inspectorText_->setText(QString(
        "<b>%1</b><br>Track ID: %2<br>Side: %3<br>Status: %4<br>"
        "Position: %5, %6 nm<br>Course: %7°<br>Speed: %8 kt<br>"
        "Radar: %9<br>Missile ammunition: %10<br>Secondary ammunition: %11<br>Gun ammunition: %12")
        .arg(QString::fromUtf8(track->label)).arg(track->id).arg(side).arg(state)
        .arg(track->x_nm, 0, 'f', 2).arg(track->y_nm, 0, 'f', 2)
        .arg(track->heading_deg, 0, 'f', 1).arg(track->speed_kts, 0, 'f', 1)
        .arg(track->radar_active ? "ACTIVE" : "INACTIVE")
        .arg(track->missile_ammo).arg(track->alt_missile_ammo).arg(track->gun_ammo));
}

void MainWindow::appendEvent(const QString& event) {
    eventLog_->appendPlainText(QDateTime::currentDateTime().toString("HH:mm:ss") + "  " + event);
}
