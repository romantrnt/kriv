// SPDX-License-Identifier: MIT
#pragma once
#include "light_graph.hpp"
#include <QMatrix4x4>
#include <array>

namespace kriv {
// Cycles receives every emitter. Only the interactive GL renderer has an
// eight-light uniform budget. Rank the actual posed instances, not the
// catalogue definitions or the order objects were added to the document.
inline QJsonArray viewportLights(const QJsonArray &all,const QMatrix4x4 &projection,
                                 QVector3D eye,const QJsonObject &active){
    constexpr int limit=8;
    if(all.size()<=limit)return all;
    const auto preferred=isLuminaire(active)?lightInstances({active},{}):QJsonArray{};
    struct Sample { qsizetype index; double gain; bool preferred; };
    std::array<Sample,limit> chosen{};
    int count=0;
    auto brighter=[](const Sample &a,const Sample &b){
        if(a.gain!=b.gain)return a.gain>b.gain;
        return a.index<b.index;
    };
    Sample priority{-1,0,false};
    for(qsizetype i=0;i<all.size();++i){
        const auto raw=all.at(i);
        const auto item=raw.toObject();
        if(!isLuminaire(item) || !item["on"].toBool())continue;
        const auto power=emitterPower(item);
        if(!(power>0.))continue;
        const auto position=emitterPosition(item);
        const auto clip=projection*QVector4D(position,1.f);
        // A lamp outside the crop may still illuminate a visible wall.
        // Fade its rank smoothly beyond the frustum instead of culling it.
        double weight=.10;
        if(clip.w()>.0001f && clip.z()>=-clip.w() && clip.z()<=clip.w()){
            const auto edge=std::max(std::abs(clip.x()),std::abs(clip.y()))/clip.w();
            const double outside=std::max(0.,double(edge)-1.);
            weight+=.90/(1.+outside*outside*4.);
        }
        const Sample sample{i,weight*power/(.76+(eye-position).lengthSquared()),preferred.contains(raw)};
        if(sample.preferred && brighter(sample,priority))priority=sample;
        int n=count;
        while(n>0 && brighter(sample,chosen[n-1])){
            if(n<limit)chosen[n]=chosen[n-1];
            --n;
        }
        if(n<limit)chosen[n]=sample;
        if(count<limit)++count;
    }
    // Reserve one slot for the held fixture (then its selected pose).
    // A multi-bulb fixture cannot evict the entire visible room.
    if(count==limit && priority.index>=0 && brighter(chosen.back(),priority))
        chosen.back()=priority;
    // Accumulate in document order, even when gain rankings cross.
    std::sort(chosen.begin(),chosen.begin()+count,[](const Sample &a,const Sample &b){return a.index<b.index;});
    QJsonArray result;
    for(int i=0;i<count;++i)result.append(all.at(chosen[i].index));
    return result;
}
}
