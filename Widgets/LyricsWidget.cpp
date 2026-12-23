#include "LyricsWidget.h"

#include "Background.h"

#include <QPainter>
#include <QPainterPath>
#include <QPaintEvent>
#include <QRegularExpression>
#include <QScreen>
#include <QtMath>
#include <QWindow>


// ขนาด pixmap เชิงตรรกะ (หารด้วย devicePixelRatio): pixmap แบบ HiDPI มีขนาดพิกเซลจริงใหญ่กว่า
// จุดที่ตำแหน่ง/พื้นที่วาดอ้างขนาด pixmap ต้องใช้ค่านี้ ไม่ใช่ width()/height() ตรง ๆ
static int logicalPixmapWidth(const QPixmap &pix)
{
    return qRound(pix.width() / pix.devicePixelRatio());
}

static int logicalPixmapHeight(const QPixmap &pix)
{
    return qRound(pix.height() / pix.devicePixelRatio());
}

LyricsWidget::LyricsWidget(QWidget *parent) : QWidget(parent)
{
    // Paint every pixel of the damaged region ourselves (see paintEvent).
    // Without this, Qt erases a partial update's region to transparent
    // before painting, and at a fractional devicePixelRatio the erased
    // device-pixel ring around the region is larger than the region the
    // paint clip actually covers -- leaving a 1 px transparent outline
    // (the desktop showing through) around the lyrics updateArea.
    setAttribute(Qt::WA_OpaquePaintEvent);

    bgWidget = qobject_cast<Background *>(parent);
    if (bgWidget)
        bgWidget->registerLyricsWidget(this);

    animation = new QVariantAnimation(this);
    animation->setDuration(300);

    QFont f = font();
    f.setBold(true);
    f.setPointSize(40);

    setTextFont(f);
    setTextColor(QColor("#f3f378"));
    setTextBorderColor(QColor("#000000"));
    setTextBorderOutColor(QColor("#000000"));
    setTextBorderWidth(2);
    setTextBorderOutWidth(1);

    setCurColor(QColor("#ff0000"));
    setCurBorderColor(QColor("#ffffff"));
    setCurBorderOutColor(QColor("#000000"));
    setCurBorderWidth(2);
    setCurBorderOutWidth(1);

    setLine1Y(220);
    setLine2Y(100);

    connect(animation, SIGNAL(valueChanged(QVariant)),
            this, SLOT(onAnimationValueChanged(QVariant)));
}

void LyricsWidget::setBackgroundWidget(Background *bg)
{
    bgWidget = bg;
    // ลงทะเบียนกับ Background เพื่อให้ background ที่เปลี่ยนมีผลทันที
    // (update() ของ Background ไม่ทำให้ตัวที่วาดทับ repaint เอง)
    if (bgWidget)
        bgWidget->registerLyricsWidget(this);
}

LyricsWidget::~LyricsWidget()
{
    animation->stop();
    cursors.clear();
    lyrics.clear();

    delete animation;
}

void LyricsWidget::reset()
{
    animation->stop();

    linesIndex = 0;
    if (lyrics.count() > 0) {
        tLine1 = lyrics.at(0);
        setTextLine1(tLine1);
        linesIndex = 1;
    }
    if (lyrics.count() > 1) {
        tLine2 = lyrics.at(1);
        setTextLine2(tLine2);
    }

    isLine1 = true;
    cursor_toEnd = 0;
    cursor_width = 0;
    cursor_index = 0;
    char_index = -1;
    at_end_line = false;

    chars_width.clear();
    chars_width = getCharsWidth(tLine1);

    updateArea = calculateUpdateArea();

    update();
}

void LyricsWidget::setLyrics(const QString &lyr, const QVector<long> &curs)
{
    animation->stop();

    cursors.clear();
    lyrics.clear();

    if (lyr.length() > 0) {
        lyrics = lyr.split(QRegularExpression("\n|\r\n|\r"));
    } else {
        lyrics.append("");
        lyrics.append("");
    }

    cursors = curs;

    // ค้นหา บรรทัดว่าง
    int index = 0;
    for (QString &l : lyrics)
    {
        index += l.length() + 1;

        if (l.length() != 0)
            continue;

        if (index >= cursors.count())
            break;

        l = " ";
        cursors.insert(index, cursors[index]);
        index++;
    }

    reset();
}

void LyricsWidget::setLyricsTemp(const QString &lyr, const QVector<long> &curs)
{
    cursorsTemp.clear();
    lyricsTemp.clear();

    if (lyr.length() > 0) {
        lyricsTemp = lyr.split(QRegularExpression("\n|\r\n|\r"));
    } else {
        lyricsTemp.append("");
        lyricsTemp.append("");
    }

    cursorsTemp = curs;

    // ค้นหา บรรทัดว่าง
    int index = 0;
    for (QString &l : lyricsTemp)
    {
        index += l.length() + 1;

        if (l.length() != 0)
            continue;

        if (index >= cursorsTemp.count())
            break;

        l = " ";
        cursorsTemp.insert(index, cursorsTemp[index]);
        index++;
    }
}

void LyricsWidget::switchToLyricsTemp()
{
    animation->stop();

    lyrics = lyricsTemp;
    cursors = cursorsTemp;

    lyricsTemp.clear();
    cursorsTemp.clear();

    reset();
}

void LyricsWidget::setPositionCursor(int tick)
{
    if (cursor_index >= cursors.count())
        return;

    if (tick < cursors[cursor_index])
        return;

    if (at_end_line) {
        at_end_line = false;
        char_index = 0;
        cursor_width = 0;
        cursor_toEnd = 0;
        isLine1 = !isLine1;
    }

    if (chars_width.count() == 0 && linesIndex < lyrics.count()) {
        if (isLine1)
            setTextLine2(lyrics.at(linesIndex));
        else
            setTextLine1(lyrics.at(linesIndex));
        linesIndex++;
        isLine1 = !isLine1;
        cursor_index++;

        chars_width.clear();
        chars_width = getCharsWidth();

        return;
    }

    if (char_index == chars_width.count()) {
        animation->stop();
        cursor_width = chars_width.last();
        at_end_line = true;
        cursor_index++;
        update();

        return;
    }

    if (char_index == 0) {
        if (linesIndex < lyrics.count()) {
            if (isLine1)
                setTextLine2(lyrics.at(linesIndex));
            else
                setTextLine1(lyrics.at(linesIndex));
            linesIndex++;
        } else {
            if (isLine1) setTextLine2("");
            else setTextLine1("");
        }

        //update();

        chars_width.clear();
        chars_width = getCharsWidth();
        updateArea = calculateUpdateArea();
    }

    if (char_index >= 0 && chars_width.count() != 0) {
        cursor_toEnd = chars_width.at(char_index);
    }

    char_index++;

    if (cursor_index == cursors.count() - 1) {
        cursor_toEnd = chars_width.count() == 0 ? 0 : chars_width.last();
    }

    cursor_index++;

    animation->stop();
    animation->setStartValue(cursor_width);
    animation->setEndValue(cursor_toEnd);
    animation->start();

}

void LyricsWidget::setSeekPositionCursor(int tick)
{
    animation->stop();

    if (tick == 0) {
        reset();
        return;
    }

    if (cursors.count() == 0) {
        return;
    }

    reset();

    int round = 0;
    while (cursors[round] < tick) {
        round++;
        if (round == cursors.count())
            break;
    }

    for (int i=0; i<round; i++) {

        if (at_end_line) {
            at_end_line = false;
            char_index = 0;
            cursor_width = 0;
            cursor_toEnd = 0;
            isLine1 = !isLine1;
            //updateArea = calculateUpdateArea();
        }

        if (chars_width.count() == 0 && linesIndex < lyrics.count()) {
            if (isLine1)
                tLine2 = lyrics.at(linesIndex);
            else
                tLine1 = lyrics.at(linesIndex);
            linesIndex++;
            isLine1 = !isLine1;
            cursor_index++;

            chars_width.clear();
            chars_width = getCharsWidth();
            continue;
        }

        if (char_index == chars_width.count()) {
            cursor_width = chars_width.last();
            at_end_line = true;
            cursor_index++;

            /*if (linesIndex < lyrics.count()) {
                if (isLine1)
                    tLine1 = lyrics.at(linesIndex);
                else
                    tLine2 = lyrics.at(linesIndex);
                linesIndex++;
            } else {
                if (isLine1) tLine1 = "";
                else tLine2 = "";
            }*/

            continue;
        }

        if (char_index == 0) {
            if (linesIndex < lyrics.count()) {
                if (isLine1)
                    tLine2 = lyrics.at(linesIndex);
                else
                    tLine1 = lyrics.at(linesIndex);
                linesIndex++;
            } else {
                if (isLine1) tLine2 = "";
                else tLine1 = "";
            }
            chars_width.clear();
            chars_width = getCharsWidth();
        }

        if (char_index >= 0 && chars_width.count() != 0) {
            cursor_toEnd = chars_width.at(char_index);
        }

        char_index++;

        if (cursor_index == cursors.count() - 1) {
            cursor_toEnd = chars_width.count() == 0 ? 0 : chars_width.last();
        }

        cursor_index++;

    } // end for loop

    at_end_line = (char_index == chars_width.count()) ? true : false;
    chars_width.clear();
    chars_width = getCharsWidth();

    setTextLine1(tLine1);
    setTextLine2(tLine2);

    updateArea = calculateUpdateArea();
    cursor_width = cursor_toEnd;
    update();
}

void LyricsWidget::setTextFont(const QFont &f)
{
    setFont(f);

    setTextLine1(tLine1);
    setTextLine2(tLine2);

    updateArea = calculateUpdateArea();
}

void LyricsWidget::setTextColor(const QColor &c)
{
    tColor = c;
    setTextLine1(tLine1);
    setTextLine2(tLine2);
}

void LyricsWidget::setTextBorderColor(const QColor &c)
{
    tBorderColor = c;
    setTextLine1(tLine1);
    setTextLine2(tLine2);
}

void LyricsWidget::setTextBorderOutColor(const QColor &c)
{
    tBorderOutColor = c;
    setTextLine1(tLine1);
    setTextLine2(tLine2);
}

void LyricsWidget::setTextBorderWidth(int w)
{
    tBorderWidth = w;
    setTextLine1(tLine1);
    setTextLine2(tLine2);
    updateArea = calculateUpdateArea();
}

void LyricsWidget::setTextBorderOutWidth(int w)
{
    tBorderOutWidth = w;
    setTextLine1(tLine1);
    setTextLine2(tLine2);
    updateArea = calculateUpdateArea();
}

void LyricsWidget::setCurColor(const QColor &c)
{
    cColor = c;
    setTextLine1(tLine1);
    setTextLine2(tLine2);
}

void LyricsWidget::setCurBorderColor(const QColor &c)
{
    cBorderColor = c;
    setTextLine1(tLine1);
    setTextLine2(tLine2);
}

void LyricsWidget::setCurBorderOutColor(const QColor &c)
{
    cBorderOutColor = c;
    setTextLine1(tLine1);
    setTextLine2(tLine2);
}

void LyricsWidget::setCurBorderWidth(int w)
{
    cBorderWidth = w;
    setTextLine1(tLine1);
    setTextLine2(tLine2);
    updateArea = calculateUpdateArea();
}

void LyricsWidget::setCurBorderOutWidth(int w)
{
    cBorderOutWidth = w;
    setTextLine1(tLine1);
    setTextLine2(tLine2);
    updateArea = calculateUpdateArea();
}

void LyricsWidget::setAnimationTime(int t)
{
    if (t < 100)
         animation->setDuration(100);
    else if (t > 500)
        animation->setDuration(500);
    else
        animation->setDuration(t);
}

void LyricsWidget::setLine1Position(LinePosition p)
{
    if (line1_p == p)
        return;

    line1_p = p;
    update();
    updateArea = calculateUpdateArea();
}

void LyricsWidget::setLine2Position(LinePosition p)
{
    if (line2_p == p)
        return;

    line2_p = p;
    update();
    updateArea = calculateUpdateArea();
}

void LyricsWidget::setLine1Y(int y)
{
    line1_y = y;
    update();
    updateArea = calculateUpdateArea();
}

void LyricsWidget::setLine2Y(int y)
{
    line2_y = y;
    update();
    updateArea = calculateUpdateArea();
}

void LyricsWidget::setTextLine1(const QString &text, bool andUpdate)
{
    tLine1 = text;

    const QSize lineSize = calculateLineSize(text);
    pixLine1 = QPixmap(lineSize);
    drawTextToPixmap(&pixLine1, text);

    pixCurLine1 = QPixmap(lineSize);
    drawCursorTextToPixmap(&pixCurLine1, text);

    if (andUpdate)
        update();
}

void LyricsWidget::setTextLine2(const QString &text, bool andUpdate)
{
    tLine2 = text;

    const QSize lineSize = calculateLineSize(text);
    pixLine2 = QPixmap(lineSize);
    drawTextToPixmap(&pixLine2, text);

    pixCurLine2 = QPixmap(lineSize);
    drawCursorTextToPixmap(&pixCurLine2, text);

    if (andUpdate)
        update();
}

void LyricsWidget::regeneratePixmapsIfScaleChanged()
{
    const qreal dpr = devicePixelRatioF();
    const bool stale = (!pixLine1.isNull() && pixLine1.devicePixelRatio() != dpr)
                    || (!pixLine2.isNull() && pixLine2.devicePixelRatio() != dpr);
    if (!stale)
        return;

    // สเกลจอเปลี่ยนจากตอนสร้าง pixmap: วาดบรรทัดปัจจุบันใหม่ที่ความละเอียดปัจจุบันทันที
    if (!tLine1.isEmpty())
        setTextLine1(tLine1, false);
    if (!tLine2.isEmpty())
        setTextLine2(tLine2, false);
    update();
}

void LyricsWidget::resizeEvent(QResizeEvent *)
{
    regeneratePixmapsIfScaleChanged();
    update();
    updateArea = calculateUpdateArea();
}

void LyricsWidget::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);

    // ผูกสัญญาณย้ายจอไว้ครั้งเดียว: ย้ายหน้าต่างไปจอที่สเกลต่างกันแล้วให้วาด pixmap ใหม่เอง
    if (!mScreenChangedConnected) {
        if (auto *wh = windowHandle()) {
            connect(wh, &QWindow::screenChanged, this,
                    [this](QScreen *) { regeneratePixmapsIfScaleChanged(); });
            mScreenChangedConnected = true;
        }
    }
    regeneratePixmapsIfScaleChanged();
}

void LyricsWidget::paintEvent(QPaintEvent *event)
{
    QPainter p(this);

    // Repaint the background under the lyrics first. LyricsWidget and its
    // Background occupy the same geometry in both usages (main window and
    // second monitor), so the event rect can be used as-is.
    if (bgWidget) {
        bgWidget->paintBackground(p, event->rect());
    } else {
        p.setCompositionMode(QPainter::CompositionMode_Source);
        p.fillRect(event->rect(), Qt::transparent);
        p.setCompositionMode(QPainter::CompositionMode_SourceOver);
    }

    QPoint p1 = getLine1Point();
    QPoint p2 = getLine2Point();

    p.drawPixmap( p1, pixLine1 );
    p.drawPixmap( p2, pixLine2 );

    if (isLine1) {
        int x = p1.x();
        int y = p1.y();
        QRect rect(x, y, logicalPixmapWidth(pixLine1), logicalPixmapHeight(pixLine1));
        QRect inRect(rect.x(), rect.y(), cursor_width, rect.height());
        //QRegion r(rect);
        //r = r.intersected(inRect);

        //p.setClipRegion(r);
        p.setClipRect(inRect);
        p.drawPixmap(x, y, pixCurLine1);
    }
    else {
        int x = p2.x();
        int y = p2.y();
        QRect rect(x, y, logicalPixmapWidth(pixLine2), logicalPixmapHeight(pixLine2));
        QRect inRect(rect.x(), rect.y(), cursor_width, rect.height());
        //QRegion r(rect);
        //r = r.intersected(inRect);

        //p.setClipRegion(r);
        p.setClipRect(inRect);
        p.drawPixmap(x, y, pixCurLine2);
    }

    p.end();
}

void LyricsWidget::onAnimationValueChanged(const QVariant &v)
{
    cursor_width = v.toInt();
    update(updateArea);
}

QVector<int> LyricsWidget::getCharsWidth()
{
    if (isLine1)
        return getCharsWidth(tLine1);
    else
        return getCharsWidth(tLine2);
}

QVector<int> LyricsWidget::getCharsWidth(const QString &text)
{
    QVector<int> cl;
    QFont f = autoFontSize ? getPerfectFont(text) : font();
    QFontMetrics m(f);

    for (int i=0; i<text.length(); i++) {
        int w = m.horizontalAdvance(text.left(i+1)) + getAllBorderSize();
        cl.append(w);
    }

    if (cl.count() > 0)
        cl.last() += getAllBorderSize();

    return cl;
}

QRect LyricsWidget::calculateUpdateArea()
{
    QRect r;
    if (isLine1) {
        QPoint p = getLine1Point();
        r.setX(p.x());
        r.setY(p.y());
        r.setWidth(logicalPixmapWidth(pixLine1));
        r.setHeight(logicalPixmapHeight(pixLine1));
    }
    else {
        QPoint p = getLine2Point();
        r.setX(p.x());
        r.setY(p.y());
        r.setWidth(logicalPixmapWidth(pixLine2));
        r.setHeight(logicalPixmapHeight(pixLine2));
    }

    // Expand the rect so every edge lies on the device-pixel grid.
    // updateArea is passed to QWidget::update(), which turns it into a
    // device-pixel damage rect by flooring/ceiling its edges, while the
    // paint clip is produced by rounding them. At a fractional
    // devicePixelRatio (e.g. 1.5) the damage rect is then 1 device pixel
    // larger than the clip on some edges, and the backing store clears
    // that ring to transparent before painting -- nothing repaints it, so
    // a 1 px outline of the desktop shows through around the lyrics while
    // they are on screen. With all edges on the grid, damage and clip
    // agree exactly and no ring is left unpainted.
    const qreal dpr = devicePixelRatioF();
    int step = 1;
    for (int s = 1; s <= 16; ++s) {
        if (qAbs(s * dpr - qRound(s * dpr)) < 0.01) {
            step = s;
            break;
        }
    }
    const int x0 = qFloor(r.x() / static_cast<qreal>(step)) * step;
    const int y0 = qFloor(r.y() / static_cast<qreal>(step)) * step;
    const int x1 = qCeil((r.x() + r.width()) / static_cast<qreal>(step)) * step;
    const int y1 = qCeil((r.y() + r.height()) / static_cast<qreal>(step)) * step;
    return QRect(x0, y0, x1 - x0, y1 - y0);
}

QSize LyricsWidget::calculateLineSize(const QString &text)
{
    QSize s;
    if (autoFontSize) {
        QFont f = getPerfectFont(text);
        QFontMetrics m(f);
        s.setWidth(m.horizontalAdvance(text) + getAllBorderSize() * 2);
        s.setHeight(f.pointSize() * 2.5);
    } else {
        s.setWidth( fontMetrics().horizontalAdvance(text)
                    + getAllBorderSize() *2 );
        s.setHeight( font().pointSize() * 2.5 );
    }
    return s;
}

int LyricsWidget::getAllBorderSize()
{
    return qMax(tBorderWidth + tBorderOutWidth,
                cBorderWidth + cBorderOutWidth);
}

QFont LyricsWidget::getPerfectFont(const QString &text)
{
    QFont f = font();
    QFontMetrics m(f);
    while (m.horizontalAdvance(text) > this->width() - (getAllBorderSize() * 2)) {
        f.setPointSize(f.pointSize() - 2);
        m = QFontMetrics(f);
    }
    return f;
}

QPoint LyricsWidget::getLine1Point()
{
    QPoint p;
    p.setY(this->height() - line1_y);
    switch (line1_p) {
    case LinePosition::Center: {
        int x = (this->width() - logicalPixmapWidth(pixLine1)) / 2;
        p.setX(x);
        break;
    }
    case LinePosition::Left: {
        p.setX(5);
        break;
    }
    case LinePosition::Right: {
        p.setX( this->width() - (logicalPixmapWidth(pixLine1) + 5) );
        break;
    }
    }

    return p;
}

QPoint LyricsWidget::getLine2Point()
{
    QPoint p;
    p.setY(this->height() - line2_y);
    switch (line2_p) {
    case LinePosition::Center: {
        int x = (this->width() - logicalPixmapWidth(pixLine2)) / 2;
        p.setX(x);
        break;
    }
    case LinePosition::Left: {
        p.setX(5);
        break;
    }
    case LinePosition::Right: {
        p.setX( this->width() - (logicalPixmapWidth(pixLine2) + 5) );
        break;
    }
    }

    return p;
}

void LyricsWidget::setupHiDpiPixmap(QPixmap *pix) const
{
    const qreal dpr = devicePixelRatioF();
    if (dpr > 1.0 && !pix->isNull()) {
        QPixmap hi(pix->size() * dpr);
        hi.setDevicePixelRatio(dpr);
        *pix = hi;
    }
}

void LyricsWidget::drawTextToPixmap(QPixmap *pix, const QString &text)
{
    setupHiDpiPixmap(pix);
    pix->fill(Qt::transparent);
    QPainter p(pix);   // ไม่ต้อง scale เอง: Qt สเกลพิกัดเชิงตรรกะให้ pixmap ที่มี devicePixelRatio แล้ว
    p.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing);

    QFont f = autoFontSize ? getPerfectFont(text) : font();
    QPainterPath path;
    path.addText(getAllBorderSize(), f.pointSize() * 2, f, text);

    if (tBorderOutWidth > 0) {
        int w = tBorderOutWidth + tBorderWidth;
        QPen pen(tBorderOutColor, w, Qt::SolidLine, Qt::SquareCap, Qt::RoundJoin);
        p.setPen(pen);
        p.setBrush(tBorderOutColor);
        p.drawPath(path);
    }

    if (tBorderWidth > 0) {
        int w = tBorderWidth;
        QPen pen(tBorderColor, w, Qt::SolidLine, Qt::SquareCap, Qt::RoundJoin);
        p.setPen(pen);
        p.setBrush(tBorderColor);
        p.drawPath(path);
    }

    //p.setBrush(tColor);
    p.setPen(Qt::NoPen);

    //p.drawPath(path);
    p.fillPath(path, tColor);

    /*if (tBorderWidth > 0) {

        QPen pen(Qt::red, tBorderWidth * 2, Qt::SolidLine, Qt::SquareCap, Qt::RoundJoin);
        QPainterPathStroker stroker(pen);
        QPainterPath strokedPath = stroker.createStroke(path);

        if (tBorderOutWidth > 0)
            p.setPen(QPen(tBorderOutColor, tBorderOutWidth));
        p.setBrush(tBorderColor);
        p.drawPath(strokedPath.subtracted(path));

        //QPen pen(tBorderColor, tBorderWidth * 2, Qt::SolidLine, Qt::SquareCap, Qt::RoundJoin);
        //p.strokePath(path, pen);
    }*/

    p.end();
}

void LyricsWidget::drawCursorTextToPixmap(QPixmap *pix, const QString &text)
{
    setupHiDpiPixmap(pix);
    pix->fill(Qt::transparent);
    QPainter p(pix);   // ไม่ต้อง scale เอง: Qt สเกลพิกัดเชิงตรรกะให้ pixmap ที่มี devicePixelRatio แล้ว
    p.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing);

    QFont f = autoFontSize ? getPerfectFont(text) : font();
    QPainterPath path;
    path.addText(getAllBorderSize(), f.pointSize() * 2, f, text);

    if (cBorderOutWidth > 0) {
        int w = cBorderOutWidth + cBorderWidth;
        QPen pen(cBorderOutColor, w, Qt::SolidLine, Qt::SquareCap, Qt::RoundJoin);
        p.setPen(pen);
        p.setBrush(cBorderOutColor);
        p.drawPath(path);
    }

    if (cBorderWidth > 0) {
        int w = cBorderWidth;
        QPen pen(cBorderColor, w, Qt::SolidLine, Qt::SquareCap, Qt::RoundJoin);
        p.setPen(pen);
        p.setBrush(cBorderColor);
        p.drawPath(path);
    }

    p.setBrush(cColor);
    p.setPen(Qt::NoPen);

    //p.drawPath(path);
    p.fillPath(path, cColor);

    /*if (cBorderWidth > 0) {

        QPen pen(Qt::red, cBorderWidth * 2, Qt::SolidLine, Qt::SquareCap, Qt::RoundJoin);
        QPainterPathStroker stroker(pen);
        QPainterPath strokedPath = stroker.createStroke(path);

        if (cBorderOutWidth > 0)
            p.setPen(QPen(cBorderOutColor, cBorderOutWidth));
        p.setBrush(cBorderColor);
        p.drawPath(strokedPath.subtracted(path));

        //QPen pen(cBorderColor, cBorderWidth);
        //p.strokePath(path.simplified(), pen);
    }*/

    p.end();
}
