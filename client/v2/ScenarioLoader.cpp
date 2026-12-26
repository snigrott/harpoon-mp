#include "ScenarioLoader.hpp"

#include <QComboBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QSplitter>
#include <QTextBrowser>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace {
QString text_of(const nlohmann::json& object, const char* key) {
    return object.contains(key) && object[key].is_string() ? QString::fromStdString(object[key].get<std::string>()) : QString();
}
}

ScenarioLoader::ScenarioLoader(Side side, QWidget* parent) : QDialog(parent) {
    setWindowTitle("Load Scenario");
    resize(820, 500);
    auto* layout = new QVBoxLayout(this);
    auto* split = new QSplitter(this);
    list_ = new QTreeWidget(split);
    list_->setHeaderHidden(true);
    list_->setRootIsDecorated(false);
    list_->setMinimumWidth(240);
    text_ = new QTextBrowser(split);
    split->addWidget(list_);
    split->addWidget(text_);
    split->setStretchFactor(1, 1);
    layout->addWidget(split, 1);
    status_ = new QLabel(this);
    status_->setWordWrap(true);
    layout->addWidget(status_);
    auto* row = new QHBoxLayout;
    row->addWidget(new QLabel("Play as", this));
    side_ = new QComboBox(this);
    side_->addItem("BLUE", static_cast<int>(Side::Blue));
    side_->addItem("RED", static_cast<int>(Side::Red));
    side_->addItem("NEUTRAL (watch)", static_cast<int>(Side::Neutral));
    side_->setToolTip("The computer commands every side without a player after 20 seconds.");
    row->addWidget(side_);
    row->addStretch(1);
    auto* fresh = new QPushButton("New…", this);
    edit_ = new QPushButton("Edit…", this);
    play_ = new QPushButton("Play", this);
    auto* close = new QPushButton("Close", this);
    for (auto* button : {fresh, edit_, play_, close}) { button->setAutoDefault(false); row->addWidget(button); }
    play_->setDefault(true);
    layout->addLayout(row);
    setSide(side);

    connect(list_, &QTreeWidget::currentItemChanged, this, [this] { showChoice(); });
    connect(list_, &QTreeWidget::itemDoubleClicked, this, [this] { if (play_->isEnabled()) play_->click(); });
    connect(fresh, &QPushButton::clicked, this, [this] { emit editRequested(QString()); });
    connect(edit_, &QPushButton::clicked, this, [this] { emit editRequested(chosen()); });
    connect(play_, &QPushButton::clicked, this, [this] {
        play_->setEnabled(false);
        status_->setText("Starting…");
        emit playRequested(chosen(), static_cast<Side>(side_->currentData().toInt()));
    });
    connect(close, &QPushButton::clicked, this, &QDialog::reject);
}

void ScenarioLoader::setSide(Side side) { side_->setCurrentIndex(side_->findData(static_cast<int>(side))); }
void ScenarioLoader::setStatus(const QString& text) { status_->setText(text); showChoice(); }

QString ScenarioLoader::chosen() const {
    const auto* item = list_->currentItem();
    return item ? item->data(0, Qt::UserRole).toString() : QString();
}

void ScenarioLoader::setScenarios(const nlohmann::json& scenarios, const QString& current, bool canPlay, const QString& reason) {
    const QString before = chosen().isEmpty() ? current : chosen();
    scenarios_ = scenarios;
    current_ = current;
    canPlay_ = canPlay;
    status_->setText(reason);
    list_->clear();
    QTreeWidgetItem* choice = nullptr;
    QTreeWidgetItem* first = nullptr;
    for (const bool user : {false, true}) {
        auto* group = new QTreeWidgetItem(list_, {user ? "My scenarios" : "Scenarios"});
        group->setFlags(Qt::ItemIsEnabled);
        QFont bold = list_->font();
        bold.setBold(true);
        group->setFont(0, bold);
        for (const auto& scenario : scenarios_) {
            if (scenario.value("user", false) != user) continue;
            auto* item = new QTreeWidgetItem(group, {text_of(scenario, "title")});
            item->setData(0, Qt::UserRole, text_of(scenario, "file"));
            if (!first) first = item;
            if (text_of(scenario, "file") == before) choice = item;
        }
        if (user && group->childCount() == 0) {
            auto* none = new QTreeWidgetItem(group, {"None yet: use New or Edit"});
            none->setFlags(Qt::NoItemFlags);
        }
        group->setExpanded(true);
    }
    list_->setCurrentItem(choice ? choice : first);
    showChoice();
}

void ScenarioLoader::showChoice() {
    const QString file = chosen();
    const nlohmann::json* scenario = nullptr;
    for (const auto& s : scenarios_) if (text_of(s, "file") == file) scenario = &s;
    edit_->setEnabled(scenario != nullptr);
    play_->setEnabled(scenario && canPlay_ && !scenario->contains("error"));
    play_->setText(file == current_ && !file.isEmpty() ? "Restart" : "Play");
    if (!scenario) { text_->clear(); return; }
    QString html = QString("<h2>%1</h2>").arg(text_of(*scenario, "title").toHtmlEscaped());
    if (scenario->contains("error"))
        html += QString("<p><b>This file cannot be read:</b> %1</p>").arg(text_of(*scenario, "error").toHtmlEscaped());
    const QString description = text_of(*scenario, "description");
    html += QString("<p>%1</p>").arg(description.isEmpty() ? "No description." : description.toHtmlEscaped().replace("\n", "<br>"));
    const auto forces = scenario->value("forces", nlohmann::json::object());
    html += "<table cellpadding='3'><tr><th align='left'>Side</th><th>Ships</th><th>Submarines</th><th>Aircraft</th><th>Bases</th></tr>";
    for (const char* side : {"BLUE", "RED", "NEUTRAL"}) {
        if (!forces.contains(side)) continue;
        html += QString("<tr><td>%1</td>").arg(side);
        for (const char* kind : {"ships", "submarines", "aircraft", "bases"}) html += QString("<td align='center'>%1</td>").arg(forces[side].value(kind, 0));
        html += "</tr>";
    }
    html += QString("</table><p><small>%1%2</small></p>").arg(file.toHtmlEscaped(), file == current_ ? " — being played now" : "");
    text_->setHtml(html);
}
