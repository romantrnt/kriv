// SPDX-License-Identifier: MIT
// The ordinary scene menu remains unchanged unless two matching items give
// an unambiguous spacing. Hover (or arrow keys) previews; click/Enter
// commits the entire run. Closing either menu drops the transient poses.
void Viewport::addRowMenu(QMenu *menu){
    if(!m_grabbed.isEmpty() || m_turning || !m_preview.isEmpty())return;
    const auto plan=m_document.furnitureRow();
    if(plan.seed.isEmpty())return;
    if(plan.copies.isEmpty()){
        const auto why=tr("Row stops here: %1").arg(plan.limit);
        // Keep the obstacle name visible even at large UI font sizes.
        const auto metrics=menu->fontMetrics();
        const auto label=metrics.horizontalAdvance(why)<=285 ? why : plan.limit;
        auto *stop=menu->addAction(metrics.elidedText(label,Qt::ElideMiddle,285));
        stop->setObjectName("row-blocked");
        stop->setStatusTip(why);stop->setToolTip(why);stop->setEnabled(false);
        return;
    }
    auto *choices=menu->addMenu(tr("Continue row"));
    choices->setObjectName("row-lengths");
    choices->menuAction()->setObjectName("continue-row");
    const auto distance=[](double metres){
        return QLocale().toString(metres*displayUnitScale(),'g',6)+displayUnitSuffix();
    };
    const auto pitch=length(plan.step);
    auto tip=tr("Spacing: %1").arg(distance(pitch));
    if(!plan.limit.isEmpty())tip+="    "+plan.limit;
    choices->menuAction()->setStatusTip(tip);
    auto show=[this,plan,tip](int n){
        if(!m_document.plannerPlacement() || m_document.selectedObject()!=plan.seed)return;
        m_rowSeed=plan.seed;
        m_rowCopies=plan.copies.first(n);
        emit supportHint(tip);
        update();
    };
    auto clear=[this](){
        if(m_rowCopies.isEmpty())return;
        m_rowSeed={};m_rowCopies.clear();
        emit supportHint({});update();
    };
    connect(choices,&QMenu::aboutToShow,this,[show]{show(1);});
    connect(choices,&QMenu::aboutToHide,this,clear);
    connect(menu,&QMenu::aboutToHide,this,clear);
    connect(&m_document,&Document::changed,menu,&QMenu::close);
    connect(&m_document,&Document::selectionChanged,menu,&QMenu::close);
    for(int n=1;n<=plan.copies.size();++n){
        auto *choice=choices->addAction(tr("Add %1").arg(n)+"\t"+distance(n*pitch));
        choice->setObjectName("row-count-"+QString::number(n));
        choice->setStatusTip(tip);
        connect(choice,&QAction::hovered,this,[show,n]{show(n);});
        connect(choice,&QAction::triggered,this,[this,plan,n,clear]{
            clear();
            QString reason;
            if(!m_document.placeRow(plan,n,&reason))emit notice(reason);
        });
    }
}
void Viewport::paintRowGuide(QPainter &painter) const{
    auto anchor=[this](const QJsonObject &item){
        const auto h=item["hung"].toBool()?item["h"].toDouble()*.5:.006;
        return project({float(item["x"].toDouble()),float(item["y"].toDouble()+h),float(item["z"].toDouble())});
    };
    auto last=anchor(m_rowSeed);
    const QColor ink="#a8dfc6",back(26,26,26,216);
    painter.save();painter.setRenderHint(QPainter::Antialiasing);
    for(const auto &copy:m_rowCopies){
        const auto next=anchor(copy);
        if(last.x()>-10000 && next.x()>-10000){
            painter.setPen(QPen(back,2.5));painter.drawLine(last,next);
            painter.setPen(QPen(ink,1.,Qt::DashLine));painter.drawLine(last,next);
            painter.setPen(QPen(ink,1.4));painter.setBrush(back);painter.drawEllipse(next,3.5,3.5);
        }
        last=next;
    }
    painter.restore();
}
