#pragma once
#include <QApplication>
#include <QColor>
#include <QFontDatabase>
#include <QPalette>
#include <QStyleFactory>

namespace kriv {
inline void applyStudioChrome(QApplication &app) {
    if(auto *style=QStyleFactory::create("Fusion")) app.setStyle(style);
    auto type=app.font();
    const auto fonts=QFontDatabase::families();
    for (const auto *name:{"Inter","Segoe UI","Noto Sans","DejaVu Sans"}) {
        if (fonts.contains(QLatin1String(name),Qt::CaseInsensitive)) {type.setFamily(name);break;}
    }
    type.setPointSizeF(9.75);
    app.setFont(type);
    QPalette ink;
    ink.setColor(QPalette::Window,QColor("#2c2b2a"));
    ink.setColor(QPalette::Base,QColor("#272625"));
    ink.setColor(QPalette::AlternateBase,QColor("#2b2a29"));
    ink.setColor(QPalette::Button,QColor("#393837"));
    ink.setColor(QPalette::WindowText,QColor("#e7e5df"));
    ink.setColor(QPalette::Text,QColor("#e7e5df"));
    ink.setColor(QPalette::ButtonText,QColor("#e7e5df"));
    ink.setColor(QPalette::PlaceholderText,QColor("#a9a8a7"));
    ink.setColor(QPalette::Mid,QColor("#434241"));
    ink.setColor(QPalette::Highlight,QColor("#504f4e"));
    ink.setColor(QPalette::HighlightedText,QColor("#f0eee7"));
    ink.setColor(QPalette::Link,QColor("#e4c28f"));
    ink.setColor(QPalette::Light,QColor("#5f5e5d"));
    ink.setColor(QPalette::Dark,QColor("#232221"));
    ink.setColor(QPalette::Shadow,QColor("#1e1d1c"));
    ink.setColor(QPalette::ToolTipBase,QColor("#363534"));
    ink.setColor(QPalette::ToolTipText,QColor("#e7e5df"));
    for(const auto role:{QPalette::WindowText,QPalette::Text,QPalette::ButtonText})
        ink.setColor(QPalette::Disabled,role,QColor("#8a8988"));
    app.setPalette(ink);
    app.setStyleSheet(QStringLiteral(R"STYLE(
QMenuBar {
  background: #272625; padding: 3px 12px; border-bottom: 1px solid #3a3938;
}
QMenuBar::item { padding: 5px 10px; background: transparent; }
QMenuBar::item:selected, QMenu::item:selected { background: #41403f; }
QMenu { background: #2d2c2b; border: 1px solid #474645; padding: 5px; }
QMenu::item { padding: 6px 23px 6px 10px; }
QMenu::separator { height: 1px; margin: 4px 6px; background: #474645; }
QToolBar#tools {
  background: #2f2e2d; border: 0; border-bottom: 1px solid #454443;
  padding: 6px 9px; spacing: 4px;
}
QToolBar::separator { background: #474645; width: 1px; margin: 3px 6px; }
QLabel#wordmark { color: #f0eee7; font-weight: 700; font-size: 19px; padding: 0 8px 0 1px; }
QLabel#workspace-object-count { color: #b6b5b4; padding-left: 10px; }
QLabel#workspace-coordinate { color: #b6b5b4; padding-left: 9px; }
QLabel#finished-area-summary { color: #e7e5df; font-weight: 600; }
QLabel#placement-warning { color: #edba7e; font-weight: 600; }
QToolButton {
  border: 1px solid transparent; border-radius: 4px; padding: 4px 6px;
  background: transparent;
}
QToolButton:hover { background: #41403f; }
QToolButton:checked { background: #4d4c4b; border-color: #646362; color: #fff8e9; }
QToolButton[inspectorSection="true"] {
  font-weight: 650; border: 0; border-bottom: 1px solid #484746;
  border-radius: 0; padding: 6px 4px; background: transparent;
}
QToolButton[inspectorSection="true"]:checked { background: transparent; color: #e7e5df; }
QToolButton[inspectorSection="true"]:hover { background: #3d3c3b; }
QToolButton:focus, QPushButton:focus, QLineEdit:focus, QComboBox:focus {
  border-color: #bab9b8;
}
QDockWidget { background: #2d2c2b; }
QDockWidget::title {
  text-align: left; background: #333231; padding: 7px 8px;
  border-bottom: 1px solid #474645; font-weight: 600;
}
QDockWidget::close-button, QDockWidget::float-button {
  background: transparent; border: 0; margin: 3px;
}
QDockWidget::close-button:hover, QDockWidget::float-button:hover { background: #4b4a49; }
QMainWindow::separator { background: #252423; width: 5px; height: 5px; }
QMainWindow::separator:hover { background: #626160; }
QListWidget, QTreeWidget { border: 0; background: #292827; outline: none; }
QListWidget::item { min-height: 23px; padding: 5px 8px; border-radius: 3px; }
QTreeWidget::item { min-height: 20px; padding: 2px 4px; border-radius: 3px; }
QTreeWidget::item:hover, QListWidget::item:hover { background: #3d3c3b; }
QTreeWidget::item:selected, QListWidget::item:selected { background: #51504f; color: #fff8e9; }
QPushButton, QComboBox, QSpinBox, QDoubleSpinBox, QLineEdit {
  min-height: 23px; border-radius: 4px; border: 1px solid #4f4e4d;
  padding: 2px 7px; background: #393837;
}
QLineEdit { background: #272625; }
QPushButton:hover, QComboBox:hover { background: #484746; }
QPushButton:pressed { background: #535251; }
QPushButton#catalog-place { background: #d6c8ac; color: #292827; font-weight: 650; border-color: #d6c8ac; }
QPushButton#catalog-place:hover { background: #e3d4b8; }
QPushButton:disabled { color: #979695; background: #333231; border-color: #494847; }
QTabWidget::pane { border: none; border-top: 1px solid #474645; }
QTabBar::tab {
  padding: 8px 11px; border: 0; border-bottom: 2px solid transparent;
  background: transparent; color: #c0bfbe;
}
QTabBar::tab:hover { background: #3c3b3a; }
QTabBar::tab:selected { color: #f4efe2; border-bottom-color: #bcac8a; }
QStatusBar { border-top: 1px solid #41403f; min-height: 22px; background: #2a2928; }
QStatusBar::item { border: 0; }
QFrame#viewport-shading {
  background: #2a2928; border: 1px solid #484746; border-radius: 6px;
}
)STYLE"));
}
}
