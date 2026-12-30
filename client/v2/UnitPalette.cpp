#include "UnitPalette.hpp"
#include "ContactSymbolRenderer.hpp"
#include "Theme.hpp"
#include "game_era.hpp"
#include <QComboBox>
#include <QDrag>
#include <QHeaderView>
#include <QLineEdit>
#include <QMimeData>
#include <QPainter>
#include <QRegularExpression>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace {
const QString Format = QStringLiteral("application/x-harpoon-platform");

class PlatformList final : public QTreeWidget {
public:
    using QTreeWidget::QTreeWidget;
protected:
    QMimeData* mimeData(const QList<QTreeWidgetItem*>& items) const override {
        auto* data = new QMimeData;
        if (!items.isEmpty()) data->setData(Format, QByteArray::number(items.front()->data(0, Qt::UserRole).toInt()));
        return data;
    }
    void startDrag(Qt::DropActions) override {
        auto* item = currentItem();
        if (!item || !item->data(0, Qt::UserRole).isValid()) return;
        auto* drag = new QDrag(this);
        drag->setMimeData(mimeData({item}));
        const QPixmap symbol = item->icon(0).pixmap(iconSize() * 1.5);
        drag->setPixmap(symbol); // Its middle is where the unit goes.
        const QSizeF size = symbol.deviceIndependentSize();
        drag->setHotSpot(QPoint(static_cast<int>(size.width() / 2.0), static_cast<int>(size.height() / 2.0)));
        drag->exec(Qt::CopyAction);
    }
};

QIcon icon(const scenario_files::Platform& platform, const QString& side) {
    const auto who = side == "BLUE" ? ContactAffiliation::Friendly : side == "RED" ? ContactAffiliation::Hostile : ContactAffiliation::Neutral;
    QPixmap picture(72, 72);
    picture.fill(Qt::transparent);
    QPainter painter(&picture);
    painter.setRenderHint(QPainter::Antialiasing);
    draw2525ContactSymbol(painter, QPointF(36, 36), 30.0, fill2525(who), who, platform.domain, platform.symbol);
    return QIcon(picture);
}
}

UnitPalette::UnitPalette(QWidget* parent) : QWidget(parent) {
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(6, 6, 6, 6);
    side_ = new QComboBox(this);
    for (const char* side : {"BLUE", "RED", "NEUTRAL"}) side_->addItem(side, QString(side));
    side_->setToolTip("The side that new units belong to");
    era_ = new QComboBox(this);
    era_->addItem("All eras", QString());
    for (const auto& era : game_era::ERAS) era_->addItem(era.name, QString(era.name));
    era_->setToolTip("Classes without an era are always shown");
    words_ = new QLineEdit(this);
    words_->setPlaceholderText("Name, type, country or era");
    words_->setClearButtonEnabled(true);
    list_ = new PlatformList(this);
    list_->setHeaderHidden(true);
    list_->setIconSize(QSize(26, 26));
    list_->setIndentation(10);
    list_->setDragEnabled(true);
    list_->setDragDropMode(QAbstractItemView::DragOnly);
    list_->setSelectionMode(QAbstractItemView::SingleSelection);
    list_->setExpandsOnDoubleClick(false);
    list_->setToolTip("Drag a unit onto the map. Drop an aircraft on a ship or base of its side to put it aboard.\n"
                      "Double-click, then click the map: hold Shift to place several.");
    layout->addWidget(side_);
    layout->addWidget(era_);
    layout->addWidget(words_);
    layout->addWidget(list_, 1);
    connect(side_, qOverload<int>(&QComboBox::currentIndexChanged), this, [this] { fill(); });
    connect(era_, qOverload<int>(&QComboBox::currentIndexChanged), this, [this] { fill(); });
    connect(words_, &QLineEdit::textChanged, this, [this] { fill(); });
    const auto place = [this](QTreeWidgetItem* item) {
        if (item && item->data(0, Qt::UserRole).isValid()) emit placeRequested(item->data(0, Qt::UserRole).toInt());
        else if (item) item->setExpanded(!item->isExpanded());
    };
    connect(list_, &QTreeWidget::itemDoubleClicked, this, place);
    connect(words_, &QLineEdit::returnPressed, this, [this, place] { place(list_->currentItem()); });
}

QString UnitPalette::side() const { return side_->currentData().toString(); }
void UnitPalette::find(const QString& words) { words_->setText(words); }

void UnitPalette::setPlatforms(const std::map<int, scenario_files::Platform>& platforms) {
    platforms_ = platforms;
    fill();
}

std::optional<int> UnitPalette::platformIn(const QMimeData* data) {
    if (!data || !data->hasFormat(Format)) return std::nullopt;
    bool ok = false;
    const int id = data->data(Format).toInt(&ok);
    return ok ? std::optional(id) : std::nullopt;
}

void UnitPalette::fill() {
    const QVariant chosen = list_->currentItem() ? list_->currentItem()->data(0, Qt::UserRole) : QVariant();
    std::map<QString, bool> closed;
    for (int i = 0; i < list_->topLevelItemCount(); ++i) closed[list_->topLevelItem(i)->data(0, Qt::UserRole + 1).toString()] = !list_->topLevelItem(i)->isExpanded();
    list_->clear();
    const auto civil = [](const scenario_files::Platform& p) { return p.country.starts_with("Civilian"); };
    struct Group { const char* name; PlatformDomain domain; bool civil; };
    for (const Group& group : {Group{"Warships", PlatformDomain::Surface, false}, Group{"Civilian Ships", PlatformDomain::Surface, true}, Group{"Submarines", PlatformDomain::Subsurface, false},
                               Group{"Aircraft", PlatformDomain::Air, false}, Group{"Civilian Aircraft", PlatformDomain::Air, true}, Group{"Air Bases", PlatformDomain::Land, false}}) {
        QList<QTreeWidgetItem*> items;
        for (const auto& [id, p] : platforms_) {
            if (p.domain != group.domain || ((p.domain == PlatformDomain::Surface || p.domain == PlatformDomain::Air) && civil(p) != group.civil)) continue;
            const QString name = QString::fromStdString(p.name), type = QString::fromStdString(p.type).replace('_', ' '), country = QString::fromStdString(p.country), era = QString::fromStdString(p.era);
            if (!game_era::shows(era_->currentData().toString().toStdString(), p.era)) continue;
            const QString all = name + ' ' + type + ' ' + country + ' ' + era + ' ' + group.name;
            const QStringList words = words_->text().split(' ', Qt::SkipEmptyParts);
            if (!std::all_of(words.begin(), words.end(), [&](const QString& word) { return all.contains(word, Qt::CaseInsensitive); })) continue;
            auto* item = new QTreeWidgetItem({name});
            item->setIcon(0, icon(p, side()));
            item->setData(0, Qt::UserRole, id);
            item->setToolTip(0, QStringList{name, type, country, era}.filter(QRegularExpression("\\S")).join("\n"));
            items.append(item);
        }
        if (items.isEmpty()) continue;
        std::sort(items.begin(), items.end(), [](const auto* a, const auto* b) { return a->text(0).localeAwareCompare(b->text(0)) < 0; });
        auto* head = new QTreeWidgetItem({QString("%1 (%2)").arg(group.name).arg(items.size())});
        head->setData(0, Qt::UserRole + 1, group.name);
        head->setFlags(Qt::ItemIsEnabled);
        QFont bold = font();
        bold.setBold(true);
        head->setFont(0, bold);
        head->addChildren(items);
        list_->addTopLevelItem(head);
        head->setExpanded(!words_->text().isEmpty() || !closed[group.name]);
        for (auto* item : items) if (item->data(0, Qt::UserRole) == chosen) list_->setCurrentItem(item);
    }
    if (!list_->currentItem() && list_->topLevelItemCount()) list_->setCurrentItem(list_->topLevelItem(0)->child(0));
}
