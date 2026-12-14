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
    bar->setMovable(false);bar->setIconSize({16,16});bar->setFixedHeight(32);
    bar->setStyleSheet("QToolBar {background:palette(button);spacing:3px;padding:2px 4px;border:0;border-bottom:1px solid palette(shadow);border-top-left-radius:6px;border-top-right-radius:6px;}"
        "QToolBar::separator {background:palette(mid);width:1px;margin:4px 3px;}"
        "QToolButton,QPushButton {padding:2px 4px;border:1px solid transparent;border-radius:3px;min-height:18px;}"
        "QToolButton[popupMode=\"2\"] {padding-right:18px;}"
        "QComboBox:focus,QToolButton:focus {border-color:palette(text);}"
        "QToolButton:hover,QPushButton:hover {background:palette(midlight);border-color:palette(mid);}"
        "QComboBox {background:palette(base);padding:1px 18px 1px 5px;min-height:20px;max-height:22px;border:1px solid transparent;border-radius:5px;}"
        "QComboBox#graph-context {font-weight:600;}"
        "QComboBox:hover {border-color:palette(mid);}"
        "QToolButton:checked {border-bottom:2px solid palette(text);background:palette(mid);}"
        "QComboBox:focus { border-color:palette(text); }");
}
inline QComboBox *graphContext(QToolBar *bar,QString domain,std::function<void(QString)> changed) {
    auto *close=new QToolButton(bar);
    close->setObjectName("close-node-editor");
    close->setText(QString(QChar(0x00d7)));
    close->setToolButtonStyle(Qt::ToolButtonTextOnly);
    close->setFixedSize(24,24);
    close->setFocusPolicy(Qt::StrongFocus);
    close->setStyleSheet("QToolButton { padding:0; font-size:17px; color:palette(window-text); }");
    close->setToolTip(QCoreApplication::translate("kriv::Window","Close node editor"));
    close->setAccessibleName(close->toolTip());
    bar->addWidget(close);
    auto *context=new QComboBox(bar);context->setObjectName("graph-context");
    for(const auto &key:{QString("lighting"),QString("material"),QString("geometry")}) {
        const char *label=key=="lighting"?"Lighting":key=="material"?"Material":"Geometry";
        const char *symbol=key=="lighting"?"bulb":key=="material"?"sphere":"cube";
        context->addItem(outlineIcon(symbol),QCoreApplication::translate("kriv::LightGraphEditor",label),key);
    }
    context->setCurrentIndex(context->findData(domain));
    context->setIconSize({16,16});
    context->ensurePolished();
    int width=0;
    for(int i=0;i<context->count();++i)
        width=qMax(width,context->fontMetrics().horizontalAdvance(context->itemText(i)));
    // Allow for both the leading domain glyph and the style's drop-down
    // subcontrol. Some styles reserve a second arrow gutter inside the padding.
    context->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    context->setFixedWidth(qMax(context->sizeHint().width()+4,width+context->iconSize().width()+62));
    bar->addWidget(context);
    bar->addSeparator();
    QObject::connect(context,&QComboBox::activated,bar,[context,changed](int i){changed(context->itemData(i).toString());});return context;
}
inline void graphIconAction(QToolBar *bar,QAction *action,QStyle::StandardPixmap icon) {
    action->setIcon(outlineIcon(icon==QStyle::SP_TrashIcon?"trash":"zoom-scan"));
    if(auto *button=qobject_cast<QToolButton *>(bar->widgetForAction(action)))button->setToolButtonStyle(Qt::ToolButtonIconOnly);
}
}
