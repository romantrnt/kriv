/* This file is part of the KDE project
   SPDX-FileCopyrightText: 2009 Vera Lukman <shicmap@gmail.com>
   SPDX-FileCopyrightText: 2016 Scott Petrovic <scottpetrovic@gmail.com>

   SPDX-License-Identifier: LGPL-2.0-only
*/

// Modified 2026-12-13 for kriv. Standalone preset ring, no canvas or resource database.
#pragma once
#include "kriv_krita_popup_export.h"
#include <QImage>
#include "radial_motion.hpp"
#include <QPainterPath>
#include <QWidget>

class KRIV_KRITA_POPUP_EXPORT KisPopupPalette final : public QWidget {
    Q_OBJECT
public:
    explicit KisPopupPalette(QWidget *parent);
    void setPresets(const QList<QImage> &images, const QStringList &names);
    void setActivePreset(int index);
    int activePreset() const { return m_active; }
    int findPresetSlot(QPointF position) const;
    QPainterPath createPathFromPresetIndex(int index) const;
    QRect selectorRect() const;
Q_SIGNALS:
    void sigChangeActivePaintop(int index);
protected:
    void mouseMoveEvent(QMouseEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void leaveEvent(QEvent *) override;
    void keyPressEvent(QKeyEvent *) override;
    void paintEvent(QPaintEvent *) override;
private:
    kriv::RadialMotion motion{this};
    QPainterPath displayPath(int index) const;
    void calculatePresetLayout();
    int hoveredPreset() const { return m_hovered; }
    void setHoveredPreset(int pos);
    struct CachedPresetLayout { qreal firstRowRadius = 0, firstRowPos = 0; };
    CachedPresetLayout m_cachedPresetLayout;
    static constexpr int m_popupPaletteSize = 384;
    static constexpr int m_presetRingMargin = 8;
    static constexpr int m_colorHistoryOuterRadius = 82;
    static constexpr int BORDER_WIDTH = 2;
    int m_presetSlotCount = 0;
    int m_active = -1, m_hovered = -1, m_pressed = -1;
    QList<QImage> m_images;
    QStringList m_names;
};
