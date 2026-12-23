#ifndef BACKGROUND_H
#define BACKGROUND_H

#include <QWidget>
#include <QList>
#include <QPointer>

class QPainter;

class Background : public QWidget
{
    Q_OBJECT
public:
    enum BackgroundType {
        Color = 0,
        Image = 1,
        Video = 2,
        Transparent = 3
    };

    explicit Background(QWidget *parent = nullptr);

    BackgroundType backgroundType() { return _bgType; }
    void setBackgroundType(BackgroundType t);

    QColor backgroundColor() { return _color; }
    void setBackgroundColor(const QColor &color);
    void setBackgroundColor(const QString &colorName);

    QString backgroundImage() { return _imageName; }
    void setBackgroundImage(const QString &imgFile);

    // 0 = opaque, 100 = fully transparent. Used by the Transparent background.
    int backgroundTransparency() const { return _transparency; }
    void setBackgroundTransparency(int transparency);

    // Paints the background (color / image / transparent tint) into rect
    // (widget coordinates) with CompositionMode_Source, so the result is
    // exact regardless of what was painted there before. LyricsWidget uses
    // this to repaint the background under the lyrics on partial updates.
    void paintBackground(QPainter &painter, const QRect &rect) const;

    // LyricsWidget วาดทับ Background ทั้งพื้นที่ (เป็นลูกบนหน้าต่างหลัก
    // หรือพี่น้องบนจอที่สอง) การเรียก update() ที่ Background อย่างเดียว
    // ไม่ทำให้ตัวที่ทับอยู่ repaint ภาพเก่าจะค้างใน backing store
    // จึงต้องลงทะเบียนตัววาดทับไว้และสั่ง update ให้ทุกครั้งที่ค่าพื้นหลังเปลี่ยน
    void registerLyricsWidget(QWidget *w);

protected:
    void paintEvent(QPaintEvent *event);

private:
    // update ตัวเอง + ตัววาดทับที่ลงทะเบียนไว้ (ใช้แทน update() ตรง ๆ ใน setter)
    void requestRepaint();
    BackgroundType _bgType = Color;
    QColor _color;
    QImage _image;
    QString _imageName;
    int _transparency = 50;
    QList<QPointer<QWidget>> mLyricsWidgets;   // ไม่เป็นเจ้าของ (QPointer ตัดเองเมื่อ widget ถูกลบ)
};

#endif // BACKGROUND_H
