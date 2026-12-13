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
private:
    struct Impl;
    std::unique_ptr<Impl> m;
};
}
