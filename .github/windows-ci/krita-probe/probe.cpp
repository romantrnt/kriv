#include <QApplication>
#include "KoTriangleColorSelector.h"
int main(int argc,char **argv) {
    QApplication application(argc,argv);
    KoTriangleColorSelector selector(nullptr);
    return selector.isVisible()?1:0;
}
