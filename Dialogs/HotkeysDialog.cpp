#include "HotkeysDialog.h"
#include "ui_HotkeysDialog.h"

#include <QFont>
#include <QHeaderView>
#include <QTreeWidget>
#include <QTreeWidgetItem>


HotkeysDialog::HotkeysDialog(QWidget *parent) :
    QDialog(parent),
    ui(new Ui::HotkeysDialog)
{
    ui->setupUi(this);

    QTreeWidget *tree = ui->treeHotkeys;
    tree->setColumnCount(2);
    tree->setHeaderLabels(QStringList() << tr("ปุ่มลัด") << tr("การทำงาน"));
    tree->header()->setSectionResizeMode(0, QHeaderView::Interactive);
    tree->header()->setSectionResizeMode(1, QHeaderView::Stretch);
    tree->setColumnWidth(0, 205);

    auto addCategory = [tree](const QString &title, const QString &hint,
                              const QList<QPair<QString, QString>> &items) {
        QTreeWidgetItem *cat = new QTreeWidgetItem(tree, QStringList() << title << hint);
        QFont f = cat->font(0);
        f.setBold(true);
        cat->setFont(0, f);
        cat->setFont(1, f);
        for (const QPair<QString, QString> &it : items)
            new QTreeWidgetItem(cat, QStringList() << it.first << it.second);
    };

    // รายการปุ่มลัดทั้งหมดตรงกับ MainWindow::keyPressEvent() /
    // keyReleaseEvent() และ DrumPadsKey.h
    addCategory(tr("การเล่นเพลง"), {}, {
        {"F5",        tr("เล่นเพลง / เล่นต่อ (ถ้าหยุดชั่วคราวอยู่)")},
        {"F6",        tr("หยุดชั่วคราว (Pause)")},
        {"F7",        tr("หยุดเล่น (Stop)")},
        {"F8",        tr("เพลงก่อนหน้าใน playlist")},
        {"F9",        tr("เพลงถัดไปใน playlist")},
        {"Home",      tr("เล่นเพลงปัจจุบันซ้ำตั้งแต่ต้น")},
        {"End",       tr("เพลงถัดไป (เล่นอัตโนมัติเปิด) หรือหยุดเล่น (ปิด)")},
        {"*",         tr("ปิด/เปิดเสียงร้อง (Vocal)")},
    });

    addCategory(tr("ค้นหาเพลงและเฟรมแสดงผล"), {}, {
        {tr("ตัวอักษร / ตัวเลข"), tr("พิมพ์ค้นหาเพลง (เปิดเฟรมค้นหาโดยอัตโนมัติ)")},
        {"Backspace", tr("ลบตัวอักษรสุดท้ายของคำค้น แล้วค้นใหม่")},
        {"Tab",       tr("วนเปลี่ยนประเภทการค้นหา")},
        {"→",         tr("เฟรมค้นหา: ผลถัดไป · ไม่เปิด: เปิดเฟรมค้นหา")},
        {"←",         tr("เฟรมค้นหา: ผลก่อนหน้า · ไม่เปิด: เปิดเฟรมค้นหา")},
        {"↑",         tr("playlist: เลื่อนขึ้น · ไม่เปิด: เปิด playlist")},
        {"↓",         tr("playlist: เลื่อนลง · ไม่เปิด: เปิด playlist")},
        {"Enter",     tr("ค้นหา: เพิ่มเข้า playlist · playlist: เล่นเพลงที่เลือก")},
        {"Space",     tr("แสดงรายละเอียดเพลงปัจจุบัน (เฟรมค้นหาไม่แสดงอยู่)")},
        {"Esc",       tr("ซ่อนทุกเฟรม (ค้นหา / playlist / รายละเอียดเพลง)")},
    });

    addCategory(tr("ปรับคีย์เพลงและจังหวะ"),
                tr("(ขึ้นกับเฟรมที่เปิดอยู่: ค้นหา / playlist / กำลังเล่น)"), {
        {"Insert",    tr("คีย์เพลง +1 (ค้นหา: ตั้งล่วงหน้า · เล่นอยู่: ทันที)")},
        {"Delete",    tr("คีย์เพลง -1 (เหมือน Insert) · playlist เปิดอยู่: ลบเพลงที่เลือก")},
        {"PageUp",    tr("BPM Speed +1 (ค้นหา: ตั้งล่วงหน้า · playlist: เพลงที่เลือก · เล่นอยู่: ทันที)")},
        {"PageDown",  tr("BPM Speed -1 (หลักการเดียวกับ PageUp)")},
    });

    addCategory(tr("จัดการ Playlist"), {}, {
        {"+",         tr("ย้ายเพลงแถวที่เลือกลงหนึ่งตำแหน่ง")},
        {"-",         tr("ย้ายเพลงแถวที่เลือกขึ้นหนึ่งตำแหน่ง")},
    });

    addCategory(tr("ปุ่มลัด Ctrl+..."), {}, {
        {"Ctrl+↑",    tr("คีย์เพลง +1 · ไม่มีเฟรมเปิด: ระดับเสียง +5")},
        {"Ctrl+↓",    tr("คีย์เพลง -1 · ไม่มีเฟรมเปิด: ระดับเสียง -5")},
        {"Ctrl+→",    tr("BPM Speed +1 (เฟรมค้นหา/playlist)")},
        {"Ctrl+←",    tr("BPM Speed -1 (เฟรมค้นหา/playlist)")},
        {"Ctrl+X",    tr("ล้างช่องค้นหา (เฟรมค้นหาเปิดอยู่)")},
        {"Ctrl+Delete", tr("ลบเพลงออกจากฐานข้อมูล (เฟรมค้นหาเปิดอยู่)")},
        {"Ctrl+S",    tr("บันทึก playlist เป็นไฟล์ .handypl (playlist เปิดอยู่)")},
        {"Ctrl+O",    tr("โหลดไฟล์ playlist (playlist เปิดอยู่)")},
        {"Ctrl+=",    tr("ย้ายเพลงแถวที่เลือกลงหนึ่งตำแหน่ง (เหมือน +)")},
        {"Ctrl+-",    tr("ย้ายเพลงแถวที่เลือกขึ้นหนึ่งตำแหน่ง (เหมือน -)")},
    });

    addCategory(tr("กลองสด (Drum Pads)"),
                tr("กดปุ่ม = เสียงดัง · ปล่อยปุ่ม = ตัดเสียง"), {
        {"Ctrl+M",    tr("Bass Drum (กระเดื่อง)")},
        {"Ctrl+K",    tr("Snare")},
        {"Ctrl+J",    tr("Hi-Hat ปิด")},
        {"Ctrl+H",    tr("Hi-Hat เปิด")},
        {"Ctrl+L",    tr("Cowbell")},
        {"Ctrl+U",    tr("Tambourine")},
        {"Ctrl+I",    tr("Tom 1")},
        {"Ctrl+O",    tr("Tom 2 (เมื่อ playlist ไม่ได้เปิดอยู่)")},
        {"Ctrl+P",    tr("Crash Cymbal")},
    });

    tree->expandAll();
    tree->scrollToTop();
}

HotkeysDialog::~HotkeysDialog()
{
    delete ui;
}

void HotkeysDialog::on_btnClose_clicked()
{
    this->close();
}
