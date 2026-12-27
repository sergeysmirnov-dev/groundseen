// SPDX-FileCopyrightText: 2026 Sergey Smirnov
// SPDX-License-Identifier: GPL-3.0-or-later

#include "image_item.h"

#include <QPainter>

ImageItem::ImageItem(QQuickItem *parent) : QQuickPaintedItem(parent)
{
    // Pixels keep their sharp edges when the item is enlarged.
    setSmooth(false);
}

void ImageItem::setImage(const QImage &image)
{
    m_image = image;
    setTextureSize(image.size());
    setImplicitSize(image.width(), image.height());
    update();
    emit imageChanged();
}

void ImageItem::paint(QPainter *painter)
{
    painter->drawImage(0, 0, m_image);
}
