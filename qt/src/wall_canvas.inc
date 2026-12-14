// SPDX-License-Identifier: MIT
// A view of the selected face in its physical UV frame, never a second document.
class WallCanvas final : public QWidget {
    Viewport &view;
    Document &doc;
    const WallFace face;
    QRectF paper;
    QPainterPath mask,trail;
    QImage texture;
    QColor backing;
    QJsonArray samples;
    QPointF pan,previous,hover;
    double scale=1,zoom=1;
    bool dragging=false,panning=false;
    QLabel *title;
    void refresh() {
        const auto room=doc.room();
        if(wallPaintLocator(room,face).isEmpty()){close();return;}
        const auto edge=wallAxis(room,face.wall);
        const auto w=edge.length(),h=room["height"].toDouble();
        if(w<=0||h<=0){close();return;}
        const int sign=QPointF::dotProduct(perpendicular(unit(edge.p2()-edge.p1())),inwardNormal(room,face.wall))>0?1:-1;
        auto base=QColor(room["wallColor"].toString("#c4b9a4"));
        const auto stack=walllayers::stack(room,face.wall,face.side==sign);
        if(!stack.isEmpty())base=QColor(stack.last().toObject()["material"].toObject()["color"].toString());
        const auto finish=wallFinish(room,face);
        backing=QColor(finish["fill"].toString(base.name()));
        texture=wallPaintMaterial(finish,base,w,h).texture.pixels;
        if(face.side<0)texture=texture.mirrored(true,false);
        title->setText(Viewport::tr("Wall %1, side %2").arg(face.wall+1).arg(face.side==1?"A":"B")
                       +QString("    %1 × %2 mm").arg(qRound(w*1000)).arg(qRound(h*1000)));
        samples={};trail={};dragging=false;layoutPaper();
    }
    void layoutPaper(){
        const auto room=doc.room();if(wallPaintLocator(room,face).isEmpty())return;
        const auto w=wallAxis(room,face.wall).length(),h=room["height"].toDouble();
        scale=qMax(.01,qMin((width()-54.)/w,(height()-96.)/h))*zoom;
        paper=QRectF(0,0,w*scale,h*scale);
        paper.moveCenter(QPointF(width()/2.,height()/2.+18)+pan);
        mask={};mask.addRect(paper);
        for(const auto &o:openingsFor(room,face.wall)){
            QPainterPath gap;
            gap.addRect(paper.left()+(face.side>0?o.start:w-o.end)*scale,paper.bottom()-o.top*scale,
                        (o.end-o.start)*scale,(o.top-o.bottom)*scale);
            mask=mask.subtracted(gap);
        }
        update();
    }
    void sample(QPointF p){
        if(samples.size()>=4095)return;
        if(!mask.contains(p)){
            if(!samples.isEmpty()&&!samples.last().isNull())samples.append(QJsonValue(QJsonValue::Null));
            return;
        }
        if(samples.isEmpty()||samples.last().isNull()){trail.moveTo(p);trail.lineTo(p+QPointF(.01,0));}
        else trail.lineTo(p);
        samples.append(QJsonArray{(face.side>0?p.x()-paper.left():paper.right()-p.x())/scale,(paper.bottom()-p.y())/scale});
        update();
    }
public:
    explicit WallCanvas(Viewport *v):QWidget(v),view(*v),doc(v->m_document),face(v->m_wallFace){
        setObjectName("wall-canvas");setAttribute(Qt::WA_DeleteOnClose);
        setFocusPolicy(Qt::StrongFocus);setMouseTracking(true);
        auto *bar=new QWidget(this);bar->setObjectName("canvas-header");bar->setAutoFillBackground(true);
        auto *row=new QHBoxLayout(bar);row->setContentsMargins(6,3,6,3);
        title=new QLabel(bar);title->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);row->addWidget(title,1);
        auto button=[&](QString name,QString id,auto fn){
            auto *b=new QPushButton(name,bar);b->setObjectName(id);row->addWidget(b);
            connect(b,&QPushButton::clicked,this,fn);return b;
        };
        button(Viewport::tr("Palette"),"canvas-palette",[this]{view.showWallPalette();});
        button(Viewport::tr("Fit"),"canvas-fit",[this]{pan={};zoom=1;layoutPaper();});
        button(Viewport::tr("Back to 3D"),"canvas-back",[this]{close();});
        connect(&doc,&Document::changed,this,[this]{refresh();});
        connect(&doc,&Document::replaced,this,&QWidget::close);
        setGeometry(v->rect());refresh();show();raise();setFocus();
    }
    void resizeEvent(QResizeEvent *) override {findChild<QWidget *>("canvas-header")->setGeometry(0,0,width(),38);layoutPaper();}
    void closeEvent(QCloseEvent *e) override {view.setFocus();QWidget::closeEvent(e);}
    void keyPressEvent(QKeyEvent *e) override {
        if(e->key()==Qt::Key_Escape){
            // Dabs wait for the system double-click interval. A cancelled
            // dab must not appear after the user has returned to 3D.
            if(dragging || panning || view.m_dotPending){
                view.cancelDot();dragging=panning=false;trail={};samples={};update();
            }else close();
        }else QWidget::keyPressEvent(e);
    }
    void wheelEvent(QWheelEvent *e) override {
        if(dragging)return;
        const auto anchor=e->position()-paper.center();
        const auto next=std::clamp(zoom*std::pow(1.0015,e->angleDelta().y()),.5,10.);
        pan+=anchor*(1-next/zoom);zoom=next;layoutPaper();
    }
    void mouseDoubleClickEvent(QMouseEvent *e) override {
        if(e->button()!=Qt::LeftButton)return;
        view.cancelDot();dragging=false;trail={};samples={};update();view.paletteAt(e->globalPosition().toPoint());
    }
    void mousePressEvent(QMouseEvent *e) override {
        setFocus();previous=e->position();
        if(e->button()==Qt::MiddleButton){panning=true;return;}
        if(e->button()!=Qt::LeftButton||!mask.contains(previous))return;
        dragging=true;samples={};trail={};sample(previous);
    }
    void mouseMoveEvent(QMouseEvent *e) override {
        hover=e->position();
        if(panning){pan+=hover-previous;previous=hover;layoutPaper();}
        else if(dragging)sample(hover);
        update();
    }
    void mouseReleaseEvent(QMouseEvent *e) override {
        if(e->button()==Qt::MiddleButton){panning=false;return;}
        if(!dragging||e->button()!=Qt::LeftButton)return;
        dragging=false;
        if(length(e->position()-previous)>1)sample(e->position());
        const auto stroke=samples;samples={};trail={};update();
        if(!stroke.isEmpty())view.commitBrush(stroke);
    }
    void paintEvent(QPaintEvent *) override {
        QPainter p(this);p.fillRect(rect(),palette().color(QPalette::Dark));
        p.setRenderHint(QPainter::Antialiasing);p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.save();p.setClipPath(mask);p.fillRect(paper,backing);
        if(!texture.isNull())p.drawImage(paper,texture);
        auto ink=view.m_paintColor;ink.setAlphaF(view.m_brushOpacity);
        p.setPen(QPen(ink,view.m_brushDiameter*scale,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));p.drawPath(trail);
        if(mask.contains(hover)){
            const auto r=view.m_brushDiameter*scale*.5;
            p.setPen(QPen(Qt::black,2));p.drawEllipse(hover,r,r);
            p.setPen(QPen(Qt::white,1));p.drawEllipse(hover,r,r);
        }
        p.restore();p.setPen(palette().color(QPalette::WindowText));
        p.drawText(rect().adjusted(8,0,-8,-5),Qt::AlignBottom|Qt::AlignHCenter,
            Viewport::tr("Double-click for palette    Wheel to zoom    Middle drag to pan    Esc to return"));
    }
};
void Viewport::openWallCanvas(){
    if(auto *canvas=findChild<QWidget *>("wall-canvas");canvas && canvas->isVisible()){canvas->close();return;}
    if(!m_wallPainting || wallPaintLocator(m_document.room(),m_wallFace).isEmpty()){
        emit notice(tr("Click a visible wall side first."));return;
    }
    clearGesture();
    new WallCanvas(this);
}
void Viewport::commitBrush(const QJsonArray &points) {
    const QJsonObject stroke{{"color",m_paintColor.name()},{"diameter",m_brushDiameter},
                              {"opacity",m_brushOpacity},{"points",points}};
    auto apply=[this,face=m_wallFace,stroke]{
        QString error;
        if(!m_document.addWallStroke(face,stroke,&error))emit notice(error);
    };
    if(points.size()!=1){apply();return;}
    // Reserve the system double-click interval only for a stationary dab.
    const auto generation=++m_dotGeneration;
    m_dotPending=true;
    const int index=m_document.undo.index();
    QTimer::singleShot(QApplication::doubleClickInterval()+20,this,[this,index,generation,apply]{
        if(generation!=m_dotGeneration)return;
        m_dotPending=false;
        if(m_document.undo.index()==index && m_wallPainting)apply();
    });
}
