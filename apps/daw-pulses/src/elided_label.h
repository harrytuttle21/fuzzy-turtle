// Fuzzy John DAW Pulses — un titre ou un bouton qui se coupe avec « ... » au lieu d'elargir son panneau (N2).
// Un QLabel ordinaire exige la largeur de tout son texte : un nom de groupe long poussait toute la colonne de gauche,
// et elle ne revenait pas ensuite. Le texte entier est dans l'info-bulle quand il est coupe. Licence : GPLv3.
#pragma once
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QStyle>
#include <QStylePainter>
#include <QStyleOptionButton>

class ElidedLabel : public QLabel
{
public:
    using QLabel::QLabel;
    QSize minimumSizeHint() const override { return { 0, QLabel::minimumSizeHint().height() }; }

protected:
    void paintEvent (QPaintEvent*) override
    {
        const QString shown = fontMetrics().elidedText (text(), Qt::ElideRight, contentsRect().width());
        if (const QString tip = shown == text() ? QString() : text(); tip != toolTip())
            setToolTip (tip);
        QPainter p (this);
        style()->drawItemText (&p, contentsRect(), (int) alignment(), palette(), isEnabled(), shown, foregroundRole());
    }
};

// Un bouton dont le texte est a gauche, avec 6 points de marge (colonne des groupes)
class ElidedButton : public QPushButton
{
public:
    using QPushButton::QPushButton;
    QSize minimumSizeHint() const override { return { 0, QPushButton::minimumSizeHint().height() }; }

    // 31/12 : un petit repere a droite (« MIDI »), explique dans l'info-bulle ; le nom se coupe avant lui
    void setBadge (const QString& text, const QString& tip, const QColor& color)
    {
        if (text == badge && tip == badgeTip && color == badgeColor)
            return;
        badge = text;
        badgeTip = tip;
        badgeColor = color;
        update();
    }
    QString badgeText() const { return badge; }

protected:
    void paintEvent (QPaintEvent*) override
    {
        ensurePolished();
        QStyleOptionButton o;
        initStyleOption (&o);
        QFont small = font();
        small.setPixelSize (10);
        const int room = badge.isEmpty() ? 0 : QFontMetrics (small).horizontalAdvance (badge) + 8;
        o.text = fontMetrics().elidedText (text(), Qt::ElideRight, width() - 16 - room);
        QStringList tips;
        if (o.text != text())
            tips << text();
        if (! badge.isEmpty())
            tips << badgeTip;
        if (const QString tip = tips.join ('\n'); tip != toolTip())
            setToolTip (tip);
        QStylePainter p (this);
        p.drawControl (QStyle::CE_PushButton, o);
        if (room > 0)
        {
            p.setFont (small);
            p.setPen (badgeColor);
            p.drawText (rect().adjusted (0, 0, -8, 0), Qt::AlignRight | Qt::AlignVCenter, badge);
        }
    }

private:
    QString badge, badgeTip;
    QColor badgeColor;
};
