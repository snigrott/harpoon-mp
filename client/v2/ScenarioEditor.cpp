// Before Qt, whose keyword "signals" is a variable in the simulation.
#include "scenario_document.hpp"
#include "scenario_shipping.hpp"
#include "scenario_air_traffic.hpp"
#include "ClientSettings.hpp"

#include "ScenarioEditor.hpp"
#include "FormationEditor.hpp"
#include "LaneMenu.hpp"
#include "DoctrineEditor.hpp"

#include "OrderPanels.hpp"
#include "RouteEditor.hpp"
#include "TacticalPlotWidget.hpp"
#include "Graticule.hpp"
#include "UnitPalette.hpp"
#include "mine_settings.hpp"
#include "scenario_places.hpp"
#include "naming.hpp"
#include <QRandomGenerator>
#include <QDropEvent>
#include <QGuiApplication>
#include "Theme.hpp"

#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QCloseEvent>
#include <QDialog>
#include <QDialogButtonBox>
#include <QHeaderView>
#include <QInputDialog>
#include <QKeySequence>
#include <QLabel>
#include <QFormLayout>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRandomGenerator>
#include <QScrollArea>
#include <QSpinBox>
#include <QSplitter>
#include <QStatusBar>
#include <QTabWidget>
#include <QTableWidget>
#include <QToolBar>
#include <QVBoxLayout>
#include <map>
#include <fstream>
#include <filesystem>

struct EditorCatalog {
    std::map<int, scenario_files::Platform> platforms;
    std::optional<naming::Catalog> names;
};

namespace {
using Json = ScenarioDocument::Json;

QString text_of(const Json& object, const char* key) {
    return object.is_object() && object.contains(key) && object[key].is_string() ? QString::fromStdString(object[key].get<std::string>()) : QString();
}
double number_of(const Json& object, const char* key, double fallback) {
    return object.is_object() && object.contains(key) && object[key].is_number() ? object[key].get<double>() : fallback;
}
// Leaves the cursor of a field that is being typed in alone.
void fill(QLineEdit* field, const QString& text) { if (field->text() != text) field->setText(text); }
void fill(QPlainTextEdit* field, const QString& text) { if (field->toPlainText() != text) field->setPlainText(text); }
void choose(QComboBox* box, const QString& key) {
    int index = box->findData(key);
    if (index < 0) { box->addItem(key, key); index = box->count() - 1; } // A value this editor does not offer.
    box->setCurrentIndex(index);
}
QComboBox* choices(QWidget* parent, std::initializer_list<std::pair<const char*, const char*>> list) {
    auto* box = new QComboBox(parent);
    for (const auto& [text, key] : list) box->addItem(text, QString(key));
    return box;
}
const char* domain_word(PlatformDomain domain) {
    return domain == PlatformDomain::Air ? "Aircraft" : domain == PlatformDomain::Subsurface ? "Submarines" : domain == PlatformDomain::Land ? "Air Bases" : "Ships";
}
ContactAffiliation affiliation(const QString& side) {
    return side == "BLUE" ? ContactAffiliation::Friendly : side == "RED" ? ContactAffiliation::Hostile : ContactAffiliation::Neutral;
}
QColor side_color(const QString& side, bool list) {
    const Theme& t = theme::current();
    return side == "BLUE" ? (list ? t.listFriendly : t.friendly) : side == "RED" ? (list ? t.listHostile : t.hostile) : (list ? t.listNeutral : t.neutral);
}
QDoubleSpinBox* spin(QWidget* parent, double low, double high, int decimals, const QString& suffix) {
    auto* box = new QDoubleSpinBox(parent);
    box->setRange(low, high); box->setDecimals(decimals); box->setSuffix(suffix);
    box->setKeyboardTracking(false);
    return box;
}
}

std::filesystem::path ScenarioEditor::dataRoot() {
    return client_root();
}

void ScenarioEditor::readPlatforms() {
    catalog_->platforms = scenario_files::platforms(dataRoot());
    catalog_->names.reset();
    try { std::string problem; catalog_->names = naming::load(dataRoot(), problem); }
    catch (const std::exception&) {} // Free-text unit names still work.
    const QSignalBlocker quiet(platform_);
    const QVariant now = platform_->currentData();
    platform_->clear();
    for (const auto domain : {PlatformDomain::Surface, PlatformDomain::Subsurface, PlatformDomain::Air, PlatformDomain::Land})
        for (const auto& [id, p] : catalog_->platforms)
            if (p.domain == domain) platform_->addItem(QString::fromStdString(p.name), id);
    platform_->setCurrentIndex(now.isValid() ? platform_->findData(now) : 0);
    palette_->setPlatforms(catalog_->platforms);
}

ScenarioEditor::ScenarioEditor(QWidget* parent)
    : QMainWindow(parent), document_(std::make_unique<ScenarioDocument>(ScenarioDocument::blank(DoctrineStore::instance().catalog()))), catalog_(std::make_unique<EditorCatalog>()) {
    resize(1280, 820);
    plot_ = new TacticalPlotWidget(this);
    plot_->setEditing(true);
    plot_->setOverviewVisible(false);
    const ClientSettings settings;
    plot_->setSymbolFill(settings.value("map/symbol_lines", false).toBool() ? SymbolFill::Line : SymbolFill::Filled);
    plot_->setReference(settings.value("map/reference", true).toBool());
    lanes_ = settings.value("map/editor_sea_lanes", true).toBool();
    ranges_ = settings.value("map/editor_military_areas", true).toBool();
    plot_->setSeaLanes(lanes_);
    airRoutes_ = settings.value("map/editor_air_routes", false).toBool();
    plot_->setAirRoutes(airRoutes_);
    plot_->setMilitaryAreas(ranges_);
    if (const int grid = settings.value("map/grid", 0).toInt(); graticule::valid(grid)) plot_->setGrid(grid);
    plot_->setMapStyle(static_cast<MapStyle>(std::clamp(settings.value("map/style", 0).toInt(), 0, 2)));

    auto* center = new QSplitter(Qt::Vertical, this);
    center->addWidget(plot_);
    checks_ = new QListWidget(center);
    checks_->setToolTip("What the game says about this scenario. Click a line to go to the unit.");
    checks_->setMinimumHeight(50);
    checks_->setWordWrap(true);
    center->addWidget(checks_);
    center->setStretchFactor(0, 1);
    center->setSizes({700, 90});
    tabs_ = new QTabWidget(this);
    tabs_->setMinimumWidth(380);
    auto* split = new QSplitter(Qt::Horizontal, this);
    palette_ = new UnitPalette(this);
    palette_->setMinimumWidth(170);
    connect(palette_, &UnitPalette::placeRequested, this, [this](int platform) {
        newPlatform_ = platform;
        newSide_ = palette_->side();
        pick(Pick::AddUnit, "CLICK THE MAP: where the unit starts. Shift to place several, Esc to cancel");
    });
    plot_->setAcceptDrops(true);
    plot_->installEventFilter(this);
    split->addWidget(palette_);
    split->addWidget(center);
    split->addWidget(tabs_);
    split->setStretchFactor(1, 1);
    split->setSizes({230, 760, 400});
    setCentralWidget(split);
    buildUnitsPage(tabs_);
    buildSidesPage(tabs_);
    buildScenarioPage(tabs_);

    auto* bar = addToolBar("Editor");
    bar->setObjectName("EditorBar");
    bar->setMovable(false);
    bar->setToolButtonStyle(Qt::ToolButtonTextOnly);
    const auto action = [&](const QString& text, const QKeySequence& key, const QString& tip, auto slot) {
        QAction* item = bar->addAction(text);
        item->setShortcut(key);
        item->setToolTip(key.isEmpty() ? tip : tip + " (" + key.toString(QKeySequence::NativeText) + ")");
        connect(item, &QAction::triggered, this, slot);
        return item;
    };
    action("New", QKeySequence::New, "Start an empty scenario", [this] { if (mayDiscard()) openFile("new"); });
    action("Open…", QKeySequence::Open, "Open a scenario", [this] {
        if (!mayDiscard()) return;
        const auto list = scenario_files::list(dataRoot());
        QStringList names, files;
        for (const auto& s : list) {
            files << QString::fromStdString(s["file"].get<std::string>());
            names << QString::fromStdString(s["title"].get<std::string>()) + "   (" + files.last() + ")";
        }
        bool ok = false;
        const QString chosen = QInputDialog::getItem(this, "Open Scenario", "Scenario", names, std::max<int>(0, static_cast<int>(files.indexOf(file_))), false, &ok);
        if (ok && names.contains(chosen)) openFile(files[names.indexOf(chosen)]);
    });
    action("Save", QKeySequence::Save, "Save among your own scenarios", [this] { save(false); });
    action("Save As…", QKeySequence::SaveAs, "Save under another name", [this] { save(true); });
    bar->addSeparator();
    undo_ = action("Undo", QKeySequence::Undo, "Undo the last change", [this] { if (document_->undo()) { refreshAll(); changed(); } });
    redo_ = action("Redo", QKeySequence::Redo, "Redo", [this] { if (document_->redo()) { refreshAll(); changed(); } });
    bar->addSeparator();
    action("Add Unit…", QKeySequence("Ctrl+U"), "Choose a unit, then click where it starts", [this] { chooseNewUnit(false); });
    if (plot_->seaUse()) action("Add Shipping…", QKeySequence("Ctrl+Shift+U"), "Put merchants on the shipping lanes and fishing boats beside them, in the part of the map you see", [this] { addShipping(); });
    if (plot_->airUse()) action("Add Air Traffic…", QKeySequence("Ctrl+Shift+A"), "Put airliners on the airways over the part of the map you see", [this] { addAirTraffic(); });
    copy_ = action("Copy Unit", QKeySequence("Ctrl+K"), "Copy the selected unit, then click where the copy starts", [this] {
        if (selected_) pick(Pick::CopyUnit, "CLICK THE MAP: where the copy starts. Esc to cancel");
    });
    formationAction_ = action("Formation…", QKeySequence("F4"), "Give other units places around the selected one", [this] { openFormation(); });
    delete_ = action("Delete Unit", {}, "Delete the selected unit (Delete, with the map in use)", [this] { removeUnit(); });
    bar->addSeparator();
    play_ = action("Play", QKeySequence("F5"), "Save the scenario and start it on the server", [this] { play(); });

    // Only on the map, so that the key keeps its meaning in a text field.
    auto* deleteKey = new QAction(plot_);
    deleteKey->setShortcuts({QKeySequence(Qt::Key_Delete), QKeySequence(Qt::Key_Backspace)});
    deleteKey->setShortcutContext(Qt::WidgetShortcut);
    plot_->addAction(deleteKey);
    connect(deleteKey, &QAction::triggered, this, [this] { removeUnit(); });
    auto* cancel = new QAction(this);
    cancel->setShortcut(QKeySequence("Esc"));
    addAction(cancel);
    connect(cancel, &QAction::triggered, this, [this] { if (!plot_->cancelDrag()) plot_->setTool(MapTool::Select); });
    auto* all = new QAction(plot_);
    all->setShortcuts({QKeySequence("A"), QKeySequence("Home")});
    all->setShortcutContext(Qt::WidgetShortcut);
    plot_->addAction(all);
    connect(all, &QAction::triggered, this, [this] { plot_->showAllUnits(); });

    prompt_ = new QLabel(this);
    prompt_->setStyleSheet("font-weight: bold;");
    statusBar()->addPermanentWidget(prompt_);
    statusBar()->showMessage("Click a unit to select it, drag it to move it, right-click for more");

    connect(plot_, &TacticalPlotWidget::contactSelected, this, [this](uint64_t id) { select(static_cast<uint32_t>(id)); });
    connect(plot_, &TacticalPlotWidget::contactActivated, this, [this](uint64_t) { tabs_->setCurrentIndex(0); name_->setFocus(); name_->selectAll(); }, Qt::QueuedConnection);
    connect(plot_, &TacticalPlotWidget::coursePlotted, this, [this](double x, double y) {
        document_->pause();
        edit("", [&] { if (auto* unit = document_->unit(selected_)) document_->set_place(*unit, {x, y}); });
        refreshUnit();
    });
    connect(plot_, &TacticalPlotWidget::pointPicked, this, &ScenarioEditor::picked);
    connect(plot_, &TacticalPlotWidget::routePlotted, this, &ScenarioEditor::storeRoute);
    connect(plot_, &TacticalPlotWidget::waypointActivated, this, [this](int index) {
        if (const auto unit = selectedTrack())
            route_editor::askOrders(this, *unit, static_cast<size_t>(index), [this](const RoutePacket& route) { storeRoute(route); });
    }, Qt::QueuedConnection);
    connect(plot_, &TacticalPlotWidget::waypointMenuRequested, this, [this](int index, const QPoint& at) {
        if (const auto unit = selectedTrack())
            route_editor::showMenu(this, *unit, static_cast<size_t>(index), at, true, [this](const RoutePacket& route) { storeRoute(route); },
                [this](const RoutePacket& kept) { plot_->startRoute(kept); plot_->setFocus(); });
    });
    connect(plot_, &TacticalPlotWidget::contextMenuRequested, this, &ScenarioEditor::showMapMenu);
    connect(plot_, &TacticalPlotWidget::toolChanged, this, [this](MapTool tool) { if (tool == MapTool::Select) prompt_->clear(); });
    connect(checks_, &QListWidget::itemClicked, this, [this](QListWidgetItem* item) {
        if (const uint32_t id = item->data(Qt::UserRole).toUInt()) { select(id); plot_->ensureTrackVisible(id); tabs_->setCurrentIndex(0); }
    });
    connect(&DoctrineStore::instance(), &DoctrineStore::changed, this, [this] { document_->doctrines = DoctrineStore::instance().catalog(); });
    connect(&DoctrineStore::instance(), &DoctrineStore::replaced, this, [this](const DoctrineStyle& before, const DoctrineStyle& after) {
        for (const char* id : ScenarioDocument::SIDES) {
            guarded([&] {
                Strategy orders = document_->strategy(id);
                if (!(orders.style == before)) return;
                orders.style = after;
                if (game_strategy::problem(orders).empty()) edit("doctrine changed", [&] { document_->set_strategy(id, orders); });
            });
            guarded([&] {
                for (Mission m : document_->missions(id)) {
                    if (!(m.orders.style == before)) continue;
                    m.orders.style = after;
                    if (game_strategy::problem(m.orders).empty()) edit("doctrine changed", [&] { document_->set_mission(id, m.name, m); });
                }
            });
        }
        refreshSide();
    });
    // After the change is complete: the window may be in the middle of sending several.
    formationTimer_.setSingleShot(true);
    formationTimer_.setInterval(0);
    connect(&formationTimer_, &QTimer::timeout, this, [this] { refreshFormation(); });
    checkTimer_.setSingleShot(true);
    checkTimer_.setInterval(350);
    connect(&checkTimer_, &QTimer::timeout, this, &ScenarioEditor::runChecks);
    refreshAll();
    runChecks();
}

ScenarioEditor::~ScenarioEditor() = default;

void ScenarioEditor::setMapScheme(MapColorScheme scheme) {
    plot_->setMapColorScheme(scheme);
    plot_->setCadrgLand(scheme == MapColorScheme::CmoChart);
}

void ScenarioEditor::setCanPlay(bool on) {
    canPlay_ = on;
    play_->setEnabled(on && valid_);
    play_->setToolTip(on ? "Save the scenario and start it on the server (F5)" : "Only a player on the server's own computer can start a scenario");
}

// A file edited by hand may hold anything. Say so instead of stopping the program.
void ScenarioEditor::guarded(const std::function<void()>& action) {
    try { action(); }
    catch (const std::exception& problem) {
        QMessageBox::warning(this, "Scenario Editor", QString("That did not work.\n\n%1").arg(QString::fromUtf8(problem.what())));
    }
}

template<class Change>
void ScenarioEditor::edit(const std::string& what, Change change) {
    if (filling_) return;
    guarded([&] {
        document_->begin(what);
        change();
        changed();
    });
}

void ScenarioEditor::changed() {
    dirty_ = true;
    refreshPicture();
    refreshUnits();
    undo_->setEnabled(document_->can_undo());
    redo_->setEnabled(document_->can_redo());
    setWindowModified(true);
    checkTimer_.start();
}

void ScenarioEditor::openFile(const QString& file) {
    if (dirty_ && isVisible() && !mayDiscard()) return;
    if (formation_) formation_->close();
    try {
        if (file == "new") {
            *document_ = ScenarioDocument::blank(DoctrineStore::instance().catalog());
            file_.clear();
        } else {
            const auto path = scenario_files::find(dataRoot(), file.toStdString());
            if (!path) throw std::runtime_error("there is no scenario " + file.toStdString() + " on this computer");
            *document_ = ScenarioDocument::open(*path, DoctrineStore::instance().catalog());
            file_ = file;
        }
        selected_ = 0;
        refreshAll();
    } catch (const std::exception& problem) {
        *document_ = ScenarioDocument::blank(DoctrineStore::instance().catalog());
        file_.clear();
        selected_ = 0;
        refreshAll();
        QMessageBox::warning(this, "Scenario Editor", QString("%1 cannot be edited here.\n\n%2").arg(file, QString::fromUtf8(problem.what())));
    }
    dirty_ = false;
    setWindowModified(false);
    plot_->showAllUnits(8.0);
    runChecks();
}

void ScenarioEditor::buildUnitsPage(QTabWidget* tabs) {
    auto* page = new QWidget(tabs);
    auto* layout = new QVBoxLayout(page);
    units_ = new QTableWidget(0, 3, page);
    units_->setHorizontalHeaderLabels({"Unit", "Side", "Type"});
    units_->verticalHeader()->setVisible(false);
    units_->setSelectionBehavior(QAbstractItemView::SelectRows);
    units_->setSelectionMode(QAbstractItemView::SingleSelection);
    units_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    units_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    units_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    units_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    layout->addWidget(units_, 1);
    connect(units_, &QTableWidget::itemSelectionChanged, this, [this] {
        if (filling_ || units_->selectedItems().isEmpty()) return;
        const uint32_t id = units_->item(units_->currentRow(), 0)->data(Qt::UserRole).toUInt();
        select(id);
        plot_->ensureTrackVisible(id);
    });

    unitForm_ = new QWidget(page);
    auto* form = new QFormLayout(unitForm_);
    form->setContentsMargins(0, 0, 0, 0);
    name_ = new QLineEdit(unitForm_);
    name_->setMaxLength(31);
    unitNames_ = new QComboBox(unitForm_);
    unitNames_->setToolTip("Choose an optional unit name for this country and type.");
    unitNames_->hide();
    unitSide_ = choices(unitForm_, {{"BLUE", "BLUE"}, {"RED", "RED"}, {"NEUTRAL", "NEUTRAL"}});
    platform_ = new QComboBox(unitForm_);
    platform_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    platform_->setMinimumContentsLength(24);
    readPlatforms();
    nationality_ = new QLineEdit(unitForm_);
    nationality_->setMaxLength(23);
    nationality_->setPlaceholderText("Neutral ships get a random one");
    unitGroup_ = new QSpinBox(unitForm_);
    unitGroup_->setRange(0, MAX_GROUPS);
    unitGroup_->setSpecialValueText("None");
    unitGroup_->setToolTip("Units of a side with the same number are ordered together.");
    groupName_ = new QLineEdit(unitForm_);
    groupName_->setMaxLength(23);
    groupName_->setPlaceholderText("Name; without one the game gives it one");
    from_ = new QLineEdit(unitForm_);
    to_ = new QLineEdit(unitForm_);
    for (auto* place : {from_, to_}) {
        place->setMaxLength(23);
        place->setToolTip("A merchant's voyage. Others learn it once they have identified the ship");
    }
    from_->setPlaceholderText("From");
    to_->setPlaceholderText("To");
    auto* voyageRow = new QHBoxLayout;
    voyageRow->addWidget(from_);
    voyageRow->addWidget(to_);
    course_ = spin(unitForm_, 0.0, 359.9, 1, " °");
    course_->setWrapping(true);
    speed_ = spin(unitForm_, 0.0, 200.0, 0, " kt");
    elevation_ = spin(unitForm_, 0.0, 20000.0, 0, " m");
    elevation_->setSingleStep(10);
    elevationName_ = new QLabel(unitForm_);
    engines_ = choices(unitForm_, {{"Ready", "ready"}, {"Cold iron: shut down in port", "cold_iron"}, {"In-port steaming: one boiler lit", "inport_steaming"}});
    enginesName_ = new QLabel("Engines", unitForm_);
    loadout_ = new QComboBox(unitForm_);
    loadoutName_ = new QLabel("Payload", unitForm_);
    base_ = new QComboBox(unitForm_);
    base_->setToolTip("The ship or base it returns to, and starts from when it is not in the air");
    baseName_ = new QLabel("Based on", unitForm_);
    airStart_ = choices(unitForm_, {{"In the air", ""}, {"Parked", "parked"}, {"Armed", "armed"}, {"Ready to launch", "ready"}});
    startName_ = new QLabel("Starts", unitForm_);
    fuel_ = new QSpinBox(unitForm_);
    fuel_->setRange(1, 100);
    fuel_->setSuffix(" %");
    fuelName_ = new QLabel("Fuel", unitForm_);
    tanks_ = new QSpinBox(unitForm_);
    tanksName_ = new QLabel("Drop tanks", unitForm_);
    const std::initializer_list<std::pair<const char*, const char*>> emcon{{"Active", "active"}, {"Passive", "passive"}, {"Intermittent", "intermittent"}};
    radar_ = choices(unitForm_, emcon);
    sonar_ = choices(unitForm_, emcon);
    for (auto* box : {radar_, sonar_}) {
        box->insertItem(0, "Follow", QString());
        box->setCurrentIndex(0);
        box->setToolTip("Follow: as its mission or side says. Anything else is the unit's own.");
    }
    unitMission_ = new QComboBox(unitForm_);
    unitMission_->setToolTip("Missions are made on the Sides page");
    place_ = new QLabel(unitForm_);
    routeText_ = new QLabel(unitForm_);
    auto* routeRow = new QHBoxLayout;
    auto* addPoint = new QPushButton("Draw", unitForm_);
    clearRoute_ = new QPushButton("Clear", unitForm_);
    routeRow->addWidget(routeText_, 1);
    routeRow->addWidget(addPoint);
    routeRow->addWidget(clearRoute_);
    formationName_ = new QLabel("Formation", unitForm_);
    formationRow_ = new QWidget(unitForm_);
    auto* formationLayout = new QHBoxLayout(formationRow_);
    formationLayout->setContentsMargins(0, 0, 0, 0);
    formationText_ = new QLabel(formationRow_);
    formationText_->setWordWrap(true);
    auto* editFormation = new QPushButton("Edit…", formationRow_);
    clearFormation_ = new QPushButton("Clear", formationRow_);
    clearFormation_->setToolTip("The unit follows nobody and keeps its course");
    formationLayout->addWidget(formationText_, 1);
    formationLayout->addWidget(editFormation);
    formationLayout->addWidget(clearFormation_);
    connect(editFormation, &QPushButton::clicked, this, [this] { openFormation(); });
    connect(clearFormation_, &QPushButton::clicked, this, [this] {
        document_->pause();
        edit("", [&] { if (auto* unit = document_->unit(selected_)) unit->erase("follow"); });
        refreshUnit();
    });
    unitRules_ = new QPushButton(unitForm_);
    auto* nameRow = new QHBoxLayout;
    nameRow->addWidget(name_, 1);
    nameRow->addWidget(unitNames_);
    form->addRow("Name", nameRow);
    form->addRow("Side", unitSide_);
    form->addRow("Class", platform_);
    form->addRow("Nationality", nationality_);
    form->addRow("Voyage", voyageRow);
    form->addRow("Position", place_);
    form->addRow("Course", course_);
    form->addRow("Speed", speed_);
    form->addRow(enginesName_, engines_);
    form->addRow(loadoutName_, loadout_);
    form->addRow(baseName_, base_);
    form->addRow(startName_, airStart_);
    form->addRow(fuelName_, fuel_);
    form->addRow(tanksName_, tanks_);
    form->addRow(elevationName_, elevation_);
    form->addRow("Mission", unitMission_);
    auto* groupRow = new QHBoxLayout;
    groupRow->addWidget(unitGroup_);
    groupRow->addWidget(groupName_, 1);
    form->addRow("Group", groupRow);
    form->addRow("Radar", radar_);
    form->addRow("Sonar", sonar_);
    form->addRow("Route", routeRow);
    form->addRow(formationName_, formationRow_);
    form->addRow("Rules", unitRules_);
    layout->addWidget(unitForm_);
    tabs->addTab(page, "Units");

    const auto change = [this](const char* what, auto action) {
        edit(what + std::to_string(selected_), [&] { if (auto* unit = document_->unit(selected_)) action(*unit); });
    };
    connect(name_, &QLineEdit::textEdited, this, [this, change](const QString& text) { change("name", [&](Json& u) { u["name"] = text.toStdString(); }); });
    connect(unitNames_, qOverload<int>(&QComboBox::activated), this, [this, change](int index) {
        if (index <= 0) return;
        const auto chosen = unitNames_->itemText(index).toStdString();
        document_->pause();
        change("name", [&](Json& u) { u["name"] = chosen; });
        refreshUnit();
    });
    for (const auto& [field, key] : {std::pair{from_, "from"}, std::pair{to_, "to"}})
        connect(field, &QLineEdit::textEdited, this, [change, key](const QString& text) {
            change(key, [&](Json& u) {
                if (text.isEmpty()) { if (u.contains("voyage")) { u["voyage"].erase(key); if (u["voyage"].empty()) u.erase("voyage"); } }
                else u["voyage"][key] = text.toStdString();
            });
        });
    connect(nationality_, &QLineEdit::textEdited, this, [this, change](const QString& text) {
        change("nation", [&](Json& u) { if (text.isEmpty()) u.erase("nationality"); else u["nationality"] = text.toStdString(); });
        refreshUnitNames();
    });
    // The name belongs to the group: all its units on that side carry it.
    connect(unitGroup_, qOverload<int>(&QSpinBox::valueChanged), this, [this, change](int number) {
        const auto* unit = document_->unit(selected_);
        if (!unit || unit->value("group", 0) == number) return;
        std::string name;
        for (const auto& other : document_->units()) if (number && other.value("group", 0) == number && other.value("side", std::string{}) == unit->value("side", std::string{})) name = other.value("group_name", std::string{});
        change("group", [&](Json& u) { u.erase("group_name"); if (number) u["group"] = number; else u.erase("group"); if (!name.empty()) u["group_name"] = name; });
        refreshUnit();
    });
    connect(groupName_, &QLineEdit::textEdited, this, [this](const QString& text) {
        const auto* unit = document_->unit(selected_);
        if (!unit || !unit->value("group", 0)) return;
        const int number = unit->value("group", 0);
        const auto side = unit->value("side", std::string{});
        edit("groupname" + std::to_string(number) + side, [&] {
            for (auto& u : document_->units()) if (u.value("group", 0) == number && u.value("side", std::string{}) == side) { if (text.isEmpty()) u.erase("group_name"); else u["group_name"] = text.toStdString(); } });
    });
    connect(unitSide_, qOverload<int>(&QComboBox::activated), this, [this, change](int) {
        const auto* before = document_->unit(selected_);
        if (!before || text_of(*before, "side") == unitSide_->currentData().toString()) return;
        const QString name = selectedName();
        const auto escorts = document_->followers(selected_);
        change("side", [&](Json& u) { document_->put_in_air(u); u.erase("based_on"); u["side"] = unitSide_->currentData().toString().toStdString(); u.erase("mission"); u.erase("follow"); document_->nobody_follows(selected_); });
        refreshUnit();
        reportLostGuide(name, escorts);
    });
    connect(platform_, qOverload<int>(&QComboBox::activated), this, [this, change](int) {
        change("class", [&](Json& u) {
            const auto before = ScenarioDocument::domain(u, catalog_->platforms);
            const auto& p = catalog_->platforms.at(platform_->currentData().toInt());
            document_->put_in_air(u);
            for (const char* key : {"based_on", "fuel_pct", "drop_tanks"}) u.erase(key);
            if (p.domain == PlatformDomain::Land) for (const char* key : {"route", "route_repeat", "follow", "navigation"}) u.erase(key);
            if (p.domain == PlatformDomain::Land) document_->nobody_follows(selected_);
            u["ship_id"] = p.id;
            for (const char* key : {"game_horizon_category", "battery_pct", "snorkeling", "engine_readiness", "controller_id", "loadout"}) u.erase(key); // They belong to the old class.
            // Settings for single sensors belong to the old class.
            if (u.contains("emcon") && u["emcon"].is_object()) { u["emcon"].erase("radars"); u["emcon"].erase("sonars"); }
            if (p.domain != before)
                ScenarioDocument::set_elevation(u, p.domain, p.domain == PlatformDomain::Air ? 300.0 : p.domain == PlatformDomain::Subsurface ? -60.0 : 0.0);
            if (ScenarioDocument::speed(u) > p.max_speed_kts) ScenarioDocument::set_speed(u, p.max_speed_kts);
        });
        refreshUnit();
    });
    connect(course_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [change](double v) { change("course", [&](Json& u) { ScenarioDocument::set_course(u, v); }); });
    connect(speed_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [change](double v) { change("speed", [&](Json& u) { ScenarioDocument::set_speed(u, v); if (v > 0.0) u.erase("engine_readiness"); }); });
    connect(speed_, &QDoubleSpinBox::editingFinished, this, [this] { refreshUnit(); });
    connect(loadout_, qOverload<int>(&QComboBox::activated), this, [this, change](int) {
        change("loadout", [&](Json& u) {
            const auto id = loadout_->currentData().toString().toStdString();
            if (id == "default") u.erase("loadout"); else u["loadout"] = id;
        });
    });
    connect(base_, qOverload<int>(&QComboBox::activated), this, [this, change](int) {
        change("base", [&](Json& u) {
            const uint32_t host = base_->currentData().toUInt();
            if (!host) { document_->put_in_air(u); u.erase("based_on"); }
            else u["based_on"] = host;
        });
        refreshUnit();
    });
    connect(airStart_, qOverload<int>(&QComboBox::activated), this, [this, change](int) {
        change("start", [&](Json& u) {
            const auto status = airStart_->currentData().toString().toStdString();
            if (status.empty()) document_->put_in_air(u);
            else if (const uint32_t host = u.value("based_on", 0u)) document_->put_on_deck(u, host, status);
        });
        refreshUnit();
    });
    connect(fuel_, qOverload<int>(&QSpinBox::valueChanged), this, [change](int v) { change("fuel", [&](Json& u) { if (v == 100) u.erase("fuel_pct"); else u["fuel_pct"] = v; }); });
    connect(tanks_, qOverload<int>(&QSpinBox::valueChanged), this, [change](int v) { change("tanks", [&](Json& u) { if (v == 0) u.erase("drop_tanks"); else u["drop_tanks"] = v; }); });
    connect(engines_, qOverload<int>(&QComboBox::activated), this, [this, change](int) {
        change("engines", [&](Json& u) {
            const auto state = engines_->currentData().toString().toStdString();
            if (state == "ready") { u.erase("engine_readiness"); return; }
            u["engine_readiness"] = state;
            ScenarioDocument::set_speed(u, 0.0);
            ScenarioDocument::set_elevation(u, ScenarioDocument::domain(u, catalog_->platforms), 0.0);
        });
        refreshUnit();
    });
    connect(elevation_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this, change](double v) {
        change("height", [&](Json& u) {
            const auto domain = ScenarioDocument::domain(u, catalog_->platforms);
            ScenarioDocument::set_elevation(u, domain, domain == PlatformDomain::Subsurface ? -v : v);
        });
    });
    for (auto [box, field] : {std::pair{radar_, DoctrineField::Radar}, std::pair{sonar_, DoctrineField::Sonar}})
        connect(box, qOverload<int>(&QComboBox::activated), this, [this, change, box = box, field = field](int) {
            change("", [&](Json& u) {
                if (box->currentIndex() == 0) document_->clear_rule(u, field);
                else document_->set_rule(u, field, static_cast<uint8_t>(box->currentIndex() - 1)); // In the order of EmconMode.
            });
            refreshUnit();
        });
    connect(unitMission_, qOverload<int>(&QComboBox::activated), this, [this, change](int index) {
        change("", [&](Json& u) { if (index <= 0) u.erase("mission"); else u["mission"] = unitMission_->currentData().toString().toStdString(); });
        refreshUnit();
    });
    connect(addPoint, &QPushButton::clicked, this, [this] { drawRoute(); });
    connect(clearRoute_, &QPushButton::clicked, this, [this, change] { change("", [](Json& u) { u.erase("route"); u.erase("route_repeat"); }); refreshUnit(); });
    connect(unitRules_, &QPushButton::clicked, this, [this] { editUnitRules(); });
}

void ScenarioEditor::buildSidesPage(QTabWidget* tabs) {
    auto* page = new QWidget;
    auto* layout = new QVBoxLayout(page);
    auto* form = new QFormLayout;
    side_ = choices(page, {{"BLUE", "BLUE"}, {"RED", "RED"}, {"NEUTRAL", "NEUTRAL"}});
    form->addRow("Side", side_);
    style_ = new QComboBox(page);
    style_->setToolTip("How this side plays, where the rules of engagement below say nothing. The player can choose another at the start");
    form->addRow("Play style", style_);
    connect(style_, qOverload<int>(&QComboBox::activated), this, [this](int) {
        edit("", [&] {
            auto& entry = document_->side(side_->currentText().toStdString());
            if (style_->currentIndex() <= 0) entry.erase("play_style"); else entry["play_style"] = style_->currentData().toString().toStdString();
        });
    });
    for (int i : {0, 1}) {
        regardName_[i] = new QLabel(page);
        regard_[i] = choices(page, {{"Unknown", ""}, {"Hostile", "hostile"}, {"Neutral", "neutral"}, {"Friendly", "friendly"}});
        regard_[i]->setToolTip("The label a ship of that side gets once this side has identified it");
        form->addRow(regardName_[i], regard_[i]);
        connect(regard_[i], qOverload<int>(&QComboBox::activated), this, [this, i](int) {
            edit("", [&] {
                auto& views = document_->relations(side_->currentText().toStdString());
                const std::string other = regardName_[i]->property("side").toString().toStdString();
                if (regard_[i]->currentData().toString().isEmpty()) views.erase(other);
                else views[other] = regard_[i]->currentData().toString().toStdString();
            });
        });
    }
    layout->addLayout(form);
    layout->addWidget(new QLabel("<b>Briefing</b> (only this side reads it)", page));
    briefing_ = new QPlainTextEdit(page);
    briefing_->setMinimumHeight(110);
    briefing_->setTabChangesFocus(true);
    layout->addWidget(briefing_);
    layout->addWidget(new QLabel("<b>Minefields</b> that are there at the start", page));
    layout->addWidget(buildMinefields(page));
    layout->addWidget(new QLabel("<b>Missions</b>: what the computer does with this side", page));
    auto* missionRow = new QHBoxLayout;
    mission_ = new QComboBox(page);
    mission_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    mission_->setMinimumContentsLength(16);
    auto* addMission = new QPushButton("New", page);
    deleteMission_ = new QPushButton("Delete", page);
    missionRow->addWidget(mission_, 1);
    missionRow->addWidget(addMission);
    missionRow->addWidget(deleteMission_);
    layout->addLayout(missionRow);
    auto* missionForm = new QFormLayout;
    missionName_ = new QLineEdit(page);
    missionName_->setMaxLength(30);
    missionNameLabel_ = new QLabel("Name", page);
    missionUnits_ = new QLabel(page);
    missionUnits_->setWordWrap(true);
    missionForm->addRow(missionNameLabel_, missionName_);
    missionForm->addRow(missionUnits_);
    layout->addLayout(missionForm);
    strategy_ = new StrategyPanel(page);
    layout->addWidget(strategy_);
    layout->addWidget(new QLabel("<b>Rules of engagement</b>: when it may fire, and what it transmits", page));
    ruleScope_ = new QComboBox(page);
    ruleScope_->addItems({"Whole side", "This mission"});
    layout->addWidget(ruleScope_);
    rules_ = new RulesPanel(page);
    layout->addWidget(rules_);
    layout->addStretch(1);
    auto* scroll = new QScrollArea(tabs);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidget(page);
    tabs->addTab(scroll, "Sides");

    connect(side_, qOverload<int>(&QComboBox::activated), this, [this](int) { chosenMission_.clear(); refreshSide(); });
    connect(ruleScope_, qOverload<int>(&QComboBox::activated), this, [this](int) { refreshSide(); });
    connect(mission_, qOverload<int>(&QComboBox::activated), this, [this](int) { chosenMission_ = mission_->currentData().toString().toStdString(); refreshSide(); });
    connect(addMission, &QPushButton::clicked, this, [this] {
        const std::string id = side_->currentText().toStdString();
        edit("", [&] {
            Mission fresh;
            std::string name = "Mission " + std::to_string(document_->missions(id).size() + 1), problem;
            try { // GR-111.
                const auto all = naming::load(dataRoot(), problem);
                std::vector<std::string> used, countries;
                for (const auto& m : document_->missions(id)) used.emplace_back(m.name);
                for (const auto& u : document_->units()) if (u.value("side", std::string{}) == id) {
                    const auto p = catalog_->platforms.find(u.value("ship_id", 0));
                    countries.push_back(u.contains("nationality") ? u.value("nationality", std::string{}) : p != catalog_->platforms.end() ? p->second.country : std::string{});
                }
                name = naming::suggest_mission(all, naming::tradition_of(all, countries, id == "BLUE" ? Side::Blue : id == "RED" ? Side::Red : Side::Neutral), used, QRandomGenerator::global()->generate64());
            } catch (const std::exception&) {} // Then by number.
            game_strategy::set_text(fresh.name, name);
            chosenMission_ = document_->set_mission(id, "", fresh);
        });
        refreshSide();
        missionName_->setFocus();
        missionName_->selectAll();
    });
    connect(deleteMission_, &QPushButton::clicked, this, [this] {
        const std::string id = side_->currentText().toStdString();
        edit("", [&] { document_->remove_mission(id, chosenMission_); });
        chosenMission_.clear();
        refreshSide();
        refreshUnit();
        statusBar()->showMessage("Mission deleted. Undo brings it back.", 4000);
    });
    // The name takes effect when it is finished: units refer to it.
    connect(missionName_, &QLineEdit::editingFinished, this, [this] {
        const std::string id = side_->currentText().toStdString(), name = missionName_->text().trimmed().toStdString();
        if (filling_ || chosenMission_.empty() || name == chosenMission_) return;
        if (name.empty()) { refreshSide(); return; }
        edit("", [&] {
            for (auto m : document_->missions(id)) if (chosenMission_ == m.name) { game_strategy::set_text(m.name, name); chosenMission_ = document_->set_mission(id, chosenMission_, m); break; }
        });
        refreshSide();
        refreshUnit();
    });
    connect(briefing_, &QPlainTextEdit::textChanged, this, [this] {
        const std::string id = side_->currentText().toStdString(), text = briefing_->toPlainText().toStdString();
        edit("briefing" + id, [&] { if (text.empty()) document_->side(id).erase("briefing"); else document_->side(id)["briefing"] = text; });
    });
    connect(strategy_, &StrategyPanel::edited, this, [this] {
        const std::string id = side_->currentText().toStdString();
        edit("strategy" + id + chosenMission_, [&] { setOrders(id, strategy_->strategy()); });
        refreshSide();
    });
    connect(strategy_, &StrategyPanel::pickRequested, this, [this](int which) {
        areaPoint_ = which;
        pick(Pick::AreaPoint, "CLICK THE MAP: " + StrategyPanel::pointName(strategy_->strategy().style.shape, which).toLower() + ". Esc to cancel");
    });
    connect(rules_, &RulesPanel::edited, this, [this](uint32_t set, uint32_t reset) {
        const std::string id = side_->currentText().toStdString();
        const Doctrine wanted = rules_->values();
        edit("", [&] {
            if (ruleScope_->currentIndex() == 1) {
                Strategy orders = strategy_->strategy();
                for (size_t i = 0; i < DOCTRINE_FIELDS; ++i) if ((set >> i) & 1u) orders.rules.value[i] = wanted.value[i];
                orders.rules_set = (orders.rules_set | set) & ~reset;
                game_doctrine::tidy_rules(orders);
                setOrders(id, orders);
                return;
            }
            for (size_t i = 0; i < DOCTRINE_FIELDS; ++i)
                if ((set >> i) & 1u) document_->set_rule(document_->side(id), static_cast<DoctrineField>(i), wanted.value[i]);
        });
        refreshSide();
    });
}

// ---- Minefields (GR-113, GR-127, GR-129) ----

QWidget* ScenarioEditor::buildMinefields(QWidget* page) {
    // The kinds of mines in the database.
    std::error_code error;
    for (const auto& entry : std::filesystem::directory_iterator(dataRoot() / "database" / "weapons", error)) {
        if (entry.path().extension() != ".json") continue;
        try {
            std::ifstream input(entry.path());
            const auto record = nlohmann::json::parse(input);
            if (record.value("category", std::string{}) != "mine") continue;
            const auto type = mine_settings::read_type(record);
            mineKinds_.push_back({type.id, QString::fromStdString(type.name), type.contact() ? 50.0 : 75.0, type.torpedo() ? 10000.0 : 2000.0, type.moored});
        } catch (const std::exception&) {} // The checks of the database report it.
    }
    std::sort(mineKinds_.begin(), mineKinds_.end(), [](const auto& a, const auto& b) { return a.name < b.name; });

    auto* box = new QWidget(page);
    auto* layout = new QVBoxLayout(box);
    layout->setContentsMargins(0, 0, 0, 0);
    auto* row = new QHBoxLayout;
    field_ = new QComboBox(box);
    field_->setObjectName("minefield");
    auto* add = new QPushButton("New", box);
    add->setToolTip("Click both ends of the field on the map");
    deleteField_ = new QPushButton("Delete", box);
    row->addWidget(field_, 1); row->addWidget(add); row->addWidget(deleteField_);
    layout->addLayout(row);
    fieldForm_ = new QWidget(box);
    auto* form = new QFormLayout(fieldForm_);
    form->setContentsMargins(0, 0, 0, 0);
    mineKind_ = new QComboBox(fieldForm_);
    for (const auto& kind : mineKinds_) mineKind_->addItem(kind.name, kind.id);
    const auto number = [&](int low, int high, const QString& suffix) { auto* spin = new QSpinBox(fieldForm_); spin->setRange(low, high); spin->setSuffix(suffix); spin->setKeyboardTracking(false); return spin; };
    fieldLines_ = number(1, 20, ""); fieldSpacing_ = number(50, 2000, " yd"); fieldGap_ = number(200, 5000, " yd"); fieldDepth_ = number(0, 1000, " m");
    fieldLines_->setObjectName("minefieldLines");
    fieldDepth_->setToolTip("How deep moored mines hang. More than 25 m is for submarines, unless the mine has an antenna");
    fieldControlled_ = new QCheckBox("Switched on and off from the shore", fieldForm_);
    fieldOn_ = new QCheckBox("On at the start", fieldForm_);
    fieldStation_ = new QComboBox(fieldForm_);
    fieldStation_->setToolTip("If this unit is destroyed, the field is dead");
    moveField_ = new QPushButton("Move: Click Both Ends", fieldForm_);
    fieldText_ = new QLabel(fieldForm_);
    fieldText_->setWordWrap(true);
    form->addRow("Mines", mineKind_); form->addRow("Lines", fieldLines_); form->addRow("Between mines", fieldSpacing_); form->addRow("Between lines", fieldGap_); form->addRow("Hang at", fieldDepth_);
    form->addRow(fieldControlled_); form->addRow("By", fieldStation_); form->addRow(fieldOn_); form->addRow(moveField_); form->addRow(fieldText_);
    layout->addWidget(fieldForm_);

    connect(add, &QPushButton::clicked, this, [this] { placeField(true); });
    connect(moveField_, &QPushButton::clicked, this, [this] { placeField(false); });
    connect(field_, qOverload<int>(&QComboBox::activated), this, [this](int) { refreshMinefields(); });
    connect(deleteField_, &QPushButton::clicked, this, [this] {
        const int index = field_->currentIndex();
        edit("", [&] {
            auto& side = document_->side(side_->currentText().toStdString());
            if (!side.contains("minefields") || index < 0 || index >= static_cast<int>(side["minefields"].size())) return;
            side["minefields"].erase(static_cast<size_t>(index));
            if (side["minefields"].empty()) side.erase("minefields");
        });
        refreshMinefields();
        statusBar()->showMessage("Minefield deleted. Undo brings it back.", 4000);
    });
    connect(mineKind_, qOverload<int>(&QComboBox::activated), this, [this](int index) {
        const auto& kind = mineKinds_[static_cast<size_t>(index)];
        editField("", [&](Json& f) {
            f["weapon_id"] = kind.id;
            f["spacing_yd"] = std::clamp(number_of(f, "spacing_yd", 100.0), kind.least, kind.most);
            if (!kind.moored) f.erase("case_depth_m");
        });
    });
    connect(fieldLines_, qOverload<int>(&QSpinBox::valueChanged), this, [this](int v) { editField("lines", [v](Json& f) { f["lines"] = v; }); });
    connect(fieldSpacing_, qOverload<int>(&QSpinBox::valueChanged), this, [this](int v) { editField("spacing", [v](Json& f) { f["spacing_yd"] = v; }); });
    connect(fieldGap_, qOverload<int>(&QSpinBox::valueChanged), this, [this](int v) { editField("gap", [v](Json& f) { f["line_gap_yd"] = v; }); });
    connect(fieldDepth_, qOverload<int>(&QSpinBox::valueChanged), this, [this](int v) { editField("depth", [v](Json& f) { f["case_depth_m"] = v; }); });
    connect(fieldControlled_, &QCheckBox::clicked, this, [this](bool on) { editField("", [on](Json& f) { if (on) f["controlled"] = true; else for (const char* key : {"controlled", "controlled_from", "switched_on"}) f.erase(key); }); });
    connect(fieldOn_, &QCheckBox::clicked, this, [this](bool on) { editField("", [on](Json& f) { if (on) f.erase("switched_on"); else f["switched_on"] = false; }); });
    connect(fieldStation_, qOverload<int>(&QComboBox::activated), this, [this](int) {
        const uint id = fieldStation_->currentData().toUInt();
        editField("", [id](Json& f) { if (id) f["controlled_from"] = id; else f.erase("controlled_from"); });
    });
    return box;
}

void ScenarioEditor::editField(const char* key, const std::function<void(Json&)>& change) {
    const int index = field_->currentIndex();
    const std::string id = side_->currentText().toStdString();
    edit(*key ? "field" + id + std::to_string(index) + key : std::string{}, [&] {
        auto& side = document_->side(id);
        if (side.contains("minefields") && index >= 0 && index < static_cast<int>(side["minefields"].size())) change(side["minefields"][static_cast<size_t>(index)]);
    });
    refreshMinefields();
}

void ScenarioEditor::placeField(bool fresh) {
    if (fresh && mineKinds_.empty()) return;
    freshField_ = fresh;
    pick(Pick::FieldFrom, "CLICK THE MAP: where the lines of mines begin. Esc to cancel");
}

void ScenarioEditor::storeField(double lon, double lat) {
    const auto place = [](double x, double y) { Json at = Json::object(); scenario_places::write(at, geo::Place{x, y}); return at; };
    const Json from = place(fieldLon_, fieldLat_), to = place(lon, lat);
    if (geo::distance(geo::Place{fieldLon_, fieldLat_}, geo::Place{lon, lat}) > 100.0) { statusBar()->showMessage("A minefield is at most 100 nm long.", 4000); return; }
    int chosen = field_->currentIndex();
    edit("", [&] {
        auto& side = document_->side(side_->currentText().toStdString());
        if (!freshField_) {
            if (!side.contains("minefields") || chosen < 0 || chosen >= static_cast<int>(side["minefields"].size())) return;
            auto& f = side["minefields"][static_cast<size_t>(chosen)];
            f["from"] = from; f["to"] = to;
            return;
        }
        if (!side.contains("minefields")) side["minefields"] = Json::array();
        const auto& kind = mineKinds_[static_cast<size_t>(std::max(0, mineKind_->currentIndex()))];
        side["minefields"].push_back({{"weapon_id", kind.id}, {"from", from}, {"to", to}, {"lines", 2}, {"spacing_yd", std::max(100.0, kind.least)}});
        chosen = static_cast<int>(side["minefields"].size()) - 1;
    });
    refreshMinefields();
    field_->setCurrentIndex(chosen);
    refreshMinefields();
}

std::map<int, QString> ScenarioEditor::mineNames() const {
    std::map<int, QString> names;
    for (const auto& kind : mineKinds_) names[kind.id] = kind.name;
    return names;
}

void ScenarioEditor::refreshMinefields() {
    const bool before = std::exchange(filling_, true);
    const std::string id = side_->currentText().toStdString();
    const auto& side = document_->side(id);
    const Json fields = side.contains("minefields") && side["minefields"].is_array() ? side["minefields"] : Json::array();
    const int chosen = std::clamp(field_->currentIndex(), 0, std::max(0, static_cast<int>(fields.size()) - 1));
    const auto names = mineNames();
    field_->clear();
    for (const auto& f : fields) {
        const auto name = names.find(static_cast<int>(number_of(f, "weapon_id", 0)));
        field_->addItem(QString("%1: %2").arg(field_->count() + 1).arg(name == names.end() ? QString("unknown mine") : name->second));
    }
    const bool any = !fields.empty();
    fieldForm_->setVisible(any);
    deleteField_->setEnabled(any);
    if (any) {
        field_->setCurrentIndex(chosen);
        const auto& f = fields[static_cast<size_t>(chosen)];
        mineKind_->setCurrentIndex(mineKind_->findData(static_cast<int>(number_of(f, "weapon_id", 0))));
        const MineKind* kind = mineKind_->currentIndex() < 0 ? nullptr : &mineKinds_[static_cast<size_t>(mineKind_->currentIndex())];
        fieldSpacing_->setRange(kind ? static_cast<int>(kind->least) : 50, kind ? static_cast<int>(kind->most) : 10000);
        fieldLines_->setValue(static_cast<int>(number_of(f, "lines", 1)));
        fieldSpacing_->setValue(static_cast<int>(number_of(f, "spacing_yd", 100)));
        fieldGap_->setValue(static_cast<int>(number_of(f, "line_gap_yd", 300)));
        fieldDepth_->setEnabled(!kind || kind->moored);
        fieldDepth_->setValue(static_cast<int>(number_of(f, "case_depth_m", 5)));
        const bool controlled = (f.contains("controlled") && f["controlled"] == true) || f.contains("controlled_from");
        fieldControlled_->setChecked(controlled);
        fieldStation_->setEnabled(controlled); fieldOn_->setEnabled(controlled);
        fieldOn_->setChecked(!(f.contains("switched_on") && f["switched_on"] == false));
        fieldStation_->clear();
        fieldStation_->addItem("Nobody in particular", 0u);
        for (const auto& u : document_->units())
            if (text_of(u, "side").toStdString() == id && ScenarioDocument::domain(u, catalog_->platforms) == PlatformDomain::Land) fieldStation_->addItem(text_of(u, "name"), u.value("unit_id", 0u));
        const uint station = static_cast<uint>(number_of(f, "controlled_from", 0));
        if (station && fieldStation_->findData(station) < 0) fieldStation_->addItem(QString("Unit %1").arg(station), station);
        fieldStation_->setCurrentIndex(std::max(0, fieldStation_->findData(station)));
        QString text;
        try {
            const double nm = geo::distance(scenario_places::read(f.at("from"), "from"), scenario_places::read(f.at("to"), "to"));
            const int each = game_mines::in_line(nm, std::max(1.0, number_of(f, "spacing_yd", 100)));
            text = QString("%1 nm long, %2 mines").arg(nm, 0, 'f', 1).arg(each * fieldLines_->value());
        } catch (const std::exception&) {} // The checks report it.
        if (f.contains("passages") && f["passages"].is_array() && !f["passages"].empty()) text += QString(", %1 safe passages").arg(f["passages"].size());
        fieldText_->setText(text);
    }
    filling_ = before;
}

void ScenarioEditor::buildScenarioPage(QTabWidget* tabs) {
    auto* page = new QWidget(tabs);
    auto* form = new QFormLayout(page);
    title_ = new QLineEdit(page);
    description_ = new QPlainTextEdit(page);
    description_->setTabChangesFocus(true);
    description_->setMinimumHeight(110);
    latitude_ = spin(page, -85.0, 85.0, 3, " °");
    longitude_ = spin(page, -180.0, 179.999, 3, " °");
    for (auto* box : {latitude_, longitude_}) box->setToolTip("The place on Earth that the map is centered on. Units keep their distance from it, so changing it moves the whole scenario.");
    start_ = new QLineEdit(page);
    start_->setPlaceholderText("For example 1985-06-14T06:00:00Z");
    start_->setToolTip("Date and time in UTC. Decides daylight and the moon when Light is Automatic.");
    light_ = choices(page, {{"Automatic", ""}, {"Day", "day"}, {"Night", "night"}});
    seaState_ = new QSpinBox(page);
    seaState_->setRange(0, 9);
    windFrom_ = new QSpinBox(page);
    windFrom_->setRange(-1, 360);
    windFrom_->setSuffix(" °");
    windFrom_->setSpecialValueText("Calm");
    windFrom_->setToolTip("Where the wind blows from. Carriers turn into it to launch and land aeroplanes.");
    windKts_ = new QSpinBox(page);
    windKts_->setRange(-1, 100);
    windKts_->setSuffix(" kt");
    windKts_->setSpecialValueText("From the sea state");
    visibility_ = new QSpinBox(page);
    visibility_->setRange(1, 100);
    visibility_->setSuffix(" %");
    visibility_->setSpecialValueText("Automatic");
    rain_ = choices(page, {{"None", "none"}, {"Light", "light"}, {"Moderate", "moderate"}, {"Heavy", "heavy"}, {"Torrential", "torrential"}});
    layer_ = choices(page, {{"None", "none"}, {"Shallow", "shallow"}, {"Moderate", "moderate"}, {"Deep", "deep"}});
    depth_ = new QSpinBox(page);
    depth_->setRange(0, 11000);
    depth_->setSingleStep(50);
    depth_->setSuffix(" m");
    depth_->setSpecialValueText("From the map");
    shipping_ = choices(page, {{"Default", ""}, {"Light", "light"}, {"Moderate", "moderate"}, {"Heavy", "heavy"}});
    shipping_->setToolTip("Noise of distant shipping, for sonar");
    form->addRow("Title", title_);
    form->addRow("Description", description_);
    form->addRow("Latitude", latitude_);
    form->addRow("Longitude", longitude_);
    form->addRow("Start", start_);
    limit_ = new QSpinBox(page);
    limit_->setRange(0, 100000);
    limit_->setSingleStep(30);
    limit_->setSuffix(" min");
    limit_->setSpecialValueText("None");
    limit_->setToolTip("The game ends after this time, and the points say who has won.");
    form->addRow("Time limit", limit_);
    form->addRow("Light", light_);
    form->addRow("Sea state", seaState_);
    form->addRow("Wind from", windFrom_);
    form->addRow("Wind speed", windKts_);
    form->addRow("Visibility", visibility_);
    form->addRow("Rain", rain_);
    form->addRow("Thermal layer", layer_);
    form->addRow("Water depth", depth_);
    form->addRow("Shipping noise", shipping_);
    holdOrders_ = new QCheckBox("Orders wait for units that hear no radio", page); // GR-124.
    holdOrders_->setToolTip("A submerged submarine without its mast, or a ship whose radio is jammed, gets a player's orders only when it hears again. Not for the only unit of a side.");
    form->addRow("Orders", holdOrders_);
    tabs->addTab(page, "Scenario");

    const auto set = [this](const char* part, const char* key, Json value) {
        edit(key, [&] { document_->section(part)[key] = std::move(value); });
    };
    const auto choice = [](const QComboBox* box) -> Json {
        const QString key = box->currentData().toString();
        return key.isEmpty() ? Json(nullptr) : Json(key.toStdString());
    };
    connect(title_, &QLineEdit::textEdited, this, [set](const QString& text) { set("scenario", "title", text.toStdString()); });
    connect(description_, &QPlainTextEdit::textChanged, this, [this, set] { set("scenario", "description", description_->toPlainText().toStdString()); });
    connect(latitude_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [set](double v) { set("map", "center_lat", v); });
    connect(longitude_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [set](double v) { set("map", "center_lon", v); });
    connect(start_, &QLineEdit::textEdited, this, [set](const QString& text) { set("time", "start_time_utc", text.isEmpty() ? Json(nullptr) : Json(text.toStdString())); });
    connect(limit_, qOverload<int>(&QSpinBox::valueChanged), this, [set](int v) { set("time", "duration_min", v ? Json(v) : Json(nullptr)); });
    connect(light_, qOverload<int>(&QComboBox::activated), this, [this, set, choice](int) { set("environment", "light", choice(light_)); });
    connect(holdOrders_, &QCheckBox::clicked, this, [set](bool on) { set("environment", "hold_orders", on ? Json(true) : Json(nullptr)); });
    connect(seaState_, qOverload<int>(&QSpinBox::valueChanged), this, [set](int v) { set("environment", "sea_state", v); });
    connect(windFrom_, qOverload<int>(&QSpinBox::valueChanged), this, [this, set](int v) {
        set("environment", "wind_from_deg", v < 0 ? Json(nullptr) : Json(v));
        windKts_->setEnabled(v >= 0);
        if (v < 0) windKts_->setValue(-1); // A speed needs a direction.
    });
    connect(windKts_, qOverload<int>(&QSpinBox::valueChanged), this, [set](int v) { set("environment", "wind_kts", v < 0 ? Json(nullptr) : Json(v)); });
    connect(visibility_, qOverload<int>(&QSpinBox::valueChanged), this, [set](int v) { set("environment", "visibility_percent", v < 2 ? Json(nullptr) : Json(v)); });
    connect(rain_, qOverload<int>(&QComboBox::activated), this, [this](int) {
        edit("rain", [&] {
            auto& sensors = document_->section("environment")["game_sensor_environment"];
            if (!sensors.is_object()) sensors = Json::object();
            sensors["rain"] = rain_->currentData().toString().toStdString();
        });
    });
    connect(layer_, qOverload<int>(&QComboBox::activated), this, [this, set, choice](int) { set("environment", "thermal_layer", choice(layer_)); });
    connect(depth_, qOverload<int>(&QSpinBox::valueChanged), this, [set](int v) { set("environment", "water_depth_m", v == 0 ? Json(nullptr) : Json(v)); });
    connect(shipping_, qOverload<int>(&QComboBox::activated), this, [this, set, choice](int) { set("environment", "shipping", choice(shipping_)); });
}

void ScenarioEditor::refreshAll() {
    if (!document_->unit(selected_)) selected_ = 0;
    refreshPicture();
    refreshUnits();
    refreshUnit();
    refreshSide();
    refreshScenario();
    undo_->setEnabled(document_->can_undo());
    redo_->setEnabled(document_->can_redo());
}

std::optional<TrackState> ScenarioEditor::selectedTrack() const {
    for (size_t i = 0; i < picture_.track_count; ++i)
        if (picture_.tracks[i].id == selected_) return picture_.tracks[i];
    return std::nullopt;
}

// The fields of all sides, as the game draws its own.
static void addFields(SnapshotPacket& picture, const ScenarioDocument& document, const std::map<int, QString>& names) {
    const auto& root = document.root();
    if (!root.contains("sides") || !root["sides"].is_array()) return;
    for (const auto& side : root["sides"]) {
        if (!side.is_object() || !side.contains("minefields") || !side["minefields"].is_array()) continue;
        for (const auto& f : side["minefields"]) {
            if (picture.mines.size() >= MAX_MINE_MARKS) return;
            try {
                const auto from = scenario_places::read(f.at("from"), "from"), to = scenario_places::read(f.at("to"), "to");
                const int lines = static_cast<int>(number_of(f, "lines", 1)), all = lines * game_mines::in_line(geo::distance(from, to), std::max(1.0, number_of(f, "spacing_yd", 100)));
                MineMark mark{static_cast<float>(from.lon), static_cast<float>(from.lat), static_cast<float>(to.lon), static_cast<float>(to.lat), static_cast<float>(game_mines::nm((lines + 1) * number_of(f, "line_gap_yd", 300)))};
                mark.laid = mark.left = static_cast<uint16_t>(std::clamp(all, 0, 65535)); mark.lines = static_cast<uint8_t>(lines); mark.armed = 1;
                const auto name = names.find(static_cast<int>(number_of(f, "weapon_id", 0)));
                std::snprintf(mark.name, sizeof(mark.name), "%s", (text_of(side, "id") + " " + (name == names.end() ? QString("mines") : name->second)).toUtf8().constData());
                picture.mines.push_back(mark);
                if (!f.contains("passages")) continue;
                for (const auto& passage : f["passages"]) for (size_t i = 1; i < passage.at("points").size() && picture.mines.size() < MAX_MINE_MARKS; ++i) {
                    const auto a = scenario_places::read(passage["points"][i - 1], "a passage"), b = scenario_places::read(passage["points"][i], "a passage");
                    MineMark lane{static_cast<float>(a.lon), static_cast<float>(a.lat), static_cast<float>(b.lon), static_cast<float>(b.lat), static_cast<float>(game_mines::nm(number_of(passage, "width_yd", 500)))};
                    lane.kind = MineMarkKind::Lane; lane.open = 1; lane.begins = i == 1;
                    std::snprintf(lane.name, sizeof(lane.name), "Passage");
                    picture.mines.push_back(lane);
                }
            } catch (const std::exception&) {} // The checks report it.
        }
    }
}

void ScenarioEditor::refreshPicture() {
    SnapshotPacket picture;
    picture.map_center_lat = document_->center_lat();
    picture.map_center_lon = document_->center_lon();
    picture.scenario_depth_m = static_cast<float>(number_of(document_->root().value("environment", Json::object()), "water_depth_m", 0));
    picture.tracks.clear();
    for (const auto& unit : document_->units()) {
        if (ScenarioDocument::on_deck(unit)) continue; // Only in the list: it is where its ship is.
        TrackState t{};
        const auto at = document_->place(unit);
        const QString side = text_of(unit, "side");
        const auto domain = ScenarioDocument::domain(unit, catalog_->platforms);
        t.id = unit.value("unit_id", 0u);
        t.solution = ContactSolution::Exact;
        t.affiliation = affiliation(side);
        t.platform_domain = domain;
        t.is_submarine = domain == PlatformDomain::Subsurface;
        t.is_aircraft = domain == PlatformDomain::Air;
        t.is_base = domain == PlatformDomain::Land;
        const auto platform = catalog_->platforms.find(unit.value("ship_id", 0));
        if (platform != catalog_->platforms.end())
            std::snprintf(t.symbol, sizeof(t.symbol), "%s", platform->second.symbol.c_str());
        geo::put(t, at);
        t.heading_deg = static_cast<float>(ScenarioDocument::course(unit));
        t.speed_kts = static_cast<float>(ScenarioDocument::speed(unit));
        t.max_speed_kts = platform == catalog_->platforms.end() ? 200.0f : static_cast<float>(platform->second.max_speed_kts);
        t.speed_limit_kts = t.max_speed_kts;
        t.motion_known = 1;
        try {
            for (const uint32_t other : ScenarioDocument::followed(unit)) if (t.follow_count < MAX_FOLLOWED) t.follow[t.follow_count++] = other;
            if (t.follow_count) t.follow_nm = unit["follow"].value("distance_nm", 2.0f);
            if (ScenarioDocument::has_station(unit)) {
                t.station_deg = unit["follow"]["bearing_deg"].get<float>();
                t.station = unit["follow"].value("bearing_true", false) ? Station::True : Station::Relative;
            }
        } catch (const std::exception&) {} // The checks report it.
        if (unit.contains("route") && unit["route"].is_array())
            for (const auto& point : unit["route"]) {
                if (t.route_count >= MAX_ROUTE_POINTS) break;
                try { t.route_orders[t.route_count] = game_route::read(point); } catch (const std::exception&) {} // The checks report it.
                t.route_lon[t.route_count] = static_cast<float>(number_of(point, "longitude", 0.0));
                t.route_lat[t.route_count++] = static_cast<float>(number_of(point, "latitude", 0.0));
            }
        t.route_loop = t.route_count && unit.contains("route_repeat") && unit["route_repeat"] == true ? 1 : 0;
        std::snprintf(t.label, sizeof(t.label), "%s", text_of(unit, "name").toUtf8().constData());
        picture.tracks.push_back(t);
        if (picture.tracks.size() >= MAX_SNAPSHOT_TRACKS) break;
    }
    picture.track_count = static_cast<uint16_t>(picture.tracks.size());
    picture.total_visible_tracks = picture.track_count;
    addFields(picture, *document_, mineNames());
    picture_ = picture;
    formationTimer_.start();
    plot_->setWorldState(picture, DisplayHistory{});
    plot_->setSelectedId(selected_);
    plot_->setControlledId(selected_);
    std::vector<MapArea> areas;
    for (const char* id : ScenarioDocument::SIDES) {
        Strategy orders{};
        try { orders = document_->strategy(id); } catch (const std::exception&) { continue; } // The checks report it.
        if (game_strategy::bounded(orders))
            areas.push_back({orders, side_color(id, false), QString("%1: %2").arg(id, QString::fromUtf8(orders.style.name).toLower())});
        try {
            for (const auto& m : document_->missions(id))
                if (game_strategy::bounded(m.orders)) areas.push_back({m.orders, side_color(id, false), QString("%1: %2").arg(id, QString::fromUtf8(m.name))});
        } catch (const std::exception&) {}
    }
    plot_->setAreas(std::move(areas));
    const QString title = text_of(document_->root()["scenario"], "title");
    setWindowTitle(QString("%1[*] — Scenario Editor").arg(title.isEmpty() ? "Untitled" : title));
}

void ScenarioEditor::refreshUnits() {
    filling_ = true;
    auto& all = document_->units();
    units_->setRowCount(static_cast<int>(all.size()));
    for (int row = 0; row < static_cast<int>(all.size()); ++row) {
        const auto& unit = all[static_cast<size_t>(row)];
        const QString side = text_of(unit, "side");
        const auto platform = catalog_->platforms.find(unit["ship_id"].get<int>());
        const QString type = platform == catalog_->platforms.end() ? "Not in the database" : QString::fromStdString(platform->second.type).replace('_', ' ');
        const QString cells[] = {text_of(unit, "name"), side, type};
        for (int column = 0; column < 3; ++column) {
            auto* item = units_->item(row, column);
            if (!item) units_->setItem(row, column, item = new QTableWidgetItem);
            if (item->text() != cells[column]) item->setText(cells[column]);
            item->setForeground(side_color(side, true));
            if (column == 0) item->setData(Qt::UserRole, unit.value("unit_id", 0u));
        }
        if (unit.value("unit_id", 0u) == selected_ && units_->currentRow() != row) units_->selectRow(row);
    }
    if (!selected_) units_->clearSelection();
    filling_ = false;
}

void ScenarioEditor::refreshUnitNames() {
    const QSignalBlocker quiet(unitNames_);
    unitNames_->clear();
    const auto* unit = document_->unit(selected_);
    if (unit && catalog_->names) {
        const auto platform = catalog_->platforms.find(unit->value("ship_id", 0));
        if (platform != catalog_->platforms.end()) {
            const auto& p = platform->second;
            const std::string country = unit->value("nationality", p.country);
            const auto type = p.domain == PlatformDomain::Subsurface ? naming::UnitType::Submarine :
                naming::type_of(p.domain == PlatformDomain::Air ? "air" : p.domain == PlatformDomain::Land ? "land" : "surface", p.type, "", "", false);
            std::vector<std::string> used;
            for (const auto& other : document_->units())
                if (other.value("unit_id", 0u) != selected_ && other.value("side", std::string{}) == unit->value("side", std::string{}))
                    used.push_back(other.value("name", std::string{}));
            const auto choices = naming::available_unit_names(*catalog_->names, country, naming::type_name(type), used);
            if (!choices.empty()) {
                unitNames_->addItem("Choose name...");
                for (const auto& choice : choices) unitNames_->addItem(QString::fromStdString(choice));
            }
        }
    }
    unitNames_->setVisible(unitNames_->count() > 0);
}

void ScenarioEditor::refreshUnit() {
    refreshUnitNames();
    filling_ = true;
    const auto* unit = document_->unit(selected_);
    unitForm_->setEnabled(unit != nullptr);
    copy_->setEnabled(unit != nullptr);
    delete_->setEnabled(unit != nullptr);
    if (unit) {
        const auto domain = ScenarioDocument::domain(*unit, catalog_->platforms);
        const auto platform = catalog_->platforms.find((*unit)["ship_id"].get<int>());
        fill(name_, text_of(*unit, "name"));
        fill(nationality_, text_of(*unit, "nationality"));
        { const QSignalBlocker quiet(unitGroup_); unitGroup_->setValue(unit->value("group", 0)); }
        fill(groupName_, text_of(*unit, "group_name"));
        groupName_->setEnabled(unit->value("group", 0) != 0);
        const Json voyage = unit->value("voyage", Json::object());
        fill(from_, text_of(voyage, "from"));
        fill(to_, text_of(voyage, "to"));
        choose(unitSide_, text_of(*unit, "side"));
        platform_->setCurrentIndex(platform_->findData((*unit)["ship_id"].get<int>()));
        course_->setValue(ScenarioDocument::course(*unit));
        speed_->setMaximum(platform == catalog_->platforms.end() ? 200.0 : std::max(platform->second.max_speed_kts, ScenarioDocument::speed(*unit)));
        speed_->setValue(ScenarioDocument::speed(*unit));
        const bool layered = domain == PlatformDomain::Subsurface || domain == PlatformDomain::Air;
        elevationName_->setText(domain == PlatformDomain::Air ? "Altitude" : "Depth");
        elevationName_->setVisible(layered);
        const bool afloat = domain != PlatformDomain::Air && domain != PlatformDomain::Land;
        const bool deck = ScenarioDocument::on_deck(*unit), based = platform != catalog_->platforms.end() && platform->second.can_be_based;
        course_->setEnabled(!deck && domain != PlatformDomain::Land);
        speed_->setEnabled(!deck && domain != PlatformDomain::Land);
        elevation_->setEnabled(!deck);
        enginesName_->setVisible(afloat);
        engines_->setVisible(afloat);
        for (QWidget* w : std::initializer_list<QWidget*>{baseName_, base_, startName_, airStart_, fuelName_, fuel_}) w->setVisible(based);
        tanksName_->setVisible(based && platform->second.drop_tanks > 0);
        tanks_->setVisible(based && platform->second.drop_tanks > 0);
        base_->clear();
        base_->addItem("None", 0u);
        for (const auto& other : document_->units()) {
            const auto kind = catalog_->platforms.find(other["ship_id"].get<int>());
            if (kind != catalog_->platforms.end() && kind->second.takes_aircraft && text_of(other, "side") == text_of(*unit, "side"))
                base_->addItem(text_of(other, "name"), other.value("unit_id", 0u));
        }
        base_->setCurrentIndex(std::max(0, base_->findData(unit->value("based_on", 0u))));
        airStart_->setEnabled(base_->currentIndex() > 0);
        choose(airStart_, deck ? QString::fromStdString(unit->value("aircraft_status", std::string("parked"))) : QString());
        fuel_->setValue(static_cast<int>(std::lround(unit->value("fuel_pct", 100.0))));
        if (based) tanks_->setMaximum(platform->second.drop_tanks);
        tanks_->setValue(unit->value("drop_tanks", 0));
        choose(engines_, unit->value("engine_readiness", std::string("ready")).c_str());
        elevation_->setVisible(layered);
        loadout_->clear();
        loadout_->addItem("Standard", "default");
        if (platform != catalog_->platforms.end())
            for (const auto& [id, name] : platform->second.loadouts) loadout_->addItem(QString::fromStdString(name), QString::fromStdString(id));
        loadoutName_->setVisible(loadout_->count() > 1);
        loadout_->setVisible(loadout_->count() > 1);
        choose(loadout_, unit->value("loadout", std::string("default")).c_str());
        elevation_->setMaximum(domain == PlatformDomain::Air ? 20000.0 : 3500.0);
        elevation_->setValue(std::abs(ScenarioDocument::elevation(*unit, domain)));
        const QString mission = text_of(*unit, "mission");
        unitMission_->clear();
        unitMission_->addItem("None: its side's own doctrine", QString());
        guarded([&] { for (const auto& m : document_->missions(text_of(*unit, "side").toStdString())) unitMission_->addItem(QString::fromUtf8(m.name), QString::fromUtf8(m.name)); });
        choose(unitMission_, mission);
        guarded([&] {
            Doctrine rules;
            const uint32_t own = document_->unit_rules(*unit, rules);
            for (auto [box, field] : {std::pair{radar_, DoctrineField::Radar}, std::pair{sonar_, DoctrineField::Sonar}}) {
                box->setItemText(0, QString("Follow: %1").arg(QString::fromStdString(game_doctrine::text(field, rules[field])).toLower()));
                box->setCurrentIndex(own & doctrine_bit(field) ? rules[field] + 1 : 0);
                if (own & doctrine_bit(field)) box->setItemText(0, "Follow its mission and side");
            }
            unitRules_->setText(own & ~game_doctrine::EMCON_FIELDS ? "Its own in part…" : mission.isEmpty() ? "Same as its side…" : "Same as its mission and side…");
        });
        const auto at = document_->place(*unit);
        place_->setText(QString::fromStdString(staff::place_text(at.lon, at.lat)));
        const size_t points = unit->contains("route") && (*unit)["route"].is_array() ? (*unit)["route"].size() : 0;
        routeText_->setText(points == 0 ? "None: keeps its course" : QString("%1 point%2").arg(points).arg(points == 1 ? "" : "s"));
        clearRoute_->setEnabled(points > 0);
        const auto followed = ScenarioDocument::followed(*unit);
        QStringList names;
        for (const uint32_t other : followed) if (const auto* lead = document_->unit(other)) names << text_of(*lead, "name");
        int escorts = 0;
        for (const auto& other : document_->units()) escorts += ScenarioDocument::has_station(other) && ScenarioDocument::followed(other).front() == selected_;
        QString text = escorts ? QString("Guide of %1").arg(escorts) : "None";
        guarded([&] {
            if (names.isEmpty()) return;
            const auto& follow = (*unit)["follow"];
            const QString range = QString::number(follow.value("distance_nm", 2.0), 'f', 1);
            text = !ScenarioDocument::has_station(*unit) ? QString("Follows %1 at %2 nm").arg(names.join(" and "), range)
                : QString("%1 nm, %2° %3 %4").arg(range).arg(follow["bearing_deg"].get<double>(), 3, 'f', 0, QChar('0'))
                    .arg(follow.value("bearing_true", false) ? "true from" : "off the bow of", names.first());
        });
        formationText_->setText(text);
        clearFormation_->setEnabled(!followed.empty());
        const bool sails = !deck && domain != PlatformDomain::Land;
        formationName_->setVisible(sails);
        formationRow_->setVisible(sails);
        formationAction_->setEnabled(sails);
    } else formationAction_->setEnabled(false);
    filling_ = false;
}

// Of the mission shown, or of the units without one.
void ScenarioEditor::setOrders(const std::string& id, const Strategy& orders) {
    if (chosenMission_.empty()) { document_->set_strategy(id, orders); return; }
    for (Mission m : document_->missions(id)) if (chosenMission_ == m.name) { m.orders = orders; document_->set_mission(id, chosenMission_, m); return; }
}

void ScenarioEditor::refreshSide() {
    filling_ = true;
    const std::string id = side_->currentText().toStdString();
    auto& entry = document_->side(id);
    fill(briefing_, text_of(entry, "briefing"));
    style_->clear();
    for (const auto& s : document_->doctrines.styles) {
        style_->addItem(QString::fromStdString(s.name), QString::fromStdString(s.key));
        style_->setItemData(style_->count() - 1, QString::fromStdString(s.summary), Qt::ToolTipRole);
    }
    style_->setCurrentIndex(std::max(0, style_->findData(text_of(entry, "play_style"))));
    style_->setEnabled(id != "NEUTRAL");
    int i = 0;
    for (const char* other : ScenarioDocument::SIDES) {
        if (id == other) continue;
        regardName_[i]->setText(QString("Regards %1 as").arg(other));
        regardName_[i]->setProperty("side", other);
        choose(regard_[i++], text_of(entry.value("relations", Json::object()), other));
    }
    refreshMinefields();
    strategy_->suggest(plot_->viewCenter());
    std::vector<Mission> missions;
    guarded([&] { missions = document_->missions(id); });
    Strategy orders;
    guarded([&] { orders = document_->strategy(id); });
    mission_->clear();
    mission_->addItem("Units without a mission", QString());
    bool found = false;
    for (const auto& m : missions) {
        mission_->addItem(QString::fromUtf8(m.name), QString::fromUtf8(m.name));
        if (chosenMission_ != m.name) continue;
        found = true;
        orders = m.orders;
        mission_->setCurrentIndex(mission_->count() - 1);
    }
    if (!found) chosenMission_.clear();
    missionName_->setVisible(found);
    missionNameLabel_->setVisible(found);
    missionName_->setText(QString::fromStdString(chosenMission_));
    deleteMission_->setEnabled(found);
    QStringList units;
    for (const auto& u : document_->units())
        if (text_of(u, "side").toStdString() == id && text_of(u, "mission").toStdString() == chosenMission_) units << text_of(u, "name");
    missionUnits_->setText("Units: " + (units.isEmpty() ? QString(found ? "none yet. Choose the mission on the Units page." : "none") : units.join(", ")));
    strategy_->display(orders);
    Doctrine rules;
    guarded([&] { rules = document_->side_rules(id); document_->read_rules(entry, rules); });
    ruleScope_->setItemText(1, found ? "Mission: " + QString::fromStdString(chosenMission_) : QString("Units without a mission"));
    if (ruleScope_->currentIndex() == 1) rules_->displayMission(orders, rules);
    else rules_->displaySide(rules);
    filling_ = false;
}

void ScenarioEditor::refreshScenario() {
    filling_ = true;
    const auto& root = document_->root();
    const auto about = root.value("scenario", Json::object()), environment = root.value("environment", Json::object()), time = root.value("time", Json::object());
    fill(title_, text_of(about, "title"));
    fill(description_, text_of(about, "description"));
    latitude_->setValue(document_->center_lat());
    longitude_->setValue(document_->center_lon());
    fill(start_, text_of(time, "start_time_utc"));
    limit_->setValue(static_cast<int>(std::lround(number_of(time, "duration_min", 0))));
    choose(light_, text_of(environment, "light"));
    holdOrders_->setChecked(environment.contains("hold_orders") && environment.at("hold_orders").is_boolean() && environment.at("hold_orders").get<bool>());
    seaState_->setValue(static_cast<int>(number_of(environment, "sea_state", 0)));
    windFrom_->setValue(static_cast<int>(std::lround(number_of(environment, "wind_from_deg", -1))));
    windKts_->setValue(static_cast<int>(std::lround(number_of(environment, "wind_kts", -1))));
    windKts_->setEnabled(windFrom_->value() >= 0);
    visibility_->setValue(static_cast<int>(std::lround(number_of(environment, "visibility_percent", 1))));
    const QString rain = environment.contains("game_sensor_environment") ? text_of(environment["game_sensor_environment"], "rain") : QString();
    choose(rain_, rain.isEmpty() ? "none" : rain);
    const QString layer = text_of(environment, "thermal_layer");
    choose(layer_, layer.isEmpty() ? "none" : layer);
    depth_->setValue(static_cast<int>(number_of(environment, "water_depth_m", 0)));
    choose(shipping_, text_of(environment, "shipping"));
    filling_ = false;
}

void ScenarioEditor::runChecks() {
    checkTimer_.stop();
    checks_->clear();
    std::vector<ScenarioDocument::Check> found;
    try {
        found = document_->check(dataRoot(), catalog_->platforms);
        const SeaUse* use = plot_->seaUse();
        for (const auto& unit : document_->units()) {
            const auto at = document_->place(unit);
            if (ScenarioDocument::domain(unit, catalog_->platforms) != PlatformDomain::Air && ScenarioDocument::domain(unit, catalog_->platforms) != PlatformDomain::Land && plot_->onLand({at.lon, at.lat}))
                found.push_back({false, text_of(unit, "name").toStdString() + " starts on land.", unit.value("unit_id", 0u)});
            if (!use || unit.value("side", std::string("NEUTRAL")) != "NEUTRAL" || ScenarioDocument::domain(unit, catalog_->platforms) != PlatformDomain::Surface) continue;
            if (const auto* range = use->area_at(at, true))
                found.push_back({false, text_of(unit, "name").toStdString() + " starts in a military range (" + range->name + "), where civilian ships do not belong.", unit.value("unit_id", 0u)});
        }
    } catch (const std::exception& problem) { found.push_back({true, problem.what(), 0}); }
    valid_ = true;
    for (const auto& check : found) {
        valid_ = valid_ && !check.error;
        auto* item = new QListWidgetItem((check.error ? "Cannot be played: " : "Note: ") + QString::fromStdString(check.text), checks_);
        item->setData(Qt::UserRole, check.unit);
        if (check.error) item->setForeground(theme::current().warning);
    }
    if (found.empty()) checks_->addItem("Ready to play. The game loads this scenario without complaint.");
    setCanPlay(canPlay_);
}

void ScenarioEditor::select(uint32_t id) {
    if (selected_ == id) return;
    selected_ = id;
    document_->pause();
    plot_->setSelectedId(id);
    plot_->setControlledId(id);
    refreshUnits();
    refreshUnit();
}

void ScenarioEditor::pick(Pick what, const QString& prompt) {
    pick_ = what;
    plot_->setTool(MapTool::PickPoint);
    prompt_->setText(prompt);
    plot_->setFocus();
}

void ScenarioEditor::picked(double x, double y) {
    const Pick what = std::exchange(pick_, Pick::None);
    document_->pause();
    if (what == Pick::AddUnit) {
        addUnit(x, y);
        if (QGuiApplication::keyboardModifiers() & Qt::ShiftModifier) pick(Pick::AddUnit, "CLICK THE MAP: where the next one starts. Esc to stop");
    }
    if (what == Pick::CopyUnit) {
        uint32_t id = 0;
        edit("", [&] { id = document_->copy(selected_, {x, y}); });
        select(id);
        plot_->setSelectedId(id);
    }
    if (what == Pick::AreaPoint) strategy_->setPoint(areaPoint_, x, y);
    if (what == Pick::FieldFrom) { fieldLon_ = x; fieldLat_ = y; pick(Pick::FieldTo, "CLICK THE MAP: where the lines of mines end. Esc to cancel"); }
    if (what == Pick::FieldTo) storeField(x, y);
}

// Goes on from the end of the route the unit has.
void ScenarioEditor::drawRoute() {
    const auto unit = selectedTrack();
    if (!unit) return;
    if (unit->route_count >= MAX_ROUTE_POINTS) {
        statusBar()->showMessage(QString("A route has at most %1 points").arg(MAX_ROUTE_POINTS), 4000);
        return;
    }
    plot_->startRoute(game_route::from_track(*unit));
    prompt_->setText("CLICK THE MAP: points of the route. Backspace takes one back. Double-click, right-click or Esc to finish");
    plot_->setFocus();
}

void ScenarioEditor::storeRoute(const RoutePacket& route) {
    document_->pause();
    edit("", [&] {
        auto* unit = document_->unit(route.controlled_id);
        if (!unit) return;
        unit->erase("route");
        unit->erase("route_repeat");
        if (route.count) unit->erase("follow"); // One or the other (GR-045).
        for (size_t i = 0; i < route.count; ++i)
            (*unit)["route"].push_back(game_route::write<Json>(route.lon[i], route.lat[i], route.orders[i]));
        if (route.loop && game_route::can_repeat(route)) (*unit)["route_repeat"] = true;
    });
    refreshUnit();
}

void ScenarioEditor::openFormation() {
    const auto unit = selectedTrack();
    if (!unit || unit->is_base) return;
    if (!formation_) formation_ = new FormationEditor([this](const CommandPacket& order) { return storeStation(order); }, this, true);
    formationSide_ = unit->affiliation;
    document_->pause();
    SnapshotPacket side = picture_;
    std::erase_if(side.tracks, [this](const TrackState& t) { return t.affiliation != formationSide_; });
    side.track_count = static_cast<uint16_t>(side.tracks.size());
    formation_->open(side, selected_, {}, true);
}

void ScenarioEditor::refreshFormation() {
    if (!formation_ || !formation_->isVisible()) return;
    SnapshotPacket side = picture_;
    std::erase_if(side.tracks, [this](const TrackState& t) { return t.affiliation != formationSide_; });
    side.track_count = static_cast<uint16_t>(side.tracks.size());
    formation_->update(side, true);
}

QString ScenarioEditor::selectedName() {
    const auto* unit = document_->unit(selected_);
    return unit ? text_of(*unit, "name") : QString();
}

void ScenarioEditor::reportLostGuide(const QString& guide, const std::vector<uint32_t>& escorts) {
    QStringList names;
    for (const uint32_t id : escorts) if (const auto* unit = document_->unit(id)) names << text_of(*unit, "name");
    if (names.isEmpty()) return;
    if (names.size() > 8) names = names.mid(0, 8) << QString("%1 more").arg(names.size() - 8);
    QMessageBox box(QMessageBox::Warning, "Formation Without a Guide",
        QString("%1 was the guide of a formation. These units no longer keep station on it:\n\n%2").arg(guide, names.join("\n")), QMessageBox::NoButton, this);
    box.setInformativeText("Each keeps its own course now. Update the formation to give them a new guide, or use Undo to go back.");
    auto* update = box.addButton("Update Formation…", QMessageBox::AcceptRole);
    box.addButton("Later", QMessageBox::RejectRole);
    box.setDefaultButton(update);
    box.exec();
    if (box.clickedButton() != update) return;
    select(escorts.front());
    openFormation();
}

bool ScenarioEditor::storeStation(const CommandPacket& order) {
    bool stored = true;
    edit("formation", [&] {
        auto* unit = document_->unit(order.controlled_id);
        if (!unit) { stored = false; return; }
        if (!order.follow_count) { unit->erase("follow"); return; }
        stored = document_->set_station(order.controlled_id, static_cast<uint32_t>(order.follow[0]), order.follow_nm, order.station_deg, order.station == Station::Relative);
        if (stored && formation_->startsInPlace()) document_->start_in_station(order.controlled_id, catalog_->platforms);
    });
    QTimer::singleShot(0, this, [this] { document_->pause(); }); // What the window sends together is undone together.
    if (!stored) statusBar()->showMessage("The guide follows that unit itself. Clear its formation first.", 6000);
    refreshUnit();
    return stored;
}

// Remembers the last choice, so that several similar units are quick to add.
void ScenarioEditor::chooseNewUnit(bool atPoint, double x, double y) {
    QDialog dialog(this);
    dialog.setWindowTitle("Add Unit");
    dialog.resize(520, 460);
    auto* layout = new QVBoxLayout(&dialog);
    auto* form = new QFormLayout;
    auto* side = choices(&dialog, {{"BLUE", "BLUE"}, {"RED", "RED"}, {"NEUTRAL", "NEUTRAL"}});
    choose(side, newSide_);
    auto* filter = new QLineEdit(&dialog);
    filter->setPlaceholderText("Part of a name, type, country or era");
    auto* era = choices(&dialog, {{"All eras", ""}}); // GR-071.
    for (const auto& period : game_era::ERAS) era->addItem(period.name, QString(period.name));
    era->setToolTip("Classes without an era are always shown");
    choose(era, newEra_);
    form->addRow("Side", side);
    form->addRow("Era", era);
    form->addRow("Find", filter);
    layout->addLayout(form);
    auto* list = new QTableWidget(0, 4, &dialog);
    list->setHorizontalHeaderLabels({"Class", "Era", "Type", "Country"});
    list->verticalHeader()->setVisible(false);
    list->setSelectionBehavior(QAbstractItemView::SelectRows);
    list->setSelectionMode(QAbstractItemView::SingleSelection);
    list->setEditTriggers(QAbstractItemView::NoEditTriggers);
    list->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    layout->addWidget(list, 1);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, &dialog);
    auto* place = buttons->addButton(atPoint ? "Add Here" : "Place on Map", QDialogButtonBox::AcceptRole);
    layout->addWidget(buttons);
    const auto show = [&](const QString& words) {
        list->setRowCount(0);
        for (const auto domain : {PlatformDomain::Surface, PlatformDomain::Subsurface, PlatformDomain::Air, PlatformDomain::Land})
            for (const auto& [id, p] : catalog_->platforms) {
                const QString cells[] = {QString::fromStdString(p.name), QString::fromStdString(p.era), QString::fromStdString(p.type).replace('_', ' '), QString::fromStdString(p.country)};
                if (p.domain != domain || !game_era::shows(era->currentData().toString().toStdString(), p.era) ||
                    !(cells[0] + " " + cells[1] + " " + cells[2] + " " + cells[3] + " " + domain_word(domain)).contains(words, Qt::CaseInsensitive)) continue;
                const int row = list->rowCount();
                list->insertRow(row);
                for (int column = 0; column < 4; ++column) list->setItem(row, column, new QTableWidgetItem(cells[column]));
                list->item(row, 0)->setData(Qt::UserRole, id);
                if (id == newPlatform_) list->selectRow(row);
            }
        if (list->selectedItems().isEmpty() && list->rowCount() > 0) list->selectRow(0);
        place->setEnabled(list->rowCount() > 0);
    };
    show({});
    list->resizeColumnToContents(2);
    connect(filter, &QLineEdit::textChanged, &dialog, show);
    connect(era, qOverload<int>(&QComboBox::currentIndexChanged), &dialog, [&](int) { show(filter->text()); });
    connect(list, &QTableWidget::itemDoubleClicked, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    filter->setFocus();
    if (dialog.exec() != QDialog::Accepted || list->selectedItems().isEmpty()) return;
    newPlatform_ = list->item(list->currentRow(), 0)->data(Qt::UserRole).toInt();
    newSide_ = side->currentData().toString();
    newEra_ = era->currentData().toString();
    if (atPoint) { document_->pause(); addUnit(x, y); }
    else pick(Pick::AddUnit, "CLICK THE MAP: where the unit starts. Esc to cancel");
}

void ScenarioEditor::addUnit(double x, double y) {
    const auto platform = catalog_->platforms.find(newPlatform_);
    if (platform == catalog_->platforms.end()) return;
    uint32_t id = 0;
    edit("", [&] { id = document_->add(platform->second, newSide_.toStdString(), {x, y}); });
    select(id);
    tabs_->setCurrentIndex(0);
}

uint32_t ScenarioEditor::hostAt(int platform, const QPointF& at) const {
    const auto found = catalog_->platforms.find(platform);
    const auto host = static_cast<uint32_t>(plot_->hitTest(at));
    return host && found != catalog_->platforms.end() && document_->takes(host, found->second, palette_->side().toStdString(), catalog_->platforms) ? host : 0;
}

void ScenarioEditor::dropUnit(int platform, const QPointF& at) {
    const auto found = catalog_->platforms.find(platform);
    if (found == catalog_->platforms.end()) return;
    newPlatform_ = platform;
    newSide_ = palette_->side();
    document_->pause();
    if (const uint32_t host = hostAt(platform, at)) {
        edit("", [&] { document_->add_aboard(found->second, newSide_.toStdString(), host); });
        const auto* ship = document_->unit(host);
        statusBar()->showMessage(QString("%1 is aboard %2, ready to launch").arg(QString::fromStdString(found->second.name), text_of(*ship, "name")), 6000);
        select(host);
        refreshUnits();
    } else {
        const QPointF world = plot_->screenToWorld(at);
        addUnit(world.x(), world.y());
    }
    plot_->setFocus();
}

bool ScenarioEditor::eventFilter(QObject* watched, QEvent* event) {
    if (watched != plot_ || (event->type() != QEvent::DragEnter && event->type() != QEvent::DragMove && event->type() != QEvent::Drop && event->type() != QEvent::DragLeave))
        return QMainWindow::eventFilter(watched, event);
    if (event->type() == QEvent::DragLeave) { prompt_->clear(); return true; }
    auto* drop = static_cast<QDropEvent*>(event);
    const auto platform = UnitPalette::platformIn(drop->mimeData());
    if (!platform) { drop->ignore(); return true; }
    drop->setDropAction(Qt::CopyAction);
    drop->accept();
    if (event->type() == QEvent::Drop) {
        prompt_->clear();
        dropUnit(*platform, drop->position());
    } else if (const uint32_t host = hostAt(*platform, drop->position())) prompt_->setText("ABOARD " + text_of(*document_->unit(host), "name").toUpper());
    else prompt_->clear();
    return true;
}

void ScenarioEditor::removeUnit() {
    if (!selected_) return;
    document_->pause();
    const QString name = selectedName();
    const auto escorts = document_->followers(selected_);
    edit("", [&] { document_->remove(selected_); selected_ = 0; });
    refreshUnit();
    statusBar()->showMessage("Unit deleted. Undo brings it back.", 4000);
    reportLostGuide(name, escorts);
}

void ScenarioEditor::editUnitRules() {
    auto* unit = document_->unit(selected_);
    if (!unit) return;
    QDialog dialog(this);
    dialog.setWindowTitle("Rules of Engagement — " + text_of(*unit, "name"));
    dialog.resize(520, 620);
    auto* layout = new QVBoxLayout(&dialog);
    auto* panel = new RulesPanel;
    auto* scroll = new QScrollArea(&dialog);
    scroll->setWidgetResizable(true);
    scroll->setWidget(panel);
    layout->addWidget(scroll);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, &dialog);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::accept);
    layout->addWidget(buttons);
    const auto refresh = [&] {
        guarded([&] {
            auto* now = document_->unit(selected_);
            Doctrine values;
            const uint32_t own = document_->unit_rules(*now, values);
            const auto above = document_->above(*now);
            panel->displayUnit(values, own, above.orders, QString::fromStdString(above.mission));
        });
    };
    refresh();
    connect(panel, &RulesPanel::edited, &dialog, [&](uint32_t set, uint32_t reset) {
        const Doctrine wanted = panel->values();
        document_->pause();
        edit("", [&] {
            auto& now = *document_->unit(selected_);
            for (size_t i = 0; i < DOCTRINE_FIELDS; ++i) {
                if ((set >> i) & 1u) document_->set_rule(now, static_cast<DoctrineField>(i), wanted.value[i]);
                if ((reset >> i) & 1u) document_->clear_rule(now, static_cast<DoctrineField>(i));
            }
        });
        refresh();
    });
    dialog.exec();
    refreshUnit();
}

bool ScenarioEditor::readSea() {
    if (!plot_->seaUse()) return false;
    if (coast_) return true;
    QGuiApplication::setOverrideCursor(Qt::WaitCursor);
    auto coast = std::make_unique<Coastline>();
    auto depths = std::make_unique<SeaDepths>();
    std::string problem, depthProblem;
    const bool read = coast->load(dataRoot() / "maps" / "regional" / "ne_10m_land.geojson", problem);
    if (depths->load(dataRoot() / SeaDepths::MAP_FILE, depthProblem)) depths_ = std::move(depths);
    QGuiApplication::restoreOverrideCursor();
    if (read) coast_ = std::move(coast);
    else QMessageBox::warning(this, "Scenario Editor", "The coastline cannot be read.\n\n" + QString::fromStdString(problem));
    return read;
}

void ScenarioEditor::addShipping() {
    QDialog dialog(this);
    dialog.setWindowTitle("Add Shipping");
    auto* form = new QFormLayout(&dialog);
    auto* about = new QLabel("Neutral ships, in the part of the map you see now. Merchants follow the shipping lanes, each with a voyage from port to port. "
                             "Fishing boats work away from the lanes. Nobody starts in a military range.", &dialog);
    about->setWordWrap(true);
    about->setMinimumWidth(360);
    form->addRow(about);
    const auto box = [&](const QString& name, int most, int now) {
        auto* number = new QSpinBox(&dialog);
        number->setRange(0, most);
        number->setValue(now);
        form->addRow(name, number);
        return number;
    };
    auto* merchants = box("Merchants on the lanes", 60, merchants_);
    auto* boats = box("Fishing boats", 40, boats_);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    buttons->button(QDialogButtonBox::Ok)->setText("Add");
    form->addRow(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    if (dialog.exec() != QDialog::Accepted || !readSea()) return;
    merchants_ = merchants->value();
    boats_ = boats->value();
    const QRectF shown = plot_->shownNm();
    if (!shippingSeed_) shippingSeed_ = QRandomGenerator::global()->generate();
    scenario_shipping::Added added;
    document_->pause();
    edit("", [&] {
        added = scenario_shipping::add(*document_, catalog_->platforms, {*plot_->seaUse(), *coast_, depths_.get()},
            {shown.left(), shown.top(), shown.right(), shown.bottom(), merchants_, boats_, ++shippingSeed_});
    });
    refreshUnits();
    QString text = QString("Added %1 merchants and %2 fishing boats. Undo takes them away again.").arg(added.merchants).arg(added.fishing);
    if (added.merchants < merchants_) text += added.merchants ? " There was no room on the lanes for more." : " No shipping lane passes through this part of the map.";
    if (added.fishing < boats_) text += " There was no room for more boats.";
    statusBar()->showMessage(text, 12000);
}

void ScenarioEditor::addAirTraffic() {
    if (!plot_->airUse()) return;
    QDialog dialog(this);
    dialog.setWindowTitle("Add Air Traffic");
    auto* form = new QFormLayout(&dialog);
    auto* about = new QLabel("Neutral airliners over the part of the map you see now, between the cities that airlines serve and along the airways. They climb out, cruise and land as real ones do. "
                             "Some are in the air when the scenario starts, the others follow during the hours given here.", &dialog);
    about->setWordWrap(true);
    about->setMinimumWidth(360);
    form->addRow(about);
    auto* flights = new QSpinBox(&dialog);
    flights->setRange(1, 60);
    flights->setValue(flights_);
    form->addRow("Flights", flights);
    auto* hours = new QSpinBox(&dialog);
    hours->setRange(1, 48);
    hours->setValue(static_cast<int>(flightHours_));
    hours->setSuffix(" h");
    form->addRow("Spread over", hours);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    buttons->button(QDialogButtonBox::Ok)->setText("Add");
    form->addRow(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    if (dialog.exec() != QDialog::Accepted) return;
    flights_ = flights->value();
    flightHours_ = hours->value();
    const QRectF shown = plot_->shownNm();
    if (!flightSeed_) flightSeed_ = QRandomGenerator::global()->generate();
    int added = 0;
    document_->pause();
    edit("", [&] {
        added = scenario_air_traffic::add(*document_, catalog_->platforms, *plot_->airUse(), {shown.left(), shown.top(), shown.right(), shown.bottom(), flights_, flightHours_, ++flightSeed_});
    });
    refreshUnits();
    QString text = QString("Added %1 flights. Undo takes them away again.").arg(added);
    if (added < flights_) text += added ? " There is not enough traffic here for more." : " No airline route passes over this part of the map.";
    statusBar()->showMessage(text, 12000);
}

// For a convoy, an escort or a raider: along the nearest lane, either way.
void ScenarioEditor::addLaneItems(QMenu& menu) {
    const auto unit = selectedTrack();
    const SeaUse* use = plot_->seaUse();
    if (!unit || !use || unit->is_base || (unit->platform_domain != PlatformDomain::Surface && unit->platform_domain != PlatformDomain::Subsurface)) return;
    const auto* entry = document_->unit(selected_);
    if (!entry || ScenarioDocument::on_deck(*entry)) return;
    const SeaUse::Point ship = document_->place(*entry);
    lane_menu::add(menu, use, ship, [this] { return readSea() ? coast_.get() : nullptr; }, [this](const lane_menu::Way& way) {
        if (way.empty()) { statusBar()->showMessage("There is land between the ship and the lane. Move it closer.", 8000); return; }
        document_->pause();
        edit("", [&] { if (auto* unit = document_->unit(selected_)) scenario_shipping::set_way(*unit, way); });
        refreshUnit();
    });
}

void ScenarioEditor::showMapMenu(uint64_t id, const QPoint& at) {
    const QPointF world = plot_->worldFromGlobal(at);
    if (id) select(static_cast<uint32_t>(id));
    QMenu menu(this);
    connect(menu.addAction("Add Unit Here…"), &QAction::triggered, this, [this, world] { chooseNewUnit(true, world.x(), world.y()); });
    if (id) {
        menu.addSeparator();
        connect(menu.addAction("Draw Route"), &QAction::triggered, this, [this] { drawRoute(); });
        if (const auto unit = selectedTrack(); unit && unit->route_count)
            route_editor::addRepeatItem(menu, *unit, [this](const RoutePacket& route) { storeRoute(route); });
        addLaneItems(menu);
        if (formationAction_->isEnabled()) menu.addAction(formationAction_);
        connect(menu.addAction("Rules of Engagement…"), &QAction::triggered, this, [this] { editUnitRules(); });
        connect(menu.addAction("Copy…"), &QAction::triggered, copy_, &QAction::trigger);
        connect(menu.addAction("Delete"), &QAction::triggered, this, [this] { removeUnit(); });
    } else {
        menu.addSeparator();
        connect(menu.addAction("Show All Units"), &QAction::triggered, this, [this] { plot_->showAllUnits(); });
        if (plot_->seaUse()) {
            connect(menu.addAction("Add Shipping…"), &QAction::triggered, this, [this] { addShipping(); });
            const auto layer = [&](const char* text, const char* key, bool& shown, void (TacticalPlotWidget::*show)(bool)) {
                QAction* item = menu.addAction(text);
                item->setCheckable(true);
                item->setChecked(shown);
                connect(item, &QAction::toggled, this, [this, key, &shown, show](bool on) { shown = on; (plot_->*show)(on); ClientSettings().setValue(key, on); });
            };
            if (plot_->airUse()) connect(menu.addAction("Add Air Traffic…"), &QAction::triggered, this, [this] { addAirTraffic(); });
            layer("Airways and Airports", "map/editor_air_routes", airRoutes_, &TacticalPlotWidget::setAirRoutes);
            layer("Shipping Lanes", "map/editor_sea_lanes", lanes_, &TacticalPlotWidget::setSeaLanes);
            layer("Military Ranges and Exercise Areas", "map/editor_military_areas", ranges_, &TacticalPlotWidget::setMilitaryAreas);
        }
    }
    menu.exec(at);
}

bool ScenarioEditor::mayDiscard() {
    if (!dirty_) return true;
    const auto answer = QMessageBox::question(this, "Scenario Editor", "Save the changes to this scenario?",
        QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::Save);
    if (answer == QMessageBox::Save) return save(false);
    if (answer == QMessageBox::Discard) dirty_ = false;
    return answer == QMessageBox::Discard;
}

bool ScenarioEditor::save(bool askName) {
    const QString title = text_of(document_->root()["scenario"], "title");
    QString file = file_;
    if (askName || !file.startsWith("user/")) {
        bool ok = false;
        const QString name = QInputDialog::getText(this, "Save Scenario", "It is saved among your own scenarios. Name:", QLineEdit::Normal,
            title.isEmpty() ? "New scenario" : title, &ok).trimmed();
        if (!ok || name.isEmpty()) return false;
        file = "user/" + QString::fromStdString(ScenarioDocument::file_name(name.toStdString())) + ".json";
        if (file != file_ && scenario_files::find(dataRoot(), file.toStdString()) &&
            QMessageBox::question(this, "Save Scenario", "You already have a scenario named " + file.mid(5) + ". Replace it?") != QMessageBox::Yes) return false;
        if (name != title) edit("", [&] { document_->section("scenario")["title"] = name.toStdString(); });
    }
    try {
        document_->section("scenario")["id"] = scenario_files::utf8(scenario_files::from_utf8(file.toStdString()).stem());
        document_->save(scenario_files::folder(dataRoot(), true) / scenario_files::from_utf8(file.mid(5).toStdString()));
    } catch (const std::exception& problem) {
        QMessageBox::warning(this, "Save Scenario", QString("The scenario was not saved.\n\n%1").arg(QString::fromUtf8(problem.what())));
        return false;
    }
    file_ = file;
    dirty_ = false;
    refreshScenario();
    refreshPicture();
    setWindowModified(false);
    statusBar()->showMessage("Saved as player/scenarios/" + file.mid(5), 5000);
    emit saved(file);
    return true;
}

void ScenarioEditor::play() {
    runChecks();
    if (!valid_ || ((dirty_ || file_.isEmpty()) && !save(false))) return;
    emit playRequested(file_);
}

void ScenarioEditor::closeEvent(QCloseEvent* event) {
    if (!mayDiscard()) { event->ignore(); return; }
    QMainWindow::closeEvent(event);
}
