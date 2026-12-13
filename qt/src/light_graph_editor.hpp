#pragma once
#include <QDockWidget>
#include <memory>
namespace kriv {
class Document;
class LightGraphEditor final : public QDockWidget {
    Q_OBJECT
public:
    explicit LightGraphEditor(Document &document,QWidget *parent=nullptr);
    ~LightGraphEditor() override;
    void frameGraph();
    void showDomain(const QString &domain);
signals:
    void frameObjectRequested();
private:
    struct Impl;
    std::unique_ptr<Impl> m;
};
}
