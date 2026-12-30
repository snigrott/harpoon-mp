#include "FormationEditor.hpp"
#include "CellField.hpp"
#include "ClassicSymbols.hpp"
#include "Theme.hpp"

#include <QAbstractItemView>
#include <QCheckBox>
#include <QComboBox>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QTableWidget>
#include <QVBoxLayout>

namespace {
constexpr double NearNm = 40.0; // Who is offered when nobody was selected.
const char* const Rings[] = {"Main body", "Air defense", "Anti-submarine", "Picket"};
bool can_join(const TrackState& t) { return t.solution == ContactSolution::Exact && !t.is_missile && !t.is_base && !t.abandoned; }
}

class FormationGrid final : public QWidget {
public:
    explicit FormationGrid(FormationEditor* editor) : QWidget(editor), editor_(editor) {
        setMinimumSize(420, 420);
        setToolTip("Drag a unit to its place, or select it in the list and click here.");
    }
    double ring_nm = 4.0;

protected:
    // Up is the guide's bow, or north.
    double scale() const { return (std::min(width(), height()) / 2.0 - 22.0) / (4.0 * ring_nm); }
    QPointF at(const formation::Place& p) const {
        const double a = p.deg * 3.14159265358979323846 / 180.0;
        return QRectF(rect()).center() + QPointF(std::sin(a), -std::cos(a)) * p.nm * scale();
    }
    formation::Place from(const QPointF& point) const {
        const QPointF d = (point - QRectF(rect()).center()) / scale();
        return formation::place(d.x(), -d.y(), 0.0, false);
    }
    uint64_t hit(const QPointF& point) const {
        uint64_t found = 0;
        double best = 16.0;
        for (const auto& [id, member] : editor_->members_)
            if (const double off = QLineF(at(editor_->shownPlace(member)), point).length(); off < best) { best = off; found = id; }
        return found;
    }

    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const bool classic = theme::current().classic;
        const QColor sea = classic ? QColor(0, 255, 255) : theme::current().field, ink = theme::current().text;
        const QColor own = classic ? theme::current().friendly : theme::current().listFriendly;
        p.fillRect(rect(), sea);
        const QPointF middle = QRectF(rect()).center();
        QColor faint = ink;
        faint.setAlpha(90);
        const double outer = 4.0 * ring_nm * scale();
        p.setPen(QPen(faint, 1.0));
        for (int i = 1; i <= 4; ++i) p.drawEllipse(middle, i * ring_nm * scale(), i * ring_nm * scale());
        for (int deg = 0; deg < 360; deg += 30) p.drawLine(at({ring_nm, double(deg)}), at({4.0 * ring_nm, double(deg)}));
        const QFontMetricsF metrics(p.font());
        QList<QRectF> taken;
        const auto write = [&](QPointF at, const QString& text, const QColor& color) { chart_text::draw(p, at, text, color, sea); };
        const auto centered = [&](double y, const QString& text) {
            const double wide = metrics.horizontalAdvance(text);
            write({middle.x() - wide / 2.0, y}, text, ink);
            taken.append(QRectF(middle.x() - wide / 2.0, y - metrics.ascent(), wide, metrics.height()));
        };
        for (int i = 0; i < 4; ++i) centered(middle.y() + (i + 1) * ring_nm * scale() - 5.0, QString("%1, %2 nm").arg(Rings[i]).arg((i + 1) * ring_nm));
        centered(middle.y() - outer - 7.0, editor_->relative() ? "Ahead" : "North");
        if (!editor_->guide_) return;
        const TrackState& guide = *editor_->guide_;
        const auto symbol = [&](const QPointF& where, const TrackState& t, const QColor& color) {
            classic_symbols::draw(p, where, color, t.is_submarine ? PlatformDomain::Subsurface : t.is_aircraft ? PlatformDomain::Air : PlatformDomain::Surface, t.symbol, false, false,
                                  t.heading_deg - (editor_->relative() ? guide.heading_deg : 0.0f));
        };
        const uint64_t selected = editor_->selected();
        for (const auto& [id, member] : editor_->members_) {
            const QPointF place = at(editor_->shownPlace(member)), now = at(formation::now(member.unit, guide, editor_->relative()));
            if (QLineF(place, now).length() > 6.0) { // Under way to its place.
                p.setPen(QPen(faint, 1.2, Qt::DashLine));
                p.drawLine(now, place);
                p.setBrush(Qt::NoBrush);
                p.drawEllipse(now, 4.0, 4.0);
            }
            symbol(place, member.unit, own);
            p.setBrush(Qt::NoBrush);
            if (id == selected) { p.setPen(QPen(ink, 1.2)); p.drawRect(QRectF(place.x() - 14, place.y() - 13, 28, 24)); }
            // Beside the symbol, or where no other name is.
            const QString name = QString::fromUtf8(member.unit.label);
            const double wide = metrics.horizontalAdvance(name);
            QPointF beside = place + QPointF(17, 5);
            for (const QPointF& off : {QPointF(17, 5), QPointF(-17 - wide, 5), QPointF(17, 5 - metrics.height()), QPointF(17, 5 + metrics.height()),
                                       QPointF(-17 - wide, 5 - metrics.height()), QPointF(-17 - wide, 5 + metrics.height())})
                if (chart_text::take(taken, QRectF(place.x() + off.x(), place.y() + off.y() - metrics.ascent(), wide, metrics.height()))) { beside = place + off; break; }
            write(beside, name, member.wanted ? theme::current().warning : ink);
        }
        symbol(middle, guide, own);
        p.setPen(QPen(ink, 1.6));
        p.drawLine(middle + QPointF(-12, 11), middle + QPointF(12, 11));
    }
    void mousePressEvent(QMouseEvent* e) override {
        if (e->button() != Qt::LeftButton) return;
        if (const uint64_t id = hit(e->position())) { editor_->select(id); dragged_ = id; pressed_ = e->position(); }
        else if (const uint64_t chosen = editor_->selected()) editor_->place(chosen, from(e->position()));
    }
    void mouseMoveEvent(QMouseEvent* e) override {
        if (dragged_ && QLineF(pressed_, e->position()).length() > 4.0) { pressed_ = QPointF(-1e6, -1e6); editor_->place(dragged_, from(e->position())); }
    }
    void mouseReleaseEvent(QMouseEvent*) override { dragged_ = 0; }

private:
    FormationEditor* editor_;
    uint64_t dragged_{0};
    QPointF pressed_;
};

FormationEditor::FormationEditor(Send send, QWidget* parent, bool planning) : QDialog(parent), send_(std::move(send)), planning_(planning) {
    setWindowTitle("Formation Editor");
    resize(860, 560);
    auto* row = new QHBoxLayout(this);
    grid_ = new FormationGrid(this);
    row->addWidget(grid_, 3);
    auto* side = new QVBoxLayout;
    row->addLayout(side, 2);
    auto* choices = new QGridLayout;
    side->addLayout(choices);
    guides_ = new QComboBox(this);
    guides_->setToolTip("The unit the others keep station on. Give it the course and speed for all.");
    choices->addWidget(new QLabel("Guide", this), 0, 0);
    choices->addWidget(guides_, 0, 1);
    scale_ = new QComboBox(this);
    for (const double nm : {0.5, 1.0, 2.0, 4.0, 8.0, 12.0}) scale_->addItem(QString("%1 nm").arg(nm), nm);
    scale_->setCurrentIndex(3);
    choices->addWidget(new QLabel("Between rings", this), 1, 0);
    choices->addWidget(scale_, 1, 1);
    choices->setColumnStretch(1, 1);
    turns_ = new QCheckBox("Stations turn with the guide", this);
    turns_->setChecked(true);
    turns_->setToolTip("On: a place ahead stays ahead when the guide turns. Off: a place to the north stays to the north, for a threat from one direction.");
    side->addWidget(turns_);
    if (planning_) {
        inPlace_ = new QCheckBox("Start in their places", this);
        inPlace_->setChecked(true);
        inPlace_->setToolTip("On: Apply also puts them there, on the guide's course and at its speed. Off: they stay where they are and go there when the game starts.");
        side->addWidget(inPlace_);
        connect(inPlace_, &QCheckBox::clicked, this, [this] { refresh(); });
    }
    auto* screenRow = new QHBoxLayout;
    side->addLayout(screenRow);
    screen_ = new QPushButton("Form a Screen", this);
    screen_->setAutoDefault(false);
    screen_->setToolTip("Proposes a place for every ship by its type: carriers, battleships and auxiliaries in the main body, cruisers and\n"
        "destroyers around it, frigates and smaller ships ahead against submarines, own submarines farthest ahead.\nNothing is ordered yet, and you can still move them.");
    facing_ = new QSpinBox(this);
    facing_->setRange(0, 359);
    facing_->setWrapping(true);
    facing_->setSingleStep(15);
    facing_->setSuffix("°");
    facing_->setToolTip("Where the threat is, counted as the stations are: from the guide's bow, or from north");
    screenRow->addWidget(screen_, 1);
    screenRow->addWidget(new QLabel("facing", this));
    screenRow->addWidget(facing_);
    connect(screen_, &QPushButton::clicked, this, [this] { formScreen(); });
    table_ = new QTableWidget(0, 3, this);
    table_->setHorizontalHeaderLabels({"Unit", "Station", "Status"});
    table_->verticalHeader()->setVisible(false);
    table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table_->setSelectionBehavior(QAbstractItemView::SelectRows);
    table_->setSelectionMode(QAbstractItemView::SingleSelection);
    table_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    table_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    table_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    side->addWidget(table_, 1);
    note_ = new QLabel(this);
    note_->setWordWrap(true);
    side->addWidget(note_);
    auto* buttons = new QHBoxLayout;
    side->addLayout(buttons);
    execute_ = new QPushButton("Execute", this);
    execute_->setToolTip("Order the units that were moved to their places");
    if (planning_) { execute_->setText("Apply"); execute_->setToolTip("Put these places into the scenario"); }
    leave_ = new QPushButton("Leave Formation", this);
    leave_->setToolTip("The selected unit stops keeping station and holds its course");
    auto* close = new QPushButton("Close", this);
    for (QPushButton* button : {execute_, leave_, close}) { button->setAutoDefault(false); buttons->addWidget(button); }

    connect(guides_, qOverload<int>(&QComboBox::activated), this, [this](int i) { setGuide(guides_->itemData(i).toULongLong()); });
    connect(scale_, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int) { grid_->ring_nm = scale_->currentData().toDouble(); grid_->update(); });
    connect(scale_, qOverload<int>(&QComboBox::activated), this, [this](int) { ownScale_ = true; });
    connect(turns_, &QCheckBox::clicked, this, [this](bool on) { // Nobody moves: the same places are counted the other way.
        if (guide_) for (auto& [id, member] : members_) {
            if (member.wanted) member.wanted = formation::recount(*member.wanted, guide_->heading_deg, on);
            else if (formation::keeps_station(member.unit, guideId_)) member.wanted = formation::recount({member.unit.follow_nm, member.unit.station_deg}, guide_->heading_deg, on);
        }
        if (guide_) facing_->setValue(static_cast<int>(formation::recount({1.0, static_cast<double>(facing_->value())}, guide_->heading_deg, on).deg));
        refresh();
    });
    connect(table_, &QTableWidget::itemSelectionChanged, this, [this] { if (!filling_) { leave_->setEnabled(canCommand_ && selected()); grid_->update(); } });
    connect(execute_, &QPushButton::clicked, this, [this] { execute(); });
    connect(leave_, &QPushButton::clicked, this, [this] { leave(); });
    connect(close, &QPushButton::clicked, this, &QDialog::close);
}

bool FormationEditor::relative() const { return turns_->isChecked(); }
bool FormationEditor::startsInPlace() const { return inPlace_ && inPlace_->isChecked(); }

double FormationEditor::off(const Member& member) const {
    if (!guide_) return 0.0;
    const auto place = shownPlace(member), now = formation::now(member.unit, *guide_, relative());
    const double turn = (place.deg - now.deg) * 3.14159265358979323846 / 180.0;
    return std::sqrt(std::max(0.0, place.nm * place.nm + now.nm * now.nm - 2.0 * place.nm * now.nm * std::cos(turn)));
}

// Moved here, or in a scenario not yet where it is to start.
bool FormationEditor::pending(const Member& member) const {
    return member.wanted || (startsInPlace() && formation::keeps_station(member.unit, guideId_) && off(member) >= 0.5);
}

formation::Place FormationEditor::shownPlace(const Member& member) const {
    if (member.wanted) return *member.wanted;
    if (!guide_) return {};
    if (formation::keeps_station(member.unit, guideId_)) {
        const formation::Place ordered{member.unit.follow_nm, member.unit.station_deg};
        const bool turning = member.unit.station == Station::Relative;
        return turning == relative() ? ordered : formation::recount(ordered, guide_->heading_deg, relative());
    }
    return formation::now(member.unit, *guide_, relative());
}

uint64_t FormationEditor::selected() const {
    const auto* item = table_->selectedItems().isEmpty() ? nullptr : table_->item(table_->currentRow(), 0);
    return item ? item->data(Qt::UserRole).toULongLong() : 0;
}

void FormationEditor::select(uint64_t id) {
    for (int row = 0; row < table_->rowCount(); ++row)
        if (table_->item(row, 0)->data(Qt::UserRole).toULongLong() == id) table_->selectRow(row);
}

void FormationEditor::open(const SnapshotPacket& snapshot, uint64_t guide, const std::vector<uint64_t>& units, bool canCommand) {
    chosen_ = units;
    snapshot_ = snapshot;
    // A unit that keeps station already: show the formation it belongs to.
    for (size_t i = 0; i < snapshot.track_count; ++i) {
        const TrackState& t = snapshot.tracks[i];
        if (t.id != guide || !can_join(t) || t.station == Station::AnySide || t.follow_count != 1) continue;
        turns_->setChecked(t.station == Station::Relative);
        guide = t.follow[0];
        break;
    }
    setGuide(guide);
    update(snapshot, canCommand);
    // The rings reach as far as the farthest unit.
    double farthest = 0.0;
    for (const auto& [id, member] : members_) farthest = std::max(farthest, shownPlace(member).nm);
    int wide = 3;
    while (wide + 1 < scale_->count() && farthest > 4.0 * scale_->itemData(wide).toDouble()) ++wide;
    scale_->setCurrentIndex(wide);
    show();
    raise();
    activateWindow();
}

void FormationEditor::setGuide(uint64_t id) {
    guideId_ = id;
    members_.clear();
    screened_.clear();
    update(snapshot_, canCommand_);
}

void FormationEditor::update(const SnapshotPacket& snapshot, bool canCommand) {
    snapshot_ = snapshot;
    canCommand_ = canCommand;
    guide_.reset();
    std::vector<const TrackState*> own;
    for (size_t i = 0; i < snapshot.track_count; ++i) {
        if (!can_join(snapshot.tracks[i])) continue;
        own.push_back(&snapshot.tracks[i]);
        if (snapshot.tracks[i].id == guideId_) guide_ = snapshot.tracks[i];
    }
    std::map<uint64_t, Member> next;
    for (const TrackState* t : own) {
        if (!guide_ || t->id == guideId_) continue;
        const bool chosen = std::find(chosen_.begin(), chosen_.end(), t->id) != chosen_.end();
        const bool close = std::hypot(t->x_nm - guide_->x_nm, t->y_nm - guide_->y_nm) <= NearNm;
        if (!chosen && !formation::keeps_station(*t, guideId_) && !(chosen_.empty() && close)) continue;
        const auto before = members_.find(t->id);
        next[t->id] = {*t, before != members_.end() ? before->second.wanted : std::nullopt};
    }
    members_ = std::move(next);

    if (!guides_->view()->isVisible()) {
        const QSignalBlocker blocker(guides_);
        guides_->clear();
        for (const TrackState* t : own) {
            guides_->addItem(QString::fromUtf8(t->label), QVariant::fromValue<qulonglong>(t->id));
            if (t->id == guideId_) guides_->setCurrentIndex(guides_->count() - 1);
        }
    }
    refresh();
}

void FormationEditor::refresh() {
    const uint64_t kept = selected();
    filling_ = true;
    table_->setRowCount(static_cast<int>(members_.size()));
    int row = 0, moved = 0;
    for (const auto& [id, member] : members_) {
        const formation::Place place = shownPlace(member);
        const bool ordered = formation::keeps_station(member.unit, guideId_);
        const double away = off(member);
        const QString status = member.wanted ? planning_ ? "Not applied yet" : "Not ordered yet" : !ordered ? "No station" : away < 0.5 ? "In station" : QString("%1 nm off").arg(away, 0, 'f', 1);
        const QString cells[] = {QString::fromUtf8(member.unit.label), QString("%1 nm, %2°").arg(place.nm, 0, 'f', 1).arg(place.deg, 3, 'f', 0, QChar('0')), status};
        for (int column = 0; column < 3; ++column) {
            auto* item = table_->item(row, column);
            if (!item) table_->setItem(row, column, item = new QTableWidgetItem);
            item->setText(cells[column]);
            item->setData(Qt::UserRole, QVariant::fromValue<qulonglong>(id));
        }
        moved += pending(member) ? 1 : 0;
        ++row;
    }
    if (kept) select(kept);
    filling_ = false;
    execute_->setEnabled(canCommand_ && moved > 0);
    if (!moved) screened_.clear();
    screen_->setEnabled(canCommand_ && guide_ && std::any_of(members_.begin(), members_.end(), [](const auto& m) { return formation::screens(m.second.unit); }));
    leave_->setEnabled(canCommand_ && selected());
    const TrackState* slowest = formation::slowest(snapshot_, guideId_);
    const QString pace = slowest ? QString(" %1 is the slowest escort: %2 kt at most, and less while somebody is out of station.")
        .arg(QString::fromUtf8(slowest->label)).arg(slowest->speed_limit_kts, 0, 'f', 0) : QString();
    note_->setText(!guide_ ? "Choose a guide." : members_.empty() ? planning_ ? "No other unit of this side is within 40 nm of the guide." : "No own unit is near the guide. Select units on the map with a box first."
        : moved ? QString(!planning_ ? "%1 to be ordered. Execute sends them to their places." : startsInPlace() ? "%1 to be changed. Apply puts them in their places."
            : "%1 to be changed. After Apply they go to their places when the game starts.").arg(moved)
        : planning_ ? "Give the guide a course, speed and route on the map. The others come along." + pace
        : (guide_->speed_kts < 1.0f ? QString("The guide lies still. Order its course and speed as usual; the others come along.")
            : QString("The guide steers %1° at %2 kt.").arg(guide_->heading_deg, 3, 'f', 0, QChar('0')).arg(guide_->speed_kts, 0, 'f', 0)) + pace);
    if (!screened_.isEmpty()) note_->setText(screened_ + " " + note_->text());
    grid_->update();
}

// Only proposed: Execute orders it.
void FormationEditor::formScreen() {
    if (!guide_) return;
    std::vector<const TrackState*> units;
    for (const auto& [id, member] : members_) units.push_back(&member.unit);
    int ring = ownScale_ ? scale_->currentIndex() : scale_->findData(4.0);
    std::vector<formation::Post> posts;
    for (;; ++ring) { // Wide enough for ships to keep a mile between them.
        posts = formation::screen(units, *guide_, scale_->itemData(ring).toDouble(), facing_->value(), relative());
        if (formation::closest(posts) >= 1.0 || ring + 1 >= scale_->count()) break;
    }
    scale_->setCurrentIndex(ring);
    int count[formation::ROLES]{};
    for (const auto& post : posts) { ++count[static_cast<size_t>(post.role)]; members_[post.id].wanted = post.place; }
    QStringList parts;
    for (size_t i = 0; i < formation::ROLES; ++i) if (count[i]) parts << QString("%1 %2").arg(QString(Rings[i]).toLower()).arg(count[i]);
    screened_ = "Screen: " + parts.join(", ") + (posts.size() < members_.size() ? ". Aircraft, unmanned vehicles and disabled ships are left out." : ".");
    refresh();
}

void FormationEditor::place(uint64_t id, const formation::Place& p) {
    if (const auto member = members_.find(id); member != members_.end()) member->second.wanted = p;
    refresh();
}

void FormationEditor::execute() {
    if (!guide_ || !canCommand_) return;
    // A guide cannot follow one of its own escorts.
    for (size_t i = 0; i < guide_->follow_count; ++i)
        if (members_.contains(guide_->follow[i])) { send_(formation::order(*guide_, 0, {}, true)); break; }
    for (auto& [id, member] : members_)
        if (const auto wanted = shownPlace(member); pending(member) && send_(formation::order(member.unit, guideId_, wanted, relative()))) {
            member.unit.follow_count = 1; member.unit.follow[0] = guideId_; // Until the server confirms it.
            member.unit.follow_nm = static_cast<float>(wanted.nm);
            member.unit.station_deg = static_cast<float>(wanted.deg);
            member.unit.station = relative() ? Station::Relative : Station::True;
            member.wanted.reset();
        }
    refresh();
}

void FormationEditor::leave() {
    const auto member = members_.find(selected());
    if (member == members_.end() || !canCommand_) return;
    member->second.wanted.reset();
    if (member->second.unit.follow_count) send_(formation::order(member->second.unit, 0, {}, true));
    refresh();
}
