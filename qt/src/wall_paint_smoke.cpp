#include "window.hpp"
#include "viewport.hpp"
#include <QAction>
#include <QApplication>
#include <QDir>
#include <QCursor>
#include <QScreen>
#include <QStatusBar>
#include <QMouseEvent>
#include <QPushButton>
#include <QTest>
#include <cmath>

namespace kriv {
int runWallPaintSmoke(Window &window,const QString &evidence) {
    const QDir output(evidence);
    const auto fail=[](const QString &reason) { qCritical().noquote()<<reason; return 1; };
    if (!QDir().mkpath(evidence)) return fail("Could not create the paint evidence directory.");
    window.raise();window.activateWindow();
    if(!QTest::qWaitForWindowActive(&window,1500))return fail("No focused window for painting.");
    auto &doc=window.document();
    QString error;
    doc.newModel();
    const QPolygonF axis{{0,0},{4,0},{4,3},{0,3}};
    QJsonObject door{{"offset",2.0},{"width",.9},{"height",2.1},{"angle",90},
                     {"rightHinge",false},{"outward",false}};
    if (!doc.newRoom(axis,&error) || !doc.setOpening({0,-1,false},door,&error)) return fail(error);

    window.setViewMode(ViewMode::MaterialPreview);
    auto *view=window.viewport();
    auto *brush=window.findChild<QAction *>("paint-wall-side");
    if (!brush) return fail("Paint action is missing.");
    brush->trigger();
    const auto hint=window.statusBar()->currentMessage();
    brush->setChecked(false);
    if(hint.isEmpty() || !window.statusBar()->currentMessage().isEmpty())return fail("Paint hint survives leaving the tool.");
    brush->setChecked(true);
    window.statusBar()->showMessage("Unrelated error");
    brush->setChecked(false);
    if(window.statusBar()->currentMessage()!="Unrelated error")return fail("Leaving Paint dismissed another message.");
    brush->setChecked(true);
    view->fit();
    QTest::qWait(250);
    if (!view->ready()) return fail("No working OpenGL viewport.");
    const auto pixel=[view](float x,float y) { return view->project({x,y,.1f}).toPoint(); };
    const auto start=pixel(.72f,1.22f);
    if (!view->rect().contains(start)) return fail("Paint test wall is outside the frame.");
    QTest::mouseClick(view,Qt::LeftButton,{},start);

    const auto holdPalette=[view] {
        QTest::keyPress(view,Qt::Key_Q);
        if(!QTest::qWaitFor([view] {
            auto *palette=view->findChild<QWidget *>("wall-palette");
            return palette && palette->isVisible();
        },1200))return false;
        QTest::qWait(135);return true;
    };
    const auto choose=[view,&holdPalette](bool left) {
        if(!holdPalette())return static_cast<QWidget *>(nullptr);
        auto *palette=view->findChild<QWidget *>("wall-palette");
        auto *selector=view->findChild<QWidget *>("wall-colour-triangle");
        if (!palette || !palette->isVisible() || !selector) return static_cast<QWidget *>(nullptr);
        const int x=left?10:selector->width()-10;
        QTest::mouseClick(selector,Qt::LeftButton,{},QPoint(x,selector->height()/2));
        return palette;
    };
    const auto unchanged=doc.data();const auto unchangedUndo=doc.undo.index();
    const auto screen=view->screen()->availableGeometry();
    for(const auto corner:{view->rect().topLeft()+QPoint(2,2),view->rect().bottomRight()-QPoint(2,2)}) {
        QCursor::setPos(view->mapToGlobal(corner));
        if(!holdPalette())return fail("Holding Q did not open the palette at a corner.");
        auto *popup=view->findChild<QWidget *>("wall-palette");
        if(!popup || !popup->isVisible() || !screen.contains(popup->geometry()))return fail("Cursor palette escaped the private screen bounds.");
        auto *strip=popup->findChild<QWidget *>("wall-palette-controls");
        auto *ring=popup->findChild<QWidget *>("krita-preset-ring");
        if(!strip || !ring || popup->mask().contains(strip->geometry().topLeft()) ||
           popup->mask().contains(strip->geometry().bottomRight()) ||
           !popup->mask().contains(strip->geometry().center()) ||
           strip->y()-ring->geometry().bottom()!=3)return fail("The native palette footer is not clipped at its own contour.");
        for(auto *c:strip->findChildren<QWidget *>(QString{},Qt::FindDirectChildrenOnly))
            if(c->isVisible() && !strip->rect().contains(c->geometry()))return fail("Palette control clipped at a screen edge.");
        if(!popup->grab().save(output.filePath(corner.x()<10?"palette-top-left.png":"palette-bottom-right.png")))return fail("Could not capture popup bounds.");
        QTest::keyRelease(popup,Qt::Key_Q);QTest::qWait(40);
        if(popup->isVisible() || doc.data()!=unchanged || doc.undo.index()!=unchangedUndo)return fail("Releasing at the screen edge changed a wall or created an Undo entry.");
    }
    view->setFocus();
    const QRect safe=screen.adjusted(196,196,-196,-296).intersected(QRect(view->mapToGlobal(QPoint()),view->size()));
    if(safe.isEmpty())return fail("Test screen has no central position for the palette.");
    QCursor::setPos(safe.center());
    auto *palette=choose(false);
    auto *fill=palette?palette->findChild<QPushButton *>("fill-wall-side"):nullptr;
    if (!fill || !fill->isEnabled()) return fail("The palette did not pick a wall side.");
    auto *ring=palette->findChild<QWidget *>("krita-preset-ring");
    if(!ring || (ring->mapToGlobal(ring->rect().center())-QCursor::pos()).manhattanLength()>4)
        return fail("Q did not centre the selector on the cursor away from screen edges.");
    if (!palette->grab().save(output.filePath("palette.png"))) return fail("Could not capture the native palette.");
    QTest::mouseClick(fill,Qt::LeftButton);QTest::keyRelease(view,Qt::Key_Q);
    QTest::qWait(100);
    const auto filled=wallFinish(doc.room(),{0,1});
    if (filled.value("fill").toString().isEmpty() || !wallFinish(doc.room(),{0,-1}).isEmpty())
        return fail("Fill missed its wall side or changed the opposite side.");
    const auto imageBefore=view->grabFramebuffer();
    if (imageBefore.isNull()) return fail("Could not capture the painted viewport.");
    palette=choose(true);
    if (!palette) return fail("Could not reopen the colour selector.");
    QTest::keyRelease(palette,Qt::Key_Q);
    if(palette->isVisible())return fail("Releasing Q left the palette open.");
    view->setFocus();

    const int undoBefore=doc.undo.index();
    // The open leaf at x=1.55 occludes this wall point in the default view.
    QTest::mouseClick(view,Qt::LeftButton,{},pixel(1.25f,1.22f));
    if (doc.undo.index()!=undoBefore || wallFinish(doc.room(),{0,1})!=filled)
        return fail("A click on the open door must not paint the wall behind it.");

    // Paint wholly inside the visible area to the left of the leaf.
    const auto strokeStart=pixel(.30f,1.22f);
    const auto strokeEnd=pixel(.82f,1.22f);
    if (!view->rect().contains(strokeStart) || !view->rect().contains(strokeEnd))
        return fail("The unobstructed stroke is outside the viewport.");
    QTest::mousePress(view,Qt::LeftButton,{},strokeStart);
    QMouseEvent move(QEvent::MouseMove,strokeEnd,view->mapToGlobal(strokeEnd),
                     Qt::NoButton,Qt::LeftButton,Qt::NoModifier);
    QApplication::sendEvent(view,&move);
    QTest::mouseRelease(view,Qt::LeftButton,{},strokeEnd);
    QTest::qWait(150);

    const auto painted=wallFinish(doc.room(),{0,1});
    const auto layers=painted.value("layers").toArray();
    const auto strokes=layers.isEmpty()?QJsonArray{}:layers.first().toObject().value("strokes").toArray();
    const auto stroke=strokes.isEmpty()?QJsonObject{}:strokes.first().toObject();
    const auto points=stroke.value("points").toArray();
    qsizetype samples=0;
    for (const auto &point : points)
        if (point.isArray() && point.toArray().size()==2) ++samples;
    const auto opposite=wallFinish(doc.room(),{0,-1});
    const auto imageAfter=view->grabFramebuffer();
    int changedPixels=0;
    const bool comparable=!imageAfter.isNull() && imageAfter.size()==imageBefore.size();
    if (comparable) {
        const auto mid=pixel(.56f,1.22f);
        const QPoint probe(qRound(double(mid.x())*imageAfter.width()/view->width()),
                           qRound(double(mid.y())*imageAfter.height()/view->height()));
        const auto sample=QRect(probe-QPoint(3,3),QSize(7,7)).intersected(imageAfter.rect());
        for (int y=sample.top();y<=sample.bottom();++y)
            for (int x=sample.left();x<=sample.right();++x)
                if (imageBefore.pixel(x,y)!=imageAfter.pixel(x,y)) ++changedPixels;
    }
    qInfo()<<"Paint stroke: undo"<<undoBefore<<"->"<<doc.undo.index()
           <<"strokes"<<strokes.size()<<"points"<<samples
           <<"opposite side empty"<<opposite.isEmpty()
           <<"changed pixels near stroke"<<changedPixels
           <<"fill"<<filled.value("fill").toString()<<"brush"<<stroke.value("color").toString();
    bool passed=true;
    const auto expect=[&passed](bool condition,const char *reason) {
        if (!condition) { qCritical().noquote()<<reason; passed=false; }
    };
    expect(doc.undo.index()==undoBefore+1,"Expected exactly one Undo entry for the drag.");
    expect(strokes.size()==1,"Expected exactly one stored stroke on the selected wall side.");
    expect(samples>=2,"Expected at least two wall samples in the stored stroke.");
    expect(opposite.isEmpty(),"The opposite wall side was modified.");
    expect(comparable && changedPixels>0,"The rendered frame did not change at the painted segment.");
    if (!passed) return 1;
    window.findChild<QAction *>("edit-undo")->trigger();
    if (wallFinish(doc.room(),{0,1})!=filled) return fail("Undo did not restore the fill.");
    window.findChild<QAction *>("edit-redo")->trigger();
    const auto beforeFlat=doc.data();const auto beforeIndex=doc.undo.index();
    QTest::mouseClick(view,Qt::LeftButton,{},start);
    QTest::mouseDClick(view,Qt::LeftButton,{},start);
    QTest::qWait(QApplication::doubleClickInterval()+75);
    if(!palette->isVisible() || doc.data()!=beforeFlat)return fail("Double-click left a paint dot");
    QTest::keyClick(palette,Qt::Key_Escape);QTest::qWait(50);
    window.findChild<QAction *>("open-wall-canvas")->trigger();
    auto *flat=view->findChild<QWidget *>("wall-canvas");
    if(!flat || !flat->isVisible())return fail("No flat wall canvas");
    const auto mid=flat->rect().center()+QPoint(0,19);
    QTest::mouseClick(flat,Qt::LeftButton,{},mid);
    QTest::qWait(QApplication::doubleClickInterval()+75);
    if(doc.undo.index()!=beforeIndex)return fail("Flat painting marked the door opening");
    QTest::mouseClick(flat,Qt::LeftButton,{},mid-QPoint(175,0));
    QTest::keyClick(flat,Qt::Key_Escape);
    QTest::qWait(QApplication::doubleClickInterval()+75);
    if(view->findChild<QWidget *>("wall-canvas")!=flat || !flat->isVisible() || doc.data()!=beforeFlat || doc.undo.index()!=beforeIndex)
        return fail("Escape left a delayed dab behind or closed the active canvas.");
    QTest::mousePress(flat,Qt::LeftButton,{},mid-QPoint(175,0));
    QTest::mouseMove(flat,mid-QPoint(150,50),30);
    QTest::mouseRelease(flat,Qt::LeftButton,{},mid-QPoint(120,20));
    if(doc.undo.index()!=beforeIndex+1 || doc.data()==beforeFlat)return fail("Flat wall stroke failed");
    QTest::qWait(60);window.grab().save(output.filePath("flat.png"));
    QTest::mouseDClick(flat,Qt::LeftButton,{},mid+QPoint(105,-12));QTest::qWait(100);
    if(!palette->isVisible())return fail("Canvas palette did not open");
    window.screen()->grabWindow(window.winId()).save(output.filePath("flat-palette.png"));
    QTest::keyClick(palette,Qt::Key_Escape);
    QTest::mouseClick(flat->findChild<QPushButton *>("canvas-back"),Qt::LeftButton);
    QTest::keyClick(view,Qt::Key_Escape);
    if(brush->isChecked() || window.findChild<QAction *>("open-wall-palette")->isEnabled())
        return fail("Escape from idle 3D painting did not return to placement.");
    doc.undo.undo();if(doc.data()!=beforeFlat)return fail("Canvas Undo changed other edits");
    doc.undo.redo();
    const auto savedPaint=doc.room().value("wallPaint");
    door.insert("offset",2.3);
    if (!doc.setOpening({0,0,false},door,&error) || !doc.resizeWall(0,4.0,&error))
        return fail(error);
    if (std::abs(wallAxis(doc.room(),0).length()-4.2)>.0001 ||
        doc.room().value("wallPaint")!=savedPaint)
        return fail("Moving the door and changing wall length changed the stored physical stroke.");

    const auto path=output.filePath("painted.kriv");
    if (!window.savePath(path) || !window.openPath(path) ||
        doc.room().value("wallPaint")!=savedPaint) return fail("Paint did not survive save/reopen.");
    QTest::qWait(150);
    if (!view->grabFramebuffer().save(output.filePath("painted.png")))
        return fail("Could not save a native screenshot.");
    qInfo()<<"Wall palette, side fill, one stroke, Undo/Redo, 4.20 m resize and reopen passed.";
    return 0;
}
}
