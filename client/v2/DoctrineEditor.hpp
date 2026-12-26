#pragma once

#include "game_strategy.hpp"
#include <QDialog>
#include <QObject>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QFormLayout;
class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QPushButton;

// The doctrines this computer knows (GR-038), shared by every window that offers them.
class DoctrineStore final : public QObject {
    Q_OBJECT
public:
    static DoctrineStore& instance();
    const game_strategy::Catalog& catalog() const { return catalog_; }
    // Replaces the player's doctrine with the same key, or adds it. Throws when it cannot be saved.
    void save(const game_strategy::Definition& definition);
    void remove(const std::string& key);
    std::string newKey(const std::string& name) const;

signals:
    void changed();
    // Orders that use the earlier version should follow.
    void replaced(const DoctrineStyle& before, const DoctrineStyle& after);

private:
    DoctrineStore();
    void store(game_strategy::Catalog next);
    game_strategy::Catalog catalog_;
};

// Makes doctrines out of what the computer can do. Those that come with the game
// can be looked at and copied, not changed.
class DoctrineEditor final : public QDialog {
    Q_OBJECT
public:
    explicit DoctrineEditor(const std::string& key, QWidget* parent = nullptr);

protected:
    void reject() override;

private:
    void fillList(const std::string& key);
    void display(const game_strategy::Definition& definition);
    void read();
    void editRules();
    void refresh();
    bool save();
    bool maySwitch();
    void startCopy(game_strategy::Definition from, const QString& name);

    game_strategy::Definition shown_;
    bool dirty_{false}, filling_{false}, isNew_{false};
    QListWidget* list_{nullptr};
    QWidget* form_{nullptr};
    QFormLayout* rows_{nullptr};
    QLineEdit* name_{nullptr};
    QPlainTextEdit* summary_{nullptr};
    QComboBox *shape_{nullptr}, *look_{nullptr}, *enemy_{nullptr}, *targets_{nullptr};
    QCheckBox *travel_{nullptr}, *onHold_{nullptr}, *supply_{nullptr};
    QDoubleSpinBox *arc_{nullptr}, *inspect_{nullptr}, *keep_{nullptr}, *patrol_{nullptr}, *submarine_{nullptr}, *radius_{nullptr}, *pursuit_{nullptr};
    QLabel *words_{nullptr}, *state_{nullptr}, *rulesText_{nullptr};
    QPushButton *save_{nullptr}, *delete_{nullptr}, *copy_{nullptr}, *rules_{nullptr};
};
