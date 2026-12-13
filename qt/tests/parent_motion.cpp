// Configure qt with KRIV_PARENT_MOTION_TEST=ON, build kriv-parent-motion-test,
// then run CTest parent-motion. Optional first argument saves a legacy-reader fixture.
#include "document.hpp"
#include <QCoreApplication>
#include <QTemporaryDir>
#include <cmath>

using kriv::Document;
using Obj=QJsonObject;
using Arr=QJsonArray;
#define CHECK(expr) do { if (!(expr)) qFatal("Line %d: %s", __LINE__, #expr); } while (false)

static Obj find(const Arr &list,const QString &id) {
    for (const auto &v:list) if (v.toObject().value("id")==id) return v.toObject();
    qFatal("Missing synthetic part");
}
static bool near(double a,double b) { return std::abs(a-b)<1e-10; }
static void checkPose(Obj o,double x,double y,double z,double angle) {
    CHECK(near(o.value("x").toDouble(),x) && near(o.value("y").toDouble(),y));
    CHECK(near(o.value("z").toDouble(),z) && near(o.value("angle").toDouble(),angle));
}
static Obj fixture() {
    Arr objects,motions;
    auto part=[&](QString id,double x,double y,double z,double travel,bool slide=false) {
        Obj o{{"id",id},{"kind","block"},{"x",x},{"y",y},{"z",z},{"angle",10},
              {"solid",false},{"asset","a"},{"w",.4},{"d",.3},{"h",.25}};
        objects.append(o);
        if (!travel) return;
        Obj open=o;
        open["x"]=x+travel;
        open["asset"]="b";
        if (!slide) { open["y"]=y-.2; open["d"]=.6; }
        Obj m{{"id",id},{"active",false},{"closed",o},{"opened",open},
              {"type",slide?"slide":"hinge"},{"range",Arr{0,slide?travel:45}},
              {"axis",slide?Arr{1,0,0}:Arr{0,0,-1}}};
        if (slide) { m["requires"]="door"; m["origin"]=QJsonValue::Null; }
        else m["origin"]=Arr{x,.1,z};
        if (id=="panel") { m["axis"]=Arr{0,1,0}; open["angle"]=55; m["opened"]=open; }
        motions.append(m);
    };
    part("base",2,0,3,0);
    part("door",2.3,.4,3.1,.2);
    part("lower",2,.3,3,.15,true);
    part("upper",2,.6,3,.25,true);
    part("cabinet",10,0,5,0);
    part("panel",10.2,.4,5,.3);
    return {{"name","Synthetic"},{"units","m"},{"version",2},{"room",Obj{{"points",Arr{}}}},
            {"objects",objects},{"motions",motions},{"assets",Obj{{"a","AA=="},{"b","AQ=="}}}};
}
int main(int argc,char **argv) {
    QCoreApplication app(argc,argv);
    Document d;
    QString error;
    CHECK(d.recover(fixture(),&error));
    auto item=[&](QString id){ return find(d.objects(),id); };
    auto motion=[&](QString id){ return find(d.data().value("motions").toArray(),id); };
    auto move=[&](QString id,double x,double y,double z,double angle) {
        auto o=item(id);
        o["x"]=x; o["y"]=y; o["z"]=z; o["angle"]=angle;
        return d.move(o);
    };
    CHECK(!d.bindMotionParent("upper","base"));
    CHECK(!d.bindMotionParent("door","door"));
    CHECK(!d.bindMotionParent("door","missing"));
    CHECK(d.bindMotionParent("door","base"));
    CHECK(d.bindMotionParent("panel","cabinet"));
    const auto unrelated=motion("panel");
    CHECK(d.toggleMotion("upper") && motion("door").value("active").toBool());
    CHECK(d.toggleMotion("lower"));
    const auto before=d.data();
    CHECK(move("base",6,1,8,100));
    const auto after=d.data();
    d.undo.undo(); CHECK(d.data()==before);
    d.undo.redo(); CHECK(d.data()==after);
    CHECK(motion("panel")==unrelated);
    checkPose(item("door"),6.1,1.2,7.5,100);
    checkPose(item("lower"),6,1.3,7.85,100);
    checkPose(item("upper"),6,1.6,7.75,100);
    auto pivot=motion("door").value("origin").toArray();
    CHECK(near(pivot.at(0).toDouble(),6.1) && near(pivot.at(1).toDouble(),1.1));
    CHECK(near(pivot.at(2).toDouble(),7.7));
    CHECK(near(motion("door").value("axis").toArray().at(0).toDouble(),-1));
    CHECK(near(motion("upper").value("axis").toArray().at(2).toDouble(),-1));
    CHECK(motion("lower").value("origin").isNull());
    CHECK(motion("upper").value("range")==Arr({0,.25}));
    CHECK(d.toggleMotion("door"));
    checkPose(item("door"),6.1,1.4,7.7,100);
    for (auto id:{"upper","lower"}) {
        CHECK(!motion(id).value("active").toBool());
        CHECK(near(item(id).value("z").toDouble(),8));
    }
    CHECK(move("cabinet",8,.5,4,-80));
    CHECK(d.toggleMotion("panel"));
    checkPose(item("panel"),8,.7,4.5,-35);
    QTemporaryDir temp;
    CHECK(temp.isValid());
    const auto file=temp.filePath("portable.kriv");
    CHECK(d.save(file,&error) && d.load(file,&error));
    if (argc==2) CHECK(d.save(app.arguments().at(1),&error));
    CHECK(d.toggleMotion("panel"));
    checkPose(item("panel"),8,.9,4.2,-80);
    CHECK(d.toggleMotion("lower"));
    checkPose(item("lower"),6,1.3,7.85,100);
    CHECK(move("base",4,.25,6,-37));
    CHECK(d.toggleMotion("door") && d.toggleMotion("upper"));
    const double r=47*std::acos(-1.)/180;
    checkPose(item("upper"),4+.25*std::cos(r),.85,6+.25*std::sin(r),-37);
    CHECK(move("upper",2.25,.6,3,10));
    checkPose(item("base"),2,0,3,10);
    CHECK(d.toggleMotion("door"));
    checkPose(item("door"),2.3,.4,3.1,10);
    CHECK(d.recover(fixture(),&error));
    CHECK(move("panel",1,.4,2,10) && d.toggleMotion("panel"));
    checkPose(item("panel"),1.3,.2,2,55);
    auto bad=fixture();
    bad["assets"]=Obj{{"a","AA=="}};
    CHECK(d.recover(bad,&error) && d.bindMotionParent("door","base"));
    const auto intact=d.data();
    CHECK(!move("base",7,1,8,30) && d.data()==intact);
    auto blocked=fixture();
    auto list=blocked.value("objects").toArray();
    auto door=find(list,"door");
    door["solid"]=true;
    list.replace(1,door);
    Obj barrier=door;
    barrier["id"]="barrier";
    barrier["x"]=5.3;
    list.append(barrier);
    blocked["objects"]=list;
    CHECK(d.recover(blocked,&error) && d.bindMotionParent("door","base"));
    const auto unmoved=d.data();
    CHECK(!move("base",5,0,3,10) && d.data()==unmoved);
    CHECK(move("base",7,0,3,10));
    CHECK(d.toggleMotion("door"));
    checkPose(item("door"),7.5,.2,3.1,10);
    qInfo("PASS parent-motion");
}
