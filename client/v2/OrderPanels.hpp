#pragma once

#include "game_doctrine.hpp"
#include "game_strategy.hpp"
#include "DoctrineEditor.hpp"
#include <QAbstractItemView>
#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>
#include <QWidget>
#include <array>
#include <cmath>

// Rules of engagement (GR-029): one row for each setting. Used on the unit card, in
// the orders window and in the scenario editor.
class RulesPanel final : public QWidget {
    Q_OBJECT
public:
    explicit RulesPanel(QWidget* parent = nullptr) : QWidget(parent) {
        auto* grid = new QGridLayout(this);
        grid->setContentsMargins(0, 0, 0, 0);
        preset_ = new QComboBox(this);
        for (const auto& preset : game_doctrine::presets()) {
            preset_->addItem(preset.label);
            preset_->setItemData(preset_->count() - 1, preset.summary, Qt::ToolTipRole);
        }
        preset_->addItem("Custom");
        preset_->setToolTip("Sets weapon control, return fire and missile defense together. Everything can still be changed below.");
        grid->addWidget(new QLabel("Preset", this), 0, 0);
        grid->addWidget(preset_, 0, 1, 1, 2);
        presetText_ = new QLabel(this);
        presetText_->setWordWrap(true);
        grid->addWidget(presetText_, 1, 0, 1, 3);
        int row = 2;
        std::string group;
        for (size_t i = 0; i < DOCTRINE_FIELDS; ++i) {
            const auto& field = game_doctrine::fields()[i];
            if (group != field.group) {
                group = field.group;
                grid->addWidget(new QLabel(QString("<b>%1</b>").arg(field.group), this), row++, 0, 1, 3);
            }
            auto* value = value_[i] = new QComboBox(this);
            for (int v = field.min; v <= field.max; v += field.step)
                value->addItem(QString::fromStdString(game_doctrine::text(static_cast<DoctrineField>(i), static_cast<uint8_t>(v))), v);
            auto* own = own_[i] = new QCheckBox("Own", this);
            own->setToolTip("On: this unit keeps its own setting. Off: it follows the side.");
            grid->addWidget(new QLabel(field.label, this), row, 0);
            grid->addWidget(value, row, 1);
            grid->addWidget(own, row++, 2);
            connect(value, qOverload<int>(&QComboBox::currentIndexChanged), this, [this, i](int) { emit edited(1u << i, 0); });
            connect(own, &QCheckBox::toggled, this, [this, i](bool on) { emit edited(on ? 1u << i : 0, on ? 0 : 1u << i); });
        }
        reset_ = new QPushButton("Follow the Side in Everything", this);
        grid->addWidget(reset_, row++, 0, 1, 3);
        grid->setRowStretch(row, 1);
        connect(reset_, &QPushButton::clicked, this, [this] { emit edited(0, (1u << DOCTRINE_FIELDS) - 1); });
        connect(preset_, qOverload<int>(&QComboBox::activated), this, [this](int index) {
            if (index >= static_cast<int>(game_doctrine::presets().size())) return;
            Doctrine wanted = values();
            game_doctrine::apply(wanted, game_doctrine::presets()[static_cast<size_t>(index)]);
            uint32_t fields = 0;
            for (const auto field : game_doctrine::PRESET_FIELDS) {
                fields |= doctrine_bit(field);
                auto* box = value_[static_cast<size_t>(field)];
                const QSignalBlocker quiet(box);
                box->setCurrentIndex(box->findData(int(wanted[field])));
            }
            describePreset();
            emit edited(fields, 0);
        });
    }

    QComboBox* value(DoctrineField field) const { return value_[static_cast<size_t>(field)]; }
    Doctrine values() const {
        Doctrine d;
        for (size_t i = 0; i < DOCTRINE_FIELDS; ++i) d.value[i] = static_cast<uint8_t>(value_[i]->currentData().toInt());
        return d;
    }
    // unit: these belong to one unit, which may follow its side instead.
    void display(const Doctrine& d, uint32_t own, bool unit) {
        for (size_t i = 0; i < DOCTRINE_FIELDS; ++i) {
            own_[i]->setVisible(unit);
            if (value_[i]->view()->isVisible()) continue;
            const QSignalBlocker quietValue(value_[i]), quietOwn(own_[i]);
            value_[i]->setCurrentIndex(value_[i]->findData(int(d.value[i])));
            own_[i]->setChecked((own >> i) & 1u);
        }
        reset_->setVisible(unit);
        reset_->setEnabled(own != 0);
        if (!preset_->view()->isVisible()) describePreset();
    }

signals:
    void edited(uint32_t set, uint32_t reset);

private:
    void describePreset() {
        const int match = game_doctrine::preset_of(values());
        const QSignalBlocker quiet(preset_);
        preset_->setCurrentIndex(match < 0 ? preset_->count() - 1 : match);
        presetText_->setText(match < 0 ? "Settings of your own." : game_doctrine::presets()[static_cast<size_t>(match)].summary);
    }
    QComboBox* preset_{nullptr};
    QLabel* presetText_{nullptr};
    std::array<QComboBox*, DOCTRINE_FIELDS> value_{};
    std::array<QCheckBox*, DOCTRINE_FIELDS> own_{};
    QPushButton* reset_{nullptr};
};

// Doctrine (GR-038): what a side is to do and where. Offers the doctrines this
// computer knows, and shows orders that use another one as they are.
class StrategyPanel final : public QWidget {
    Q_OBJECT
public:
    explicit StrategyPanel(QWidget* parent = nullptr) : QWidget(parent) {
        form_ = new QFormLayout(this);
        form_->setContentsMargins(0, 0, 0, 0);
        auto* choice = new QHBoxLayout;
        type_ = new QComboBox(this);
        auto* define = new QPushButton("Define…", this);
        define->setToolTip("Look at how each doctrine works, or make your own");
        choice->addWidget(type_, 1);
        choice->addWidget(define);
        form_->addRow("Doctrine", choice);
        summary_ = new QLabel(this);
        summary_->setWordWrap(true);
        summary_->setMinimumHeight(summary_->fontMetrics().height() * 6); // The rows below stay where they are.
        summary_->setAlignment(Qt::AlignTop);
        form_->addRow(summary_);
        for (int i : {0, 1}) {
            auto* row = pointRow_[i] = new QWidget(this);
            auto* box = new QHBoxLayout(row);
            box->setContentsMargins(0, 0, 0, 0);
            pointText_[i] = new QLabel(row);
            pick_[i] = new QPushButton("Pick on Map", row);
            box->addWidget(pointText_[i], 1);
            box->addWidget(pick_[i]);
            pointName_[i] = new QLabel(this);
            form_->addRow(pointName_[i], row);
            connect(pick_[i], &QPushButton::clicked, this, [this, i] { emit pickRequested(i); });
        }
        const auto number = [this](float low, float high) {
            auto* spin = new QDoubleSpinBox(this);
            spin->setRange(low, high); spin->setDecimals(0); spin->setSuffix(" nm"); spin->setKeyboardTracking(false);
            return spin;
        };
        radius_ = number(game_strategy::MIN_RADIUS_NM, game_strategy::MAX_RADIUS_NM);
        radiusName_ = new QLabel(this);
        form_->addRow(radiusName_, radius_);
        pursuit_ = number(0.0f, game_strategy::MAX_PURSUIT_NM);
        pursuit_->setToolTip("How far outside the area contacts are still looked at and followed. The dashed line on the map.");
        pursuitName_ = new QLabel("Follow beyond it", this);
        form_->addRow(pursuitName_, pursuit_);
        connect(type_, qOverload<int>(&QComboBox::activated), this, [this](int index) {
            const auto* chosen = DoctrineStore::instance().catalog().find(type_->itemData(index).toString().toStdString());
            if (!chosen) return; // The one already in use, which is not known here.
            const bool placed = game_strategy::bounded(strategy_);
            strategy_.style = chosen->style;
            strategy_.radius_nm = chosen->radius_nm; strategy_.pursuit_nm = chosen->pursuit_nm;
            // Something to see at once; the points can then be moved.
            if (!placed) { strategy_.x_nm = static_cast<float>(suggestion_.x()); strategy_.y_nm = static_cast<float>(suggestion_.y()); }
            complete();
            refresh();
            emit edited();
        });
        connect(define, &QPushButton::clicked, this, [this] { DoctrineEditor(strategy_.style.key, window()).exec(); });
        connect(&DoctrineStore::instance(), &DoctrineStore::changed, this, [this] { refresh(); });
        connect(&DoctrineStore::instance(), &DoctrineStore::replaced, this, [this](const DoctrineStyle& before, const DoctrineStyle& after) {
            if (!(strategy_.style == before)) return;
            strategy_.style = after;
            complete();
            refresh();
            emit edited();
        });
        connect(radius_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this](double v) { strategy_.radius_nm = static_cast<float>(v); emit edited(); });
        connect(pursuit_, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this](double v) { strategy_.pursuit_nm = static_cast<float>(v); emit edited(); });
        refresh();
    }

    const Strategy& strategy() const { return strategy_; }
    void display(const Strategy& s) {
        if (strategy_ == s) return;
        strategy_ = s;
        refresh();
    }
    void suggest(const QPointF& worldNm) { suggestion_ = worldNm; } // Where a new area starts out.
    void setPoint(int which, double x, double y) {
        (which ? strategy_.to_x_nm : strategy_.x_nm) = static_cast<float>(x);
        (which ? strategy_.to_y_nm : strategy_.y_nm) = static_cast<float>(y);
        refresh();
        emit edited();
    }
    static QString pointName(DoctrineShape shape, int which) { return which ? game_strategy::shape_info(shape).to : game_strategy::shape_info(shape).point; }

signals:
    void edited();
    void pickRequested(int which); // 0 or 1.

private:
    void complete() { // A second point, where the shape needs one and there is none.
        if (game_strategy::shape_info(strategy_.style.shape).to[0] && game_strategy::line_radius_nm(strategy_) < 5.0) {
            strategy_.to_x_nm = strategy_.x_nm + 20.0f; strategy_.to_y_nm = strategy_.y_nm;
        }
    }
    void refresh() {
        const auto& catalog = DoctrineStore::instance().catalog();
        const auto& style = strategy_.style;
        const auto& shape = game_strategy::shape_info(style.shape);
        const QSignalBlocker a(type_), b(radius_), c(pursuit_);
        type_->clear();
        const game_strategy::Definition* known = nullptr;
        for (const auto& d : catalog.list) {
            type_->addItem(QString::fromUtf8(d.style.name) + (d.user ? "  (mine)" : ""), QString(d.style.key));
            type_->setItemData(type_->count() - 1, QString::fromStdString(d.summary), Qt::ToolTipRole);
            if (d.style == style) { known = &d; type_->setCurrentIndex(type_->count() - 1); }
        }
        if (!known) { // From a scenario or another computer.
            type_->addItem(QString::fromUtf8(style.name) + "  (from the scenario)", QString());
            type_->setCurrentIndex(type_->count() - 1);
        }
        const QString summary = known ? QString::fromStdString(known->summary) : QString();
        summary_->setText((summary.isEmpty() ? QString() : summary + "\n\n") + QString::fromStdString(game_strategy::explain(style)));
        radius_->setValue(strategy_.radius_nm);
        pursuit_->setValue(strategy_.pursuit_nm);
        const float xs[] = {strategy_.x_nm, strategy_.to_x_nm}, ys[] = {strategy_.y_nm, strategy_.to_y_nm};
        for (int i : {0, 1}) {
            const QString name = pointName(style.shape, i);
            pointName_[i]->setText(name);
            pointName_[i]->setVisible(!name.isEmpty());
            pointRow_[i]->setVisible(!name.isEmpty());
            pointText_[i]->setText(QString("%1 nm %2, %3 nm %4").arg(std::abs(xs[i]), 0, 'f', 1).arg(xs[i] < 0 ? "west" : "east")
                .arg(std::abs(ys[i]), 0, 'f', 1).arg(ys[i] < 0 ? "south" : "north"));
            pointText_[i]->setToolTip("From the center of the scenario map");
        }
        radiusName_->setText(shape.radius);
        radiusName_->setVisible(shape.radius[0]);
        radius_->setVisible(shape.radius[0]);
        pursuitName_->setVisible(game_strategy::bounded(strategy_));
        pursuit_->setVisible(game_strategy::bounded(strategy_));
    }

    Strategy strategy_{};
    QPointF suggestion_{};
    QFormLayout* form_{nullptr};
    QComboBox* type_{nullptr};
    QLabel* summary_{nullptr};
    std::array<QLabel*, 2> pointName_{}, pointText_{};
    std::array<QWidget*, 2> pointRow_{};
    std::array<QPushButton*, 2> pick_{};
    QDoubleSpinBox* radius_{nullptr};
    QDoubleSpinBox* pursuit_{nullptr};
    QLabel* radiusName_{nullptr};
    QLabel* pursuitName_{nullptr};
};
