// SPDX-License-Identifier: MIT
#pragma once
#include <QKeySequence>
#include <QStringList>

namespace kriv {
// Display names only. Qt's portable spelling (Meta) remains the storage and
// comparison format, so the same profile can travel between desktops.
enum class KeyPlatform { Linux,Windows,Native };
#if defined(Q_OS_WIN)
inline constexpr auto keyPlatform=KeyPlatform::Windows;
#elif defined(Q_OS_LINUX)
inline constexpr auto keyPlatform=KeyPlatform::Linux;
#else
inline constexpr auto keyPlatform=KeyPlatform::Native;
#endif

inline QString shortcutText(const QKeySequence &sequence,KeyPlatform platform=keyPlatform) {
    if(platform==KeyPlatform::Native)return sequence.toString(QKeySequence::NativeText);
    QStringList parts;
    for(int i=0;i<sequence.count();++i){
        const auto chord=sequence[i];
        auto modifiers=chord.keyboardModifiers();
        QString prefix;
        if(modifiers.testFlag(Qt::MetaModifier)){
            prefix=platform==KeyPlatform::Windows?QStringLiteral("Windows+"):QStringLiteral("Super+");
            modifiers.setFlag(Qt::MetaModifier,false);
        }
        parts.append(prefix+QKeySequence(QKeyCombination(modifiers,chord.key())).toString(QKeySequence::NativeText));
    }
    return parts.join(", ");
}
}
