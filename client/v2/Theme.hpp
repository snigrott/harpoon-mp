#pragma once
#include <QApplication>
#include <QColor>
#include <QPalette>
#include <QStyleFactory>

// The one place that defines the client's look. Red is kept for hostile units
// and warnings; a sensor that is merely switched off is grey.
namespace theme {
inline const QColor Window{0x16, 0x1f, 0x24};
inline const QColor Field{0x10, 0x17, 0x1b};
inline const QColor Raised{0x24, 0x31, 0x38};
inline const QColor Border{0x3a, 0x4b, 0x53};
inline const QColor Text{0xdc, 0xe5, 0xe8};
inline const QColor Quiet{0x9a, 0xaa, 0xb1};
inline const QColor Disabled{0x6f, 0x7f, 0x87};
inline const QColor Accent{0x7c, 0xc7, 0xf5};
inline const QColor Warning{0xff, 0x7a, 0x7a};

// GR-005 affiliation colours, shared by the map and the unit list.
inline const QColor Friendly{70, 185, 255};
inline const QColor Hostile{255, 75, 75};
inline const QColor Unknown{255, 226, 103};
inline const QColor Neutral{80, 220, 128};

inline QString button(const char* background, const char* text) {
    return QString("QPushButton { background: %1; color: %2; border: 1px solid #3a4b53; border-radius: 3px; font-weight: bold; }"
                   "QPushButton:hover:enabled { border-color: #7cc7f5; }").arg(background, text);
}
inline QString stateOn() { return button("#7cc7f5", "#0c1a22"); }
inline QString stateIntermittent() { return button("#e3b04b", "#1a1408"); }
inline QString stateOff() { return button("#243138", "#b9c6cb"); }
inline QString stateFixed() { return button("#161f24", "#9aaab1"); }

inline void apply(QApplication& app) {
    // Fusion looks the same on Windows, macOS and Linux and follows the palette.
    app.setStyle(QStyleFactory::create("Fusion"));
    QPalette p;
    p.setColor(QPalette::Window, Window);
    p.setColor(QPalette::WindowText, Text);
    p.setColor(QPalette::Base, Field);
    p.setColor(QPalette::AlternateBase, QColor(0x14, 0x1c, 0x21));
    p.setColor(QPalette::Text, Text);
    p.setColor(QPalette::PlaceholderText, Quiet);
    p.setColor(QPalette::Button, Raised);
    p.setColor(QPalette::ButtonText, Text);
    p.setColor(QPalette::BrightText, Warning);
    p.setColor(QPalette::ToolTipBase, Raised);
    p.setColor(QPalette::ToolTipText, Text);
    p.setColor(QPalette::Highlight, QColor(0x2f, 0x5a, 0x74));
    p.setColor(QPalette::HighlightedText, Qt::white);
    p.setColor(QPalette::Link, Accent);
    for (const auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText})
        p.setColor(QPalette::Disabled, role, Disabled);
    p.setColor(QPalette::Disabled, QPalette::Highlight, Border);
    p.setColor(QPalette::Disabled, QPalette::Light, Window); // No embossed edge on disabled text.
    app.setPalette(p);
    app.setStyleSheet(
        "QMenuBar { background: #161f24; }"
        "QMenuBar::item { padding: 5px 10px; background: transparent; }"
        "QMenuBar::item:selected { background: #2f5a74; }"
        "QToolTip { background: #243138; color: #dce5e8; border: 1px solid #3a4b53; padding: 3px; }"
        "QDockWidget::title { background: #1d282e; padding: 6px 8px; }"
        "QHeaderView::section { background: #1d282e; color: #9aaab1; border: 0;"
        " border-bottom: 1px solid #3a4b53; padding: 4px 6px; }"
        "QTableWidget { gridline-color: #243138; border: 1px solid #28343a; }"
        "QCheckBox::indicator { width: 13px; height: 13px; border: 1px solid #9aaab1; border-radius: 2px; background: #10171b; }"
        "QCheckBox::indicator:checked { border-color: #7cc7f5; background: #7cc7f5; }"
        "QCheckBox::indicator:disabled { border-color: #4a5a62; }"
        "QCheckBox::indicator:checked:disabled { background: #4a5a62; }"
        "QMainWindow::separator { background: #28343a; width: 4px; height: 4px; }"
        "QMainWindow::separator:hover { background: #7cc7f5; }");
}
}
