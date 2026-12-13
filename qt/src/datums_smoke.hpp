#pragma once
// SPDX-License-Identifier: MIT
#include <QString>
namespace kriv {
class Window;
int runDatumTests(const QString &evidence);
int runDatumSmoke(Window &window,const QString &evidence);
}
