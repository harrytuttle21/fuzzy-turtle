// Fuzzy VJing Player — les apercus et les 16 emplacements. Licence : GPLv3.
#pragma once
#include "bank.h"

#include <QWidget>

class Preview : public QWidget                        // toujours en 16:9
{
public:
    explicit Preview (const QColor& line, QWidget* parent = nullptr);
    void show (const QImage& i) { image = i; update(); }
    void setLine (const QColor& c) { if (c != line) { line = c; update(); } }
    using QWidget::show;
    QImage image;
    QSize sizeHint() const override { return { 320, 180 }; }
protected:
    void paintEvent (QPaintEvent*) override;
private:
    QColor line;
};

class Pads : public QWidget
{
    Q_OBJECT
public:
    explicit Pads (Bank& bank, QWidget* parent = nullptr);
    // La case 0 est en bas a gauche, comme le pad 1 de la Maschine
    static int cellOf (int slot) { return (3 - slot / 4) * 4 + slot % 4; }
    static int slotOf (int cell) { return (3 - cell / 4) * 4 + cell % 4; }
    QRect rectOf (int slot) const;
    int slotAt (QPoint p) const;
    void setKeys (const QString& k) { keys = k; update(); }        // 16 lettres, dans l'ordre des emplacements
    void setPlaying (int a, int b);
    void setSelected (int i) { selected = i; update(); }
    void setLive (bool on) { live = on; setAcceptDrops (! on); update(); }         // plus grand, et rien ne se deplace
    int playing[2] { -1, -1 };
    int selected = -1;
signals:
    void pressed (int slot);
    void menuAsked (int slot, QPoint global);
    void dropped (int slot, const QStringList& files);
    void moved (int from, int to);
protected:
    void paintEvent (QPaintEvent*) override;
    void mousePressEvent (QMouseEvent*) override;
    void mouseMoveEvent (QMouseEvent*) override;
    void contextMenuEvent (QContextMenuEvent*) override;
    void dragEnterEvent (QDragEnterEvent*) override;
    void dragMoveEvent (QDragMoveEvent*) override;
    void dragLeaveEvent (QDragLeaveEvent*) override;
    void dropEvent (QDropEvent*) override;
    bool event (QEvent*) override;
private:
    Bank& bank;
    QString keys;
    bool live = false;
    int over = -1, grabbed = -1;
    QPoint pressedAt;
};
