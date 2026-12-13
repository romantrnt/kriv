// SPDX-License-Identifier: MIT
// Copyright (c) 2026 kriv contributors
// Original kriv helper, also used by the optional LGPL preset ring.
#pragma once
#include <QApplication>
#include <QStyle>
#include <QVariantAnimation>
#include <QVector>
#include <QWidget>

namespace kriv {
class RadialMotion final {
    QWidget *host;
    QVariantAnimation timeline;
    QVector<qreal> amount, initial;
    int target=-1;
public:
    explicit RadialMotion(QWidget *widget):host(widget) {
        timeline.setStartValue(0.);
        timeline.setEndValue(1.);
        timeline.setDuration(105);
        timeline.setEasingCurve(QEasingCurve::OutCubic);
        QObject::connect(&timeline,&QVariantAnimation::valueChanged,widget,[this](const QVariant &value){
            const auto t=value.toReal();
            for(qsizetype i=0;i<amount.size();++i)
                amount[i]=initial[i]*(1.-t)+(i==target?t:0.);
            host->update();
        });
    }
    void highlight(int next,int count) {
        if(next==target && count==amount.size())return;
        timeline.stop();
        amount.resize(count);
        target=next;
        if(qApp->property("krivReduceMotion").toBool() ||
           host->style()->styleHint(QStyle::SH_Widget_Animation_Duration,nullptr,host)==0) {
            amount.fill(0.);
            host->update();return;
        }
        // Start where the previous gesture left off, even when a pointer
        // crosses several sectors before the next composited frame.
        initial=amount;
        timeline.start();
        host->update();
    }
    qreal lift(int index) const {return amount.value(index);}
};
}
