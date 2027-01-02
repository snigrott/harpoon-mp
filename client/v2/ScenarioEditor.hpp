#pragma once

#include "map_palette.hpp"
#include "protocol.hpp"
#include <QMainWindow>
#include <QTimer>
#include <filesystem>
#include <functional>
#include <memory>
#include <nlohmann/json_fwd.hpp>
#include <optional>

class QAction;
class QComboBox;
class QDoubleSpinBox;
class QFormLayout;
class QLabel;
class QLineEdit;
class QListWidget;
class QMenu;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;
class QCheckBox;
class QTabWidget;
class QTableWidget;
class FormationEditor;
class RulesPanel;
class Coastline;
class SeaDepths;
class ScenarioDocument;
class StrategyPanel;
class TacticalPlotWidget;
class UnitPalette;

// Makes and changes scenarios. The map is the game's own: click a unit to select it,
// drag it to move it. Scenarios that come with the game are never overwritten; a
// changed one is saved among the player's own.
class ScenarioEditor final : public QMainWindow {
    Q_OBJECT
public:
    explicit ScenarioEditor(QWidget* parent = nullptr);
    ~ScenarioEditor() override;
    // The folder with scenarios/ and database/.
    static std::filesystem::path dataRoot();
    void openFile(const QString& file); // As listed, or "new".
    void setCanPlay(bool on);
    void readPlatforms(); // After a change to the database.
    void setMapScheme(MapColorScheme scheme);

signals:
    void playRequested(const QString& file);
    void saved(const QString& file);

protected:
    void closeEvent(QCloseEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override; // Units dropped on the map.

private:
    enum class Pick { None, AddUnit, CopyUnit, AreaPoint, FieldFrom, FieldTo };
    void buildUnitsPage(QTabWidget* tabs);
    void buildSidesPage(QTabWidget* tabs);
    void buildScenarioPage(QTabWidget* tabs);
    QWidget* buildMinefields(QWidget* page); // GR-129.
    void refreshMinefields();
    void editField(const char* key, const std::function<void(nlohmann::ordered_json&)>& change);
    void placeField(bool fresh);
    void storeField(double lon, double lat);
    std::map<int, QString> mineNames() const;
    void pick(Pick what, const QString& prompt);
    void picked(double x, double y);
    template<class Change> void edit(const std::string& what, Change change);
    void changed();
    void refreshAll();
    void refreshPicture();
    void refreshUnits();
    void refreshUnit();
    void refreshUnitNames();
    void refreshSide();
    void setOrders(const std::string& id, const Strategy& orders);
    void refreshScenario();
    void runChecks();
    void select(uint32_t id);
    void chooseNewUnit(bool atPoint, double x = 0.0, double y = 0.0);
    void addUnit(double x, double y);
    void dropUnit(int platform, const QPointF& at);
    uint32_t hostAt(int platform, const QPointF& at) const; // The ship or base that would take the aircraft, or 0.
    void removeUnit();
    void addShipping(); // GR-095.
    void addLaneItems(QMenu& menu);
    void addAirTraffic(); // GR-099.
    bool readSea(); // The coastline and depths, when first needed.
    void editUnitRules();
    void drawRoute();
    void storeRoute(const RoutePacket& route);
    void openFormation(); // GR-089.
    bool storeStation(const CommandPacket& order);
    void refreshFormation();
    QString selectedName();
    void reportLostGuide(const QString& guide, const std::vector<uint32_t>& escorts); // After it left the formation.
    FormationEditor* formation_{nullptr};
    ContactAffiliation formationSide_{}; // Whose units it shows.
    QTimer formationTimer_;
    QAction* formationAction_{nullptr};
    QLabel *formationName_{nullptr}, *formationText_{nullptr};
    QWidget* formationRow_{nullptr};
    QPushButton* clearFormation_{nullptr};
    std::optional<TrackState> selectedTrack() const;
    SnapshotPacket picture_{}; // As the map shows it.
    void showMapMenu(uint64_t id, const QPoint& at);
    bool mayDiscard();
    bool save(bool askName);
    void play();
    void guarded(const std::function<void()>& action);

    std::unique_ptr<ScenarioDocument> document_;
    std::unique_ptr<struct EditorCatalog> catalog_;
    std::unique_ptr<Coastline> coast_;
    std::unique_ptr<SeaDepths> depths_;
    int merchants_{12}, boats_{4}; // As last asked for.
    uint32_t shippingSeed_{0};
    bool lanes_{true}, ranges_{true};
    int flights_{10}; // As last asked for.
    double flightHours_{4.0};
    uint32_t flightSeed_{0};
    bool airRoutes_{false};
    QString file_; // As listed; empty until saved.
    bool dirty_{false}, canPlay_{false}, valid_{false}, filling_{false};
    uint32_t selected_{0};
    Pick pick_{Pick::None};
    int areaPoint_{0};
    int newPlatform_{0};
    QString newEra_;
    QString newSide_{"BLUE"};
    QTimer checkTimer_;

    TacticalPlotWidget* plot_{nullptr};
    UnitPalette* palette_{nullptr};
    QTabWidget* tabs_{nullptr};
    QListWidget* checks_{nullptr};
    QLabel* prompt_{nullptr};
    QAction *undo_{nullptr}, *redo_{nullptr}, *copy_{nullptr}, *delete_{nullptr}, *play_{nullptr};

    QTableWidget* units_{nullptr};
    QWidget* unitForm_{nullptr};
    QLineEdit* name_{nullptr};
    QComboBox* unitNames_{nullptr};
    QComboBox* unitSide_{nullptr};
    QComboBox* platform_{nullptr};
    QLineEdit* nationality_{nullptr};
    QSpinBox* limit_{nullptr}; // GR-112.
    QSpinBox* unitGroup_{nullptr};
    QLineEdit* groupName_{nullptr}; // GR-098.
    QLineEdit *from_{nullptr}, *to_{nullptr}; // GR-091.
    QDoubleSpinBox *course_{nullptr}, *speed_{nullptr}, *elevation_{nullptr};
    QLabel *elevationName_{nullptr}, *place_{nullptr}, *routeText_{nullptr};
    QComboBox *radar_{nullptr}, *sonar_{nullptr}, *engines_{nullptr}, *loadout_{nullptr};
    QLabel *enginesName_{nullptr}, *loadoutName_{nullptr};
    QComboBox *base_{nullptr}, *airStart_{nullptr}; // GR-050.
    QLabel *baseName_{nullptr}, *startName_{nullptr}, *fuelName_{nullptr}, *tanksName_{nullptr};
    QSpinBox *fuel_{nullptr}, *tanks_{nullptr};
    QComboBox* unitMission_{nullptr};
    QPushButton* unitRules_{nullptr};
    QPushButton* clearRoute_{nullptr};

    QComboBox* side_{nullptr};
    QPlainTextEdit* briefing_{nullptr};
    QComboBox* style_{nullptr}; // GR-104.
    QLabel* regardName_[2]{};
    QComboBox* regard_[2]{};
    StrategyPanel* strategy_{nullptr};
    RulesPanel* rules_{nullptr};
    struct MineKind { int id = 0; QString name; double least = 50, most = 2000; bool moored = false; };
    std::vector<MineKind> mineKinds_;
    QWidget* fieldForm_{nullptr};
    QComboBox *field_{nullptr}, *mineKind_{nullptr}, *fieldStation_{nullptr};
    QSpinBox *fieldLines_{nullptr}, *fieldSpacing_{nullptr}, *fieldGap_{nullptr}, *fieldDepth_{nullptr};
    QCheckBox *fieldControlled_{nullptr}, *fieldOn_{nullptr};
    QPushButton *moveField_{nullptr}, *deleteField_{nullptr};
    QLabel* fieldText_{nullptr};
    bool freshField_{false};
    double fieldLon_{0.0}, fieldLat_{0.0}; // The first end, until the second is clicked.
    std::string chosenMission_; // Empty: the units without one.
    QComboBox *mission_{nullptr}, *ruleScope_{nullptr};
    QPushButton* deleteMission_{nullptr};
    QLineEdit* missionName_{nullptr};
    QLabel *missionNameLabel_{nullptr}, *missionUnits_{nullptr};

    QLineEdit* title_{nullptr};
    QPlainTextEdit* description_{nullptr};
    QDoubleSpinBox *latitude_{nullptr}, *longitude_{nullptr};
    QLineEdit* start_{nullptr};
    QComboBox *light_{nullptr}, *rain_{nullptr}, *layer_{nullptr}, *shipping_{nullptr};
    QSpinBox *seaState_{nullptr}, *windFrom_{nullptr}, *windKts_{nullptr}, *visibility_{nullptr}, *depth_{nullptr};
    QCheckBox* holdOrders_{nullptr}; // GR-124.
};
