/* This file is part of the KDE project
   SPDX-FileCopyrightText: 2009 Vera Lukman <shicmap@gmail.com>
   SPDX-FileCopyrightText: 2011 Sven Langkamp <sven.langkamp@gmail.com>
   SPDX-FileCopyrightText: 2016 Scott Petrovic <scottpetrovic@gmail.com>

   SPDX-License-Identifier: LGPL-2.0-only

*/
#include <QtGui>
// Modified 2026-12-13 for kriv. See NOTICE.md for the extraction boundary.
#include "kis_popup_palette.h"
#include <QPainter>
#include <QMouseEvent>
#include <QKeyEvent>
#include <QtMath>

KisPopupPalette::KisPopupPalette(QWidget *parent) : QWidget(parent)
{
    setFixedSize(m_popupPaletteSize, m_popupPaletteSize);
    setMask(QRegion(rect(), QRegion::Ellipse));
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    auto colors = palette();
    colors.setColor(QPalette::Window, QColor(65,65,65));
    colors.setColor(QPalette::Text, QColor(145,145,145));
    colors.setColor(QPalette::Highlight, QColor(244,244,244));
    setPalette(colors);
}

void KisPopupPalette::setPresets(const QList<QImage> &images, const QStringList &names)
{
    m_images = images;
    m_names = names;
    m_presetSlotCount = int(qMin(images.size(), names.size()));
    m_pressed = m_hovered = m_active = -1;
    calculatePresetLayout();
    update();
}

void KisPopupPalette::setActivePreset(int index)
{
    m_active = index >= 0 && index < m_presetSlotCount ? index : -1;
    update();
}

QRect KisPopupPalette::selectorRect() const
{
    QRect r(0, 0, 144, 144);
    r.moveCenter(rect().center());
    return r;
}

QPainterPath KisPopupPalette::displayPath(int index) const
{
    const QPainterPath slot=createPathFromPresetIndex(index);
    const auto t=motion.lift(index);
    if(t<=0.)return slot;
    const QPointF c=slot.boundingRect().center();
    QTransform transform;
    transform.translate(c.x()*(1.+.021*t),c.y()*(1.+.021*t));
    transform.scale(1.+.05*t,1.+.05*t);
    transform.translate(-c.x(),-c.y());
    return transform.map(slot);
}

void KisPopupPalette::paintEvent(QPaintEvent* e)
{
    Q_UNUSED(e);

    QPainter painter(this);

    QPen pen(palette().color(QPalette::Text), BORDER_WIDTH);
    painter.setPen(pen);

    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);

    // create a circle background that everything else will go into
    QPainterPath backgroundContainer;

    // draws the circle halfway into the border so that the border never goes past the bounds of the popup
    QRectF circleRect(BORDER_WIDTH/2, BORDER_WIDTH/2, m_popupPaletteSize - BORDER_WIDTH, m_popupPaletteSize - BORDER_WIDTH);
    backgroundContainer.addEllipse(circleRect);
    painter.fillPath(backgroundContainer, palette().brush(QPalette::Window));
    painter.drawPath(backgroundContainer);

    // the following things needs to be based off the center, so let's translate the painter
    painter.translate(m_popupPaletteSize / 2, m_popupPaletteSize / 2);

    // painting favorite brushes
    QList<QImage> images(m_images);

    // painting favorite brushes pixmap/icon
    QPainterPath presetPath;
    int presetCount = images.size();
    bool isTagEmpty = presetCount == 0;
    for (int pos = 0; pos < m_presetSlotCount; pos++) {
        painter.save();
        presetPath = displayPath(pos);

        if (pos < presetCount) {
            painter.setClipPath(presetPath);

            QRect bounds = presetPath.boundingRect().toAlignedRect();
            if (!images.at(pos).isNull()) {
                QImage previewHighDPI = images.at(pos).scaled(bounds.size()*devicePixelRatioF() , Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
                previewHighDPI.setDevicePixelRatio(devicePixelRatioF());
                painter.drawImage(bounds.topLeft(), previewHighDPI);
            }
        } else {
            painter.fillPath(presetPath, palette().brush(QPalette::Window));  // brush slot that has no brush in it
        }
        // needs to be called here so that the clipping is removed
        painter.restore();
        // if the slot is empty, stroke it slightly darker
        QColor color = isTagEmpty || pos >= presetCount
            ? palette().color(QPalette::Window).lighter(150)
            : palette().color(QPalette::Text);
        painter.setPen(QPen(color, 1));
        painter.drawPath(presetPath);
    }
    if (m_active >= 0) {
        presetPath = displayPath(m_active);
        painter.setPen(QPen(QColor(24,24,24), 8));
        painter.drawPath(presetPath);
        painter.setPen(QPen(QColor(255,184,88), 4));
        painter.drawPath(presetPath);
    }
    if (hoveredPreset() > -1 && hoveredPreset() != m_active) {
        presetPath = displayPath(hoveredPreset());
        painter.setPen(QPen(palette().color(QPalette::Highlight), BORDER_WIDTH));
        painter.drawPath(presetPath);
    }
}

void KisPopupPalette::calculatePresetLayout()
{
    if (m_presetSlotCount == 0) {
        m_cachedPresetLayout = {};
        return;
    }
    // how many degrees each slice will get
    // if the slot count is 1, we must divide by 2 to get 180 for the algorithm to work
    qreal angleSlice = 360.0 / qMax(m_presetSlotCount, 2);
    qreal outerRadius = m_popupPaletteSize/2 - m_presetRingMargin - BORDER_WIDTH;
    qreal innerRadius = m_colorHistoryOuterRadius;

    qreal ringWidth = outerRadius - innerRadius;
    qreal halfRingWidth = 0.5 * ringWidth;
    qreal ringMidRadius = innerRadius + halfRingWidth;

    // reset the cached layout
    m_cachedPresetLayout = {};
    CachedPresetLayout& c = m_cachedPresetLayout;

    // note: adding the margin the way it's done
    // (calculating the radiuses without taking it into account then subtracting it after)
    // is not particularly accurate, but it looks fine since it's so small
    int margin = 2;

    // assume one row and get the max radius until the circles would touch
    qreal oneRowAngleSlice = angleSlice / 2;
    qreal oneRowMaxRadius = ringMidRadius * qSin(qDegreesToRadians(oneRowAngleSlice));

    // This extraction is a single row. No empty slots or second row.
    c.firstRowRadius = qMin(halfRingWidth, oneRowMaxRadius - margin);
    c.firstRowPos = ringMidRadius;
}

QPainterPath KisPopupPalette::createPathFromPresetIndex(int index) const
{
    // how many degrees each slice will get
    // if the slot count is 1, we must divide by 2 to get 180 for the algorithm to work
    qreal angleSlice = 360.0 / qMax(m_presetSlotCount, 2);
    // the starting angle of the slice we need to draw. the negative sign makes us go clockwise.
    // adding 90 degrees makes us start at the top. otherwise we would start at the right
    qreal startingAngle = -(index * angleSlice) + 90;
    qreal length = m_cachedPresetLayout.firstRowPos;
    qreal radius = m_cachedPresetLayout.firstRowRadius;
    QPainterPath path;
    qreal pathX = length * qCos(qDegreesToRadians(startingAngle)) - radius;
    qreal pathY = -(length) * qSin(qDegreesToRadians(startingAngle)) - radius;
    qreal pathDiameter = 2 * radius; // distance is used to calculate the X/Y in addition to the preset circle size
    path.addEllipse(pathX, pathY, pathDiameter, pathDiameter);
    return path;
}

int KisPopupPalette::findPresetSlot(QPointF position) const
{
    QPointF adjustedPoint = position - QPointF(m_popupPaletteSize/2, m_popupPaletteSize/2);
    for (int i = 0; i < m_presetSlotCount; i++) {
        if (createPathFromPresetIndex(i).contains(adjustedPoint)) {
            return i;
        }
    }
    return -1;
}

void KisPopupPalette::setHoveredPreset(int pos)
{
    if (pos == hoveredPreset()) return;
    m_hovered = pos;
    motion.highlight(pos,m_presetSlotCount);
    setToolTip(pos >= 0 ? m_names.at(pos) : QString());
    update();
}

void KisPopupPalette::leaveEvent(QEvent *) { setHoveredPreset(-1); }

void KisPopupPalette::mouseMoveEvent(QMouseEvent *event)
{
    setHoveredPreset(findPresetSlot(event->position()));
}

void KisPopupPalette::mousePressEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton) return;
    m_pressed = findPresetSlot(event->position());
    setHoveredPreset(m_pressed);
}

void KisPopupPalette::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton) return;
    setHoveredPreset(findPresetSlot(event->position()));
    if (hoveredPreset() > -1 && hoveredPreset() == m_pressed)
        Q_EMIT sigChangeActivePaintop(hoveredPreset());
    m_pressed = -1;
}

void KisPopupPalette::keyPressEvent(QKeyEvent *event)
{
    if (m_presetSlotCount && (event->key() == Qt::Key_Right || event->key() == Qt::Key_Left)) {
        int next = m_active < 0 ? 0 : (m_active + (event->key() == Qt::Key_Left ? -1 : 1)
                                       + m_presetSlotCount) % m_presetSlotCount;
        setHoveredPreset(next);
        Q_EMIT sigChangeActivePaintop(next);
        return;
    }
    QWidget::keyPressEvent(event);
}
