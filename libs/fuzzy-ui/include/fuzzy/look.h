// fuzzy-ui : changer de theme en direct (31/12/2026). Le choix de l'utilisateur, et des styles qui se refont tout seuls. Licence : GPLv3.
//
//   T::dress (label, [] { return "color: " + T::css (T::soft) + ";"; });       au lieu de setStyleSheet
//   T::tellSystem (choice); T::wear (T::lookOf (choice), style);      au depart et a chaque changement ; style rend la feuille de l'appli
#pragma once
#include "theme.h"

#include <QApplication>
#include <QLabel>
#include <QPalette>
#include <QStyleHints>
#include <QVariant>
#include <QWidget>

#include <functional>

namespace fuzzy::theme
{
enum class Choice { dark, light, contrast, system };
inline QString choiceName (Choice c) { return c == Choice::light ? "light" : c == Choice::contrast ? "contrast" : c == Choice::system ? "system" : "dark"; }
inline Choice choiceFrom (const QString& n)
{
    for (Choice c : { Choice::light, Choice::contrast, Choice::system }) if (n == choiceName (c)) return c;
    return Choice::dark;                             // rien de choisi, ou un nom inconnu
}
// La barre de titre et les fenetres du systeme suivent le choix (Qt 6.8 au moins). A appeler quand le choix change, avant lookOf
inline void tellSystem (Choice c)
{
#if QT_VERSION >= QT_VERSION_CHECK (6, 8, 0)
    QGuiApplication::styleHints()->setColorScheme (c == Choice::system ? Qt::ColorScheme::Unknown : c == Choice::light ? Qt::ColorScheme::Light : Qt::ColorScheme::Dark);
#else
    (void) c;
#endif
}
inline Look lookOf (Choice c)                         // le theme a montrer
{
    if (c != Choice::system) return c == Choice::light ? Look::light : c == Choice::contrast ? Look::contrast : Look::dark;
#if QT_VERSION >= QT_VERSION_CHECK (6, 5, 0)
    return QGuiApplication::styleHints()->colorScheme() == Qt::ColorScheme::Light ? Look::light : Look::dark;
#else
    return QGuiApplication::palette().color (QPalette::Window).lightness() > 127 ? Look::light : Look::dark;
#endif
}

struct Sheet { std::function<QString()> make; };
inline void dress (QWidget* w, std::function<QString()> make)
{
    w->setStyleSheet (make());
    w->setProperty ("fuzzySheet", QVariant::fromValue (Sheet { std::move (make) }));
}
inline void wear (Look l, const std::function<QString()>& style)
{
    const auto words = [] { return QStringList { css (text), css (soft), css (orangeText), css (alert) }; };              // celles ecrites dans les textes : <b style='color:...'>
    const QStringList was = words();
    apply (l);
    const QStringList now = words();
    qApp->setStyleSheet (style());
    const auto all = QApplication::allWidgets();
    for (QWidget* w : all)
    {
        if (const QVariant v = w->property ("fuzzySheet"); v.isValid()) w->setStyleSheet (v.value<Sheet>().make());
        if (auto* t = qobject_cast<QLabel*> (w); t != nullptr && t->text().contains ("color:#"))
        {
            QString s = t->text();
            for (int i = 0; i < was.size(); ++i) s.replace ("color:" + was[i], QString ("color:@%1").arg (i));
            for (int i = 0; i < now.size(); ++i) s.replace (QString ("color:@%1").arg (i), "color:" + now[i]);
            t->setText (s);
        }
        w->update();                                 // ce qui se dessine a la main
    }
}
}
