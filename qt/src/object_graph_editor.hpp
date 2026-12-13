#pragma once
#include <QWidget>
#include <memory>
namespace kriv {
class Document;
class ObjectGraphPane final:public QWidget {
 Q_OBJECT
public:
 ObjectGraphPane(Document &,QString domain,QWidget *parent=nullptr);
 ~ObjectGraphPane() override;
 void frameGraph();
signals:
 void frameObjectRequested();
 void domainRequested(const QString &domain);
private:
 struct Impl;std::unique_ptr<Impl> m;
};
}
