#pragma once

#include "protocol.hpp"
#include "display_history.hpp"
#include "snapshot_diagnostics.hpp"

#include <optional>
#include <QMainWindow>
#include <enet/enet.h>
#include <QTimer>
#include <cstdint>

class TacticalPlotWidget;
class QDockWidget;
class QDialog;
class QPlainTextEdit;
class QLabel;
class QDoubleSpinBox;
class QComboBox;
class QCheckBox;
class QPushButton;
class QTableWidget;

class MainWindow final : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(Side side, const QString& host, QWidget* parent = nullptr);
    ~MainWindow() override;

private slots:
    void pollNetwork();
    void launchMissile();
    void deployChaff();
    void fireGun();
    void inspectContact(uint64_t id);
    void showDatabaseMaintenance();
    void showTacticalContextMenu(uint64_t id, const QPoint& globalPosition);

private:
    void buildInterface();
    void connectToServer(const QString& host);
    void sendCommand(uint8_t action = 0, uint8_t weaponSlot = 0, uint64_t targetHandle = 0,
                     EmconModeOrder emconOrder = EmconModeOrder::Preserve,
                     SensorFamily sensorFamily = SensorFamily::None, uint32_t sensorId = 0,
                     EmconMode sensorMode = EmconMode::Passive);
    void setContactAffiliation(uint64_t targetHandle, ContactAffiliation affiliation);
    void handleSnapshot(const SnapshotPacket& snapshot);
    void toggleDebugView();
    void resetDebugView();
    void refreshInspector();
    void refreshWeaponControls();
    void appendEvent(const QString& event);
    const TrackState* findTrack(uint64_t id) const;

    Side side_;
    ENetHost* client_{nullptr};
    ENetPeer* peer_{nullptr};
    bool enetInitialized_{false};
    bool connected_{false};
    bool receivedSnapshot_{false};
    bool debugViewAvailable_{false};
    bool debugView_{false};
    bool syncedOrders_{false};
    SnapshotPacket snapshot_{};
    DisplayHistory history_{};
    SnapshotDiagnosticSampler pictureDiagnostics_{};
    uint64_t selectedId_{0};
    uint32_t controlledId_{0};
    uint64_t lastEventSequence_{0};

    QTimer networkTimer_;
    TacticalPlotWidget* plot_{nullptr};
    QDockWidget* commandDock_{nullptr};
    QDockWidget* sensorDock_{nullptr};
    QPlainTextEdit* eventLog_{nullptr};
    QDialog* inspectorDialog_{nullptr};
    QLabel* inspectorText_{nullptr};
    QLabel* connectionLabel_{nullptr};
    QDoubleSpinBox* heading_{nullptr};
    QDoubleSpinBox* speed_{nullptr};
    // GR-017: a positive depth or altitude in metres, whichever applies.
    QDoubleSpinBox* elevation_{nullptr};
    QComboBox* elevationPreset_{nullptr};
    QLabel* elevationStatus_{nullptr};
    QCheckBox* mast_{nullptr};
    bool elevationIsDepth_{false};
    double elevationUnitsPerMetre_{1.0}; // Aircraft altitude is shown in feet (GR-009).
    std::optional<float> pendingElevation_;
    MastOrder pendingMast_{MastOrder::Preserve};
    void configureElevation(const TrackState& own);
    void refreshElevation(const TrackState* own);
    QComboBox* emcon_{nullptr};
    QLabel* radarEmission_{nullptr};
    QComboBox* defensePosture_{nullptr};
    QComboBox* weaponControl_{nullptr};
    QTableWidget* weaponTable_{nullptr};
    QTableWidget* sensorTable_{nullptr};
    QLabel* sensorShipLabel_{nullptr};
    QPushButton* engageButton_{nullptr};
    QDoubleSpinBox* salvoSize_{nullptr};
    QDoubleSpinBox* maxRange_{nullptr};
    QDoubleSpinBox* chaffReserve_{nullptr};
    QDoubleSpinBox* missileReserve_{nullptr};
    QCheckBox* autoChaff_{nullptr};
    QCheckBox* autoCiws_{nullptr};
    QCheckBox* autoGuns_{nullptr};
};
