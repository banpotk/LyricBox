#include "Background.h"

#include <QPainter>

Background::Background(QWidget *parent) :
    QWidget(parent),
    _color(81, 81, 81)
{

}

void Background::registerLyricsWidget(QWidget *w)
{
    if (w && !mLyricsWidgets.contains(QPointer<QWidget>(w)))
        mLyricsWidgets.append(w);
}

void Background::requestRepaint()
{
    update();
    // ตัวลูก/พี่น้องที่วาดทับ (LyricsWidget) ต้อง repaint ด้วย เพื่อให้ภาพพื้นหลังใหม่มีผลทันที
    for (auto &w : mLyricsWidgets)
        if (w)
            w->update();
}

void Background::setBackgroundType(Background::BackgroundType t)
{
    _bgType = t;
    requestRepaint();
}

void Background::setBackgroundColor(const QColor &color)
{
    _color = color;
    requestRepaint();
}

void Background::setBackgroundColor(const QString &colorName)
{
    setBackgroundColor(QColor(colorName));
}

void Background::setBackgroundImage(const QString &imgFile)
{
    if (imgFile.isEmpty())
        return;

    QImage img(imgFile);
    if (img.isNull())
        return;

    _image = img;
    _imageName = imgFile;
    requestRepaint();
}

void Background::setBackgroundTransparency(int transparency)
{
    _transparency = qBound(0, transparency, 100);
    requestRepaint();
}

void Background::paintEvent(QPaintEvent *event)
{
    QWidget::paintEvent(event);

    QPainter painter(this);
    paintBackground(painter, rect());
}

void Background::paintBackground(QPainter &painter, const QRect &target) const
{
    const QRect rect = target.intersected(this->rect());
    if (rect.isEmpty())
        return;

    painter.save();
    // Replace pixels exactly instead of blending over stale content. This
    // matters when LyricsWidget repaints the background under a partial
    // (updateArea) update, and is a no-op over a freshly erased region.
    painter.setCompositionMode(QPainter::CompositionMode_Source);

    switch (_bgType) {
    case Color:
        painter.fillRect(rect, _color);
        break;
    case Image:
        if (!_image.isNull() && width() > 0 && height() > 0) {
            // The image is stretched over the whole widget; paint only the
            // part of it that belongs to rect.
            const QRectF src(rect.x() * static_cast<double>(_image.width()) / width(),
                             rect.y() * static_cast<double>(_image.height()) / height(),
                             rect.width() * static_cast<double>(_image.width()) / width(),
                             rect.height() * static_cast<double>(_image.height()) / height());
            painter.drawImage(rect, _image, src);
        } else {
            painter.fillRect(rect, _color);
        }
        break;
    case Transparent: {
        QColor color = _color;
        color.setAlphaF((100 - _transparency) / 100.0);
        painter.fillRect(rect, color);
        break;
    }
    default:
        painter.fillRect(rect, Qt::transparent);
        break;
    }

    painter.restore();
}
