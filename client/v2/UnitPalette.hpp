#pragma once

#include "scenario_files.hpp"
#include <QWidget>
#include <map>
#include <optional>

class QComboBox;
class QLineEdit;
class QMimeData;
class QTreeWidget;

// Everything in the database, to be dragged onto the map of the scenario editor (GR-038).
class UnitPalette final : public QWidget {
    Q_OBJECT
public:
    explicit UnitPalette(QWidget* parent = nullptr);
    void setPlatforms(const std::map<int, scenario_files::Platform>& platforms);
    QString side() const;
    QTreeWidget* list() const { return list_; }
    void find(const QString& words);
    static std::optional<int> platformIn(const QMimeData* data); // What is being dragged, if it comes from here.

signals:
    void placeRequested(int platform); // Double-click or Return: the next click on the map places it.

private:
    void fill();
    std::map<int, scenario_files::Platform> platforms_;
    QComboBox *side_{nullptr}, *era_{nullptr};
    QLineEdit* words_{nullptr};
    QTreeWidget* list_{nullptr};
};
