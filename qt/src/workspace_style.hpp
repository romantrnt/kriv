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
    ink.setColor(QPalette::Window,QColor("#292c2b"));
    ink.setColor(QPalette::Base,QColor("#242725"));
    ink.setColor(QPalette::AlternateBase,QColor("#282b29"));
    ink.setColor(QPalette::Button,QColor("#353936"));
    ink.setColor(QPalette::WindowText,QColor("#e7e5df"));
    ink.setColor(QPalette::Text,QColor("#e7e5df"));
    ink.setColor(QPalette::ButtonText,QColor("#e7e5df"));
    ink.setColor(QPalette::PlaceholderText,QColor("#a6aaa3"));
    ink.setColor(QPalette::Mid,QColor("#3e4440"));
    ink.setColor(QPalette::Highlight,QColor("#49534b"));
    ink.setColor(QPalette::HighlightedText,QColor("#f0eee7"));
    ink.setColor(QPalette::Link,QColor("#e4c28f"));
    ink.setColor(QPalette::Light,QColor("#5a605a"));
    ink.setColor(QPalette::Dark,QColor("#202321"));
    ink.setColor(QPalette::Shadow,QColor("#1a1e1b"));
    ink.setColor(QPalette::ToolTipBase,QColor("#323632"));
    ink.setColor(QPalette::ToolTipText,QColor("#e7e5df"));
    for(const auto role:{QPalette::WindowText,QPalette::Text,QPalette::ButtonText})
        ink.setColor(QPalette::Disabled,role,QColor("#858b85"));
    app.setPalette(ink);
    app.setStyleSheet(QStringLiteral(R"STYLE(
QMenuBar {
  background: #242725; padding: 3px 12px; border-bottom: 1px solid #363b37;
}
QMenuBar::item { padding: 5px 10px; background: transparent; }
QMenuBar::item:selected, QMenu::item:selected { background: #3b433d; }
QMenu { background: #292e2a; border: 1px solid #424943; padding: 5px; }
QMenu::item { padding: 6px 23px 6px 10px; }
QMenu::separator { height: 1px; margin: 4px 6px; background: #424943; }
QToolBar#tools {
  background: #2b302c; border: 0; border-bottom: 1px solid #404641;
  padding: 6px 9px; spacing: 4px;
}
QToolBar::separator { background: #424943; width: 1px; margin: 3px 6px; }
QLabel#wordmark { color: #f0eee7; font-weight: 700; font-size: 19px; padding: 0 8px 0 1px; }
QLabel#workspace-object-count { color: #b1b7ae; padding-left: 10px; }
QLabel#workspace-coordinate { color: #b1b7ae; padding-left: 9px; }
QLabel#finished-area-summary { color: #e7e5df; font-weight: 600; }
QLabel#placement-warning { color: #edba7e; font-weight: 600; }
QToolButton {
  border: 1px solid transparent; border-radius: 4px; padding: 4px 6px;
  background: transparent;
}
QToolButton:hover { background: #3b433d; }
QToolButton:checked { background: #464f47; border-color: #5d665c; color: #fff8e9; }
QToolButton:focus, QPushButton:focus, QLineEdit:focus, QComboBox:focus {
  border-color: #b4bdad;
}
QDockWidget { background: #292e2a; }
QDockWidget::title {
  text-align: left; background: #2e342f; padding: 7px 8px;
  border-bottom: 1px solid #414842; font-weight: 600;
}
QDockWidget::close-button, QDockWidget::float-button {
  background: transparent; border: 0; margin: 3px;
}
QDockWidget::close-button:hover, QDockWidget::float-button:hover { background: #444e46; }
QMainWindow::separator { background: #212522; width: 5px; height: 5px; }
QMainWindow::separator:hover { background: #5a655a; }
QListWidget, QTreeWidget { border: 0; background: #252a26; outline: none; }
QListWidget::item { min-height: 23px; padding: 5px 8px; border-radius: 3px; }
QTreeWidget::item { min-height: 20px; padding: 2px 4px; border-radius: 3px; }
QTreeWidget::item:hover, QListWidget::item:hover { background: #363f38; }
QTreeWidget::item:selected, QListWidget::item:selected { background: #48554a; color: #fff8e9; }
QPushButton, QComboBox, QSpinBox, QDoubleSpinBox, QLineEdit {
  min-height: 23px; border-radius: 4px; border: 1px solid #49514a;
  padding: 2px 7px; background: #333b34;
}
QLineEdit { background: #222823; }
QPushButton:hover, QComboBox:hover { background: #414b42; }
QPushButton:pressed { background: #49574a; }
QPushButton#catalog-place { background: #d6c8ac; color: #262a24; font-weight: 650; border-color: #d6c8ac; }
QPushButton#catalog-place:hover { background: #e3d4b8; }
QPushButton:disabled { color: #91998f; background: #2e352f; border-color: #434b44; }
QTabWidget::pane { border: none; border-top: 1px solid #414942; }
QTabBar::tab {
  padding: 8px 11px; border: 0; border-bottom: 2px solid transparent;
  background: transparent; color: #bbc2b8;
}
QTabBar::tab:hover { background: #363e37; }
QTabBar::tab:selected { color: #f4efe2; border-bottom-color: #bcac8a; }
QStatusBar { border-top: 1px solid #3c433c; min-height: 22px; background: #262b27; }
QStatusBar::item { border: 0; }
QFrame#viewport-shading {
  background: #262b27; border: 1px solid #414a42; border-radius: 6px;
}
)STYLE"));
}
}
