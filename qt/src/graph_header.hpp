#pragma once
#include "ui_icons.hpp"
#include <QComboBox>
#include <QAction>
#include <QCoreApplication>
#include <QStyle>
#include <QToolBar>
#include <QToolButton>
#include <functional>
namespace kriv {
inline void configureGraphHeader(QToolBar *bar) {
    bar->setMovable(false);bar->setIconSize({16,16});bar->setFixedHeight(30);
    bar->setStyleSheet("QToolBar {background:palette(button);spacing:2px;padding:1px 3px;border:0;border-bottom:1px solid palette(dark);}"
        "QToolButton,QPushButton {padding:2px 4px;border:1px solid transparent;border-radius:3px;min-height:18px;}"
        "QToolButton[popupMode=\"2\"] {padding-right:18px;}"
        "QComboBox:focus,QToolButton:focus {border-color:palette(text);}"
        "QToolButton:hover,QPushButton:hover {background:palette(button);border-color:palette(mid);}"
        "QComboBox {padding:1px 5px;min-height:20px;max-height:22px;border:1px solid transparent;border-radius:3px;}"
        "QComboBox:focus { border-color:palette(text); }");
}
inline QComboBox *graphContext(QToolBar *bar,QString domain,std::function<void(QString)> changed) {
    auto *close=new QToolButton(bar);
    close->setObjectName("close-node-editor");
    close->setIcon(bar->style()->standardIcon(QStyle::SP_TitleBarCloseButton));
    close->setToolTip(QCoreApplication::translate("kriv::Window","Close node editor"));
    close->setAccessibleName(close->toolTip());
    bar->addWidget(close);
    auto *context=new QComboBox(bar);context->setObjectName("graph-context");
    for(const auto &key:{QString("lighting"),QString("material"),QString("geometry")}) {
        const char *label=key=="lighting"?"Lighting":key=="material"?"Material":"Geometry";
        context->addItem(QCoreApplication::translate("kriv::LightGraphEditor",label),key);
    }
    context->setCurrentIndex(context->findData(domain));context->setFixedWidth(94);bar->addWidget(context);
    QObject::connect(context,&QComboBox::activated,bar,[context,changed](int i){changed(context->itemData(i).toString());});return context;
}
inline void graphIconAction(QToolBar *bar,QAction *action,QStyle::StandardPixmap icon) {
    action->setIcon(outlineIcon(icon==QStyle::SP_TrashIcon?"trash":"zoom-scan"));
    if(auto *button=qobject_cast<QToolButton *>(bar->widgetForAction(action)))button->setToolButtonStyle(Qt::ToolButtonIconOnly);
}
}
