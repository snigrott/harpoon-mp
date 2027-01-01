#pragma once

#include "game_coastline.hpp"
#include "BattleSounds.hpp"
#include <memory>
#include "game_doctrine.hpp"
#include <array>
#include <QToolBar>
#include <QElapsedTimer>

#include "protocol.hpp"
#include "game_clock.hpp"
#include "version_info.hpp"
#include "display_history.hpp"
#include "snapshot_diagnostics.hpp"
#include "StaffPicture.hpp"
#include "PlayersPanel.hpp"
#include "picture_packing.hpp"

#include <optional>
#include <vector>
#include <QByteArray>
#include <QElapsedTimer>
#include <QDialog>
#include <QMainWindow>
#include <QPointer>
#include "enet_library.hpp"
#include "public_address.hpp"
#include <QTimer>
#include <cstdint>

class TacticalPlotWidget;
class ClassicView;
class TimeButtons;
class FormationEditor;
enum class SymbolFill : uint8_t;
class QDockWidget;
class QCloseEvent;
class QProgressBar;
class PanelSection;
struct Theme;
class QPlainTextEdit;
class QLabel;
class QDoubleSpinBox;
class QComboBox;
class QCheckBox;
class QActionGroup;
class QPushButton;
class QTableWidget;
class QAction;
class QMenu;
class QDialog;
class StaffMessagePanel;
class RulesPanel;
class OrdersWindow;
class ScenarioLoader;
class ScenarioEditor;
class ContactPicture;
class DatabaseEditor;

class OrderListWindow;
class AirOperationsWindow;
class MainWindow final : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(Side side, const QString& host, QWidget* parent = nullptr);
    ~MainWindow() override;

signals: // For the start window. Handle them queued: the window may be deleted then.
    void joined();
    void refused(const QString& why);
    void joinAnother(); // The player wants to leave for a game on another server.

protected:
    void closeEvent(QCloseEvent* event) override;

private slots:
    void pollNetwork();
    void launchMissile();
    void deployChaff();
    void fireGun();
    void inspectContact(uint64_t id);
    void pickOnMap(uint64_t id);
    void activateOnMap(uint64_t id);
    void showDatabaseMaintenance();
    void openDatabase();
    void showTacticalContextMenu(uint64_t id, const QPoint& globalPosition, const TacticalPlotWidget* map = nullptr);

private:
    void buildInterface();
    void connectToServer();
    void finishLookup();
    void switchSide(Side side);
    void clearSnapshot();
    void resetGame(); // Forget the picture of a game that is over.
    void readGameInfo(const std::string& text);
    void readScenarioList(const std::string& text);
    void showBriefing();
    void openLoader();
    void openEditor(const QString& file);
    void requestScenario(ScenarioAction action, const QString& file = {});
    void showAreas();
    void sendCommand(uint8_t action = 0, uint8_t weaponSlot = 0, uint64_t targetHandle = 0,
                     EmconModeOrder emconOrder = EmconModeOrder::Preserve,
                     SensorFamily sensorFamily = SensorFamily::None, uint32_t sensorId = 0,
                     EmconMode sensorMode = EmconMode::Passive);
    void askIdentity(uint64_t targetHandle);
    void dropBuoy(uint32_t aircraft, BuoyKind kind);
    // GR-113.
    enum class MineTask : uint8_t { Lay, Sweep, MarkArea, MarkLane }; // GR-113, GR-127: what two clicks on the map are for.
    struct MineLine { uint32_t unit = 0, type = 0; uint16_t spacing_yd = 0; bool begun = false; double lon = 0.0, lat = 0.0; MineTask task = MineTask::Lay; uint8_t gear = 0, passes = 1; };
    void addMineItems(QMenu& menu, const TrackState& unit);
    void addSweepItems(QMenu& menu, const TrackState& unit);
    void addMineMarkItems(QMenu& menu);
    void orderSweep(uint32_t unit, uint8_t gear, int passes, const MineMark& lane);
    void pickMineLine(const char* what);
    void minePointPicked(double lon, double lat);
    void sendMineOrder(uint8_t order, CommandPacket command = {});
    void setContactAffiliation(uint64_t targetHandle, ContactAffiliation affiliation);
    void handleSnapshot(const SnapshotPacket& snapshot);
    void toggleDebugView();
    void resetDebugView();
    void refreshInspector();
    void refreshWeaponControls();
    void appendEvent(const QString& event);
    void selectContact(uint64_t id, bool takeCommand = true);
    void stackPanels();
    void connectMap(TacticalPlotWidget* map); // Clicks and orders on the main map or the Unit map.
    // Several own units that take orders together: selected here, or a group the server keeps (GR-098).
    void setGroup(std::vector<uint64_t> units, bool tell = true);
    void groupFor(uint64_t id); // Taking command of a unit takes those joined to it.
    void joinGroup();
    void splitGroup();
    void showFormation();
    FormationEditor* formation_{nullptr};
    void addGroupItems(QMenu* menu);
    std::vector<const TrackState*> groupUnits() const; // Empty unless the unit under command is one of them.
    std::vector<uint64_t> group_;
    bool groupSaved_{false}; // group_ is the saved group of the unit under command and changes with it.
    uint8_t savedGroup() const; // Its number, or zero.
    void refreshGroup();
    void nameGroup();
    // GR-111.
    enum class UnitNames { Names, Callsigns, Both };
    void labelUnits(SnapshotPacket& picture) const;
    void nameCallsign();
    void addTubeItems(QMenu* menu, const TrackState& boat); // GR-114.
    void readResult(const std::string& text); // GR-112.
    void showResult();
    nlohmann::json result_;
    QStringList objectives_;
    double limitSec_ = 0.0;
    QPointer<QDialog> resultWindow_;
    void loadCallsigns();
    void orderCallsign(uint64_t unit, const QString& callsign);
    UnitNames unitNames_ = UnitNames::Names;
    void orderGroup(uint64_t unit, GroupOrder order, uint64_t with = 0, const QString& name = {});
    QString groupName(uint8_t number) const;
    void addLaneItems(QMenu* menu, const TrackState& unit);
    std::unique_ptr<Coastline> coast_; // Read when a lane is first asked for.
    ClassicView* classic_{nullptr};
    QActionGroup* symbolChoices_{nullptr};
    QAction *overviewAction_{nullptr};
    QActionGroup* mapColorChoices_{nullptr};
    std::vector<QMenu*> tornMenus_; // Those that can stay open in a window of their own.
    void applySymbols();
    QString layoutKey() const;
    std::vector<QDockWidget*> allPanels() const;
    void showPanel(QDockWidget* dock);
    void showSection(PanelSection* section);
    void refreshUnitCard(const TrackState* own);
    void setMapOnly(bool on);
    void restoreLayout(const QByteArray& state);
    bool restoringLayout_{false};
    void refreshVersion();
    QString joinedText() const;
    VersionInfo serverVersion_{}; // Empty until the server has told us.
    bool canCommand() const;
    void addChoiceMenu(QMenu* parent, const QString& title, QComboBox* source, int count);
    void addDoctrineItems(QMenu* menu);
    void addMissionItems(QMenu* menu, const TrackState& unit);
    void sendRules(DoctrineScope scope, uint32_t id, uint32_t set, uint32_t reset, const Doctrine& values);
    void refreshDoctrine(const TrackState* controlled);
    void addSensorItems(QMenu* menu);
    void addSpeedItems(QMenu* menu);
    void setTheme(const Theme& choice);
    // Simple Controls (PlayView.hpp): what is shown, never what an order does.
    void setSimple(bool simple);
    void chooseSimple(bool simple); // By the player, so it is remembered.
    QMenu* buildControlsMenu();
    void orderSideWeapons(int control);
    void addSpeedChoices(QMenu* menu, const TrackState& own); // Throttles for an aircraft.
    QString customOrders(const TrackState& own) const; // What Simple Controls do not show of it.
    QComboBox* sideWeapons_{nullptr};
    QWidget *sideWeaponsRow_{nullptr}, *speedPresets_{nullptr}, *speedLabel_{nullptr}, *helmLabel_{nullptr}, *elevationLabel_{nullptr};
    QLabel* unitCustom_{nullptr};
    bool simple_{false};
    std::vector<QAction*> advancedOnly_{}, simpleOnly_{};
    QActionGroup* controlsChoice_{nullptr};
    void readMapScheme(); // Each kind of theme remembers its own.
    void applyMapScheme();
    int mapScheme_{-1}; // A MapColorScheme, or -1 to follow the theme.
    QElapsedTimer lastOrder_;
    void beginPlotCourse();
    void addWaypoint(double lon, double lat);
    void clearRoute();
    void sendRoute(const RoutePacket& route);
    void sendGroupRoute(const RoutePacket& route);
    void emergencyBlow();
    void crashDive();
    void callUp();
    void ramContact(uint64_t handle);
    void orderFollow(const std::vector<uint64_t>& whom, double distanceNm);
    void addFollowItems(QMenu* menu, const TrackState& own);
    void orderComputer(bool on);
    void requestTimeRate(int rate);
    void setTurnReady(bool ready);
    void sendName();
    void askName();
    void readPlayers(const std::string& text);
    // GR-101.
    void readUnits(const std::string& text);
    void refreshLobby();
    void lobbyOrder(LobbyAction action, const QString& name = {});
    void unitRequest(UnitAction action, uint32_t id, const QString& to = {});
    QString commander(uint64_t unit) const; // Who has it; empty for nobody.
    QString unitNames(const nlohmann::json& units) const;
    bool askedInstead(uint32_t unit); // It is a teammate's: the order will only ask for it. Says so.
    void addCommandItems(QMenu* menu, const TrackState& unit);
    PlayersPanel* playersPanel_{nullptr};
    QDockWidget* playersDock_{nullptr};
    TakeoverRequest* takeover_{nullptr};
    PlayersPanel::State lobby_;
    std::map<uint32_t, QString> commanders_;
    std::map<uint32_t, qint64> refusedUntil_; // Units a teammate keeps for now.
    QToolBar* lobbyBar_{nullptr};
    QLabel *lobbyLabel_{nullptr}, *unitPlayer_{nullptr};
    QPushButton *lobbyReady_{nullptr}, *lobbyGo_{nullptr};
    QAction *lobbyReadyShown_{nullptr}, *lobbyGoShown_{nullptr};
    picture_packing::Packer packer_;
    uint16_t port_{0};
    void refreshTurn();
    void stepTimeRate(int direction);
    bool sendPacket(const void* data, size_t size, const char* failure);
    void orderCourseTo(double lon, double lat);
    void askCourse();
    void askSpeed();
    void centerOnSelected();
    void followUnit(uint64_t id);
    void stepSelection(int step, bool ownUnits);
    void allocateWeapons();
    void plotTorpedoPath(uint64_t torpedo);
    void weaponPathPlotted(const WeaponPath& path);
    // What the Engage window goes on with after a path has been plotted on the map.
    struct Engagement { uint32_t shooter = 0; uint64_t target = 0; uint8_t weapon = 0; int quantity = 1; TorpedoSpeed speed = TorpedoSpeed::Automatic; WeaponPath path; };
    std::optional<Engagement> engagement_;
    uint32_t pathTorpedo_{0}; // The torpedo the path is for, if it is for one under way.
    WeaponPath pendingPath_{};
    bool pendingSetPath_{false};
    // GR-049, GR-050.
    void orderAircraft(uint32_t aircraft, AirOrder order, bool acceptRisk = false, uint32_t base = 0);
    void showAirOperations(uint32_t host = 0);
    void refreshFlight(const TrackState* own);
    void orderThrottle(int which);
    AirOperationsWindow* airOperations_{nullptr};
    QWidget* flightRow_{nullptr};
    QLabel* flightText_{nullptr};
    std::vector<QPushButton*> throttles_{};
    QPushButton* returnButton_{nullptr};
    QPushButton* airButton_{nullptr};
    void postAlert(const staff::Alert& alert);
    void refreshUnitList();
    void showKeyboardShortcuts();
    const TrackState* findTrack(uint64_t id) const;

    struct StaffOptions { bool contacts = true, threats = true, weapons = true, refused = true, sound = false; };

    Side side_;
    QString host_;
    QString playerName_; // GR-067: as the server has it.
    std::map<QString, QStringList> players_; // By side.
    uint16_t game_{0};         // As told by the server; pictures of another game are ignored.
    bool host_player_{false};  // Allowed to choose the scenario.
    bool briefingDue_{false}, showAllDue_{false};
    bool areaDraft_{false};
    uint8_t draftMission_{0};
    Strategy draftOrders_{};
    MineLine mineLine_;        // The line of mines being drawn. Unit 0: none.
    int picking_{-1};          // The point of the doctrine being picked on the map.
    std::optional<Side> nextSide_; // To change to once the requested scenario has started.
    QString scenarioFile_, scenarioTitle_, scenarioDescription_, briefing_;
    QString playStyles_; // GR-104: "BLUE Normal, RED Sneaky".
    OrdersWindow* orders_{nullptr};
    ScenarioLoader* loader_{nullptr};
    ScenarioEditor* editor_{nullptr};
    DatabaseEditor* database_{nullptr};
    QDialog* briefingWindow_{nullptr};
    ENetHost* client_{nullptr};
    ENetPeer* peer_{nullptr};
    static constexpr qint64 RetryMs = 5000;
    QPointer<QDialog> groupNaming_; // Its field is a child named GroupName.
    bool groupNew_ = false;         // Made here just now: ask for a name once the server has it.
    QWidget* handbook_ = nullptr; // Made when it is first opened.
    public_address::Lookup lookup_; // The address behind the name of the server.
    QElapsedTimer sinceLost_{}; // Runs while waiting to connect again.
    bool refused_{false};       // The server does not want this client; do not try again.
    uint16_t lostGame_{0};
    uint32_t lostControlledId_{0};
    uint64_t lostFollowedId_{0};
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
    uint64_t readUpTo_{0}, reportedRead_{0}; // GR-065: messages this side has seen, on any computer.
    bool newMessagesDue_{false};
    QElapsedTimer readReported_{};

    QTimer networkTimer_;
    TacticalPlotWidget* plot_{nullptr};
    QDockWidget* commandDock_{nullptr};
    PanelSection* movementSection_{nullptr};
    PanelSection* weaponSection_{nullptr};
    PanelSection* sensorSection_{nullptr};
    PanelSection* doctrineSection_{nullptr};
    std::vector<PanelSection*> sections_{};
    QLabel* unitName_{nullptr};
    QLabel* unitType_{nullptr};
    QLabel* unitCourse_{nullptr};
    QLabel* unitSpeed_{nullptr};
    QLabel* unitHull_{nullptr};
    QLabel* unitWarning_{nullptr};
    QLabel* unitLink_{nullptr};
    QProgressBar* hullBar_{nullptr};
    QPlainTextEdit* eventLog_{nullptr};
    QDockWidget* contactDock_{nullptr};
    std::vector<QDockWidget*> upperPanels_{}, lowerPanels_{};
    static constexpr int LayoutVersion = 3; // Raise it when the set of panels changes.
    QByteArray mapOnlyState_{};             // The layout to return to; empty when panels are shown.
    QAction* mapOnlyAction_{nullptr};
    QPushButton* contactEngage_{nullptr};
    QLabel* shipLabel_{nullptr};
    QLabel* inspectorText_{nullptr};
    ContactPicture* contactPicture_{nullptr}; // GR-077.
    QLabel* contactDescription_{nullptr};
    media::PictureLibrary pictures_;
    media::HullWatch hullWatch_;
    media::LaunchWatch launchWatch_;
    std::unique_ptr<BattleSounds> sounds_;
    QString shownPicture_;                // So that a picture is read once, not with every update.
    void showContactMedia(const TrackState* track);
    QLabel* connectionLabel_{nullptr};
    QLabel* timeLabel_{nullptr};
    QLabel* toolLabel_{nullptr};
    staff::PictureWatch pictureWatch_{};
    StaffOptions staffOptions_{};
    StaffMessagePanel* staffPanel_{nullptr};
    QDockWidget* unitDock_{nullptr};
    QTableWidget* unitTable_{nullptr};
    QAction* followAction_{nullptr};
    QDoubleSpinBox* heading_{nullptr};
    QDoubleSpinBox* speed_{nullptr};
    QComboBox* helm_{nullptr};
    // GR-018: a positive depth or altitude in metres, whichever applies.
    QDoubleSpinBox* elevation_{nullptr};
    QComboBox* elevationPreset_{nullptr};
    QLabel* elevationStatus_{nullptr};
    QCheckBox* mast_{nullptr};
    QCheckBox* wire_{nullptr};
    QCheckBox* snorkel_{nullptr};
    QCheckBox* linkJammer_{nullptr};
    QCheckBox* radarJammer_{nullptr}; // GR-123.
    QCheckBox* chaffLane_{nullptr};
    std::vector<QWidget*> elevationRows_{};
    bool elevationIsDepth_{false};
    double elevationUnitsPerMetre_{1.0}; // Aircraft altitude is shown in feet (GR-009).
    std::optional<float> pendingElevation_;
    MastOrder pendingMast_{MastOrder::Preserve};
    MastOrder pendingSnorkel_{MastOrder::Preserve};
    MastOrder pendingWire_{MastOrder::Preserve};
    SwitchOrder pendingLinkJammer_{SwitchOrder::Preserve};
    HelmMode pendingHelm_{HelmMode::Preserve};
    QCheckBox* pressOn_{};
    SwitchOrder pendingPressOn_{SwitchOrder::Preserve};
    bool pendingCourse_{false};
    bool pendingSpeed_{false};
    bool pendingBlow_{false};
    bool pendingCrashDive_{false};
    bool pendingCallUp_{false};
    bool pendingRam_{false};
    std::optional<std::vector<uint64_t>> pendingFollow_;
    double followNm_{2.0}; // Last distance chosen.
    SwitchOrder pendingComputer_{SwitchOrder::Preserve};
    TorpedoSpeed pendingTorpedoSpeed_{TorpedoSpeed::Automatic};
    uint32_t pendingTorpedoId_{0};
    QActionGroup* timeRates_{nullptr};
    OrderListWindow* orderList_{nullptr}; // GR-066.
    QToolBar* timeBar_{nullptr}; // GR-034. Harpoon Classic has the buttons in its command bar.
    TimeButtons* timeButtons_{nullptr};
    QToolBar* turnBar_{nullptr}; // GR-065. Hidden in a live game.
    QLabel* turnLabel_{nullptr};
    QPushButton* turnReady_{nullptr};
    void configureElevation(const TrackState& own);
    void refreshElevation(const TrackState* own);
    QComboBox* emcon_{nullptr};
    QLabel* radarEmission_{nullptr};
    QTableWidget* weaponTable_{nullptr};
    QTableWidget* sensorTable_{nullptr};
    QPushButton* engageButton_{nullptr};
    QComboBox* doctrineScope_{nullptr};
    RulesPanel* rules_{nullptr};
    QElapsedTimer doctrineEdited_;
};
