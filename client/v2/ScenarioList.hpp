#pragma once

#include "start_game.hpp"
#include <QFont>
#include <QString>
#include <QTreeWidget>

// The scenarios that come with the game and the player's own, as the start window
// and the loader show them.
class ScenarioList final : public QTreeWidget {
public:
    explicit ScenarioList(QWidget* parent = nullptr) : QTreeWidget(parent) {
        setHeaderHidden(true);
        setRootIsDecorated(false);
        setMinimumWidth(240);
    }
    // scenarios: as scenario_files::list() gives them. Selects `wanted` if it is shown,
    // or else the first.
    void fill(const nlohmann::json& scenarios, const QString& wanted, const QString& search = {}) {
        const auto text = [](const nlohmann::json& scenario, const char* key) {
            return QString::fromStdString(scenario.value(key, std::string{})); };
        clear();
        QTreeWidgetItem* choice = nullptr;
        QTreeWidgetItem* first = nullptr;
        for (const bool user : {false, true}) {
            auto* group = new QTreeWidgetItem(this, {user ? "My scenarios" : "Scenarios"});
            group->setFlags(Qt::ItemIsEnabled);
            QFont bold = font();
            bold.setBold(true);
            group->setFont(0, bold);
            for (const auto& scenario : scenarios) {
                if (scenario.value("user", false) != user || !start_game::matches(scenario, search.toStdString())) continue;
                auto* item = new QTreeWidgetItem(group, {text(scenario, "title")});
                item->setData(0, Qt::UserRole, text(scenario, "file"));
                if (!first) first = item;
                if (text(scenario, "file") == wanted) choice = item;
            }
            if (group->childCount() == 0) {
                auto* none = new QTreeWidgetItem(group, {!search.trimmed().isEmpty() ? "None found" : user ? "None yet: use New or Edit" : "None"});
                none->setFlags(Qt::NoItemFlags);
            }
            group->setExpanded(true);
        }
        setCurrentItem(choice ? choice : first);
    }
    QString chosen() const {
        const auto* item = currentItem();
        return item ? item->data(0, Qt::UserRole).toString() : QString();
    }
};
