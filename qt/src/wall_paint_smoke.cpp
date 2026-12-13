#include "window.hpp"
#include "viewport.hpp"
#include <QAction>
#include <QApplication>
#include <QDir>
#include <QMouseEvent>
#include <QPushButton>
#include <QTest>
#include <cmath>

namespace kriv {
int runWallPaintSmoke(Window &window,const QString &evidence) {
    const QDir output(evidence);
    const auto fail=[](const QString &reason) { qCritical().noquote()<<reason; return 1; };
    if (!QDir().mkpath(evidence)) return fail("Could not create the paint evidence directory.");
    auto &doc=window.document();
    QString error;
    doc.newModel();
    const QPolygonF axis{{0,0},{4,0},{4,3},{0,3}};
    QJsonObject door{{"offset",2.0},{"width",.9},{"height",2.1},{"angle",90},
                     {"rightHinge",false},{"outward",false}};
    if (!doc.newRoom(axis,&error) || !doc.setOpening({0,-1,false},door,&error)) return fail(error);

    auto *view=window.viewport();
    auto *brush=window.findChild<QAction *>("paint-wall-side");
    if (!brush) return fail("Paint action is missing.");
    brush->trigger();
    view->fit();
    QTest::qWait(250);
    if (!view->ready()) return fail("No working OpenGL viewport.");
    const auto pixel=[view](float x,float y) { return view->project({x,y,.1f}).toPoint(); };
    const auto start=pixel(.72f,1.22f);
    if (!view->rect().contains(start)) return fail("Paint test wall is outside the frame.");
    QTest::mouseClick(view,Qt::LeftButton,{},start);

    const auto choose=[view](bool left) {
        QTest::keyClick(view,Qt::Key_Q);
        QTest::qWait(80);
        auto *palette=view->findChild<QWidget *>("wall-palette");
        auto *selector=view->findChild<QWidget *>("wall-colour-triangle");
        if (!palette || !palette->isVisible() || !selector) return static_cast<QWidget *>(nullptr);
        const int x=left?10:selector->width()-10;
        QTest::mouseClick(selector,Qt::LeftButton,{},QPoint(x,selector->height()/2));
        return palette;
    };
    auto *palette=choose(false);
    auto *fill=palette?palette->findChild<QPushButton *>("fill-wall-side"):nullptr;
    if (!fill || !fill->isEnabled()) return fail("The palette did not pick a wall side.");
    QTest::mouseClick(fill,Qt::LeftButton);
    QTest::qWait(100);
    const auto filled=wallFinish(doc.room(),{0,1});
    if (filled.value("fill").toString().isEmpty() || !wallFinish(doc.room(),{0,-1}).isEmpty())
        return fail("Fill missed its wall side or changed the opposite side.");
    const auto imageBefore=view->grabFramebuffer();
    if (imageBefore.isNull()) return fail("Could not capture the painted viewport.");
    palette=choose(true);
    if (!palette) return fail("Could not reopen the colour selector.");
    palette->hide();
    view->setFocus();

    const int undoBefore=doc.undo.index();
    QTest::mousePress(view,Qt::LeftButton,{},start);
    const auto end=pixel(1.25f,1.22f);
    QMouseEvent move(QEvent::MouseMove,end,view->mapToGlobal(end),
                     Qt::NoButton,Qt::LeftButton,Qt::NoModifier);
    QApplication::sendEvent(view,&move);
    QTest::mouseRelease(view,Qt::LeftButton,{},end);
    QTest::qWait(150);
    const auto painted=wallFinish(doc.room(),{0,1});
    const auto strokes=painted.value("layers").toArray().at(0).toObject().value("strokes").toArray();
    if (doc.undo.index()!=undoBefore+1 || strokes.size()!=1 ||
        strokes.at(0).toObject().value("points").toArray().size()<2 ||
        !wallFinish(doc.room(),{0,-1}).isEmpty() || imageBefore==view->grabFramebuffer())
        return fail("One drag must change the visible wall and create one Undo entry.");
    window.findChild<QAction *>("edit-undo")->trigger();
    if (wallFinish(doc.room(),{0,1})!=filled) return fail("Undo did not restore the fill.");
    window.findChild<QAction *>("edit-redo")->trigger();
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
