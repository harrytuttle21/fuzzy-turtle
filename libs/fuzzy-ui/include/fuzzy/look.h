// fuzzy-ui : changer de theme en direct (31/12/2026). Le choix de l'utilisateur, et des styles qui se refont tout seuls. Licence : GPLv3.
//
//   T::dress (label, [] { return "color: " + T::css (T::soft) + ";"; });       au lieu de setStyleSheet
//   T::tellSystem (choice); T::wear (T::lookOf (choice), style);      au depart et a chaque changement ; style rend la feuille de l'appli
//   T::follow (fenetre, choice, wear);                                l'ordinateur ou le Hub change : wear est rappele
//
// Le theme commun (TH1) : regle dans le Hub, garde dans un petit fichier que les applis reglees sur « Same as Fuzzy Hub » lisent et surveillent.
#pragma once
#include "theme.h"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QPalette>
#include <QSaveFile>
#include <QStandardPaths>
#include <QStyleHints>
#include <QVariant>
#include <QWidget>

#include <functional>
#include <memory>

namespace fuzzy::theme
{
enum class Choice { dark, light, contrast, system, hub };
inline QString choiceName (Choice c) { return c == Choice::light ? "light" : c == Choice::contrast ? "contrast" : c == Choice::system ? "system" : c == Choice::hub ? "hub" : "dark"; }
inline Choice choiceFrom (const QString& n)
{
    for (Choice c : { Choice::light, Choice::contrast, Choice::system, Choice::hub }) if (n == choiceName (c)) return c;
    return Choice::dark;                             // rien de choisi, ou un nom inconnu
}
inline QString commonFile()
{
    const QString test = qEnvironmentVariable ("FUZZY_THEME_FILE");
    return ! test.isEmpty() ? test : QStandardPaths::writableLocation (QStandardPaths::GenericDataLocation) + "/Fuzzy Turtle Software/theme.json";
}
inline Choice commonChoice()                          // pas de fichier, ou illisible : sombre
{
    QFile f (commonFile());
    if (! f.open (QIODevice::ReadOnly)) return Choice::dark;
    const Choice c = choiceFrom (QJsonDocument::fromJson (f.read (4096)).object().value ("theme").toString());
    return c == Choice::hub ? Choice::dark : c;
}
inline bool shareChoice (Choice c)                    // le Hub seulement
{
    if (QFile::exists (commonFile()) && commonChoice() == c) return true;
    QDir().mkpath (QFileInfo (commonFile()).absolutePath());
    QSaveFile f (commonFile());                       // ecrit a cote puis mis en place : jamais lu a moitie
    if (! f.open (QIODevice::WriteOnly)) return false;
    f.write (QJsonDocument (QJsonObject { { "format", "fuzzy-theme" }, { "version", 1 }, { "theme", choiceName (c) } }).toJson());
    return f.commit();
}
inline Choice meant (Choice c) { return c == Choice::hub ? commonChoice() : c; }

// La barre de titre et les fenetres du systeme suivent le choix (Qt 6.8 au moins). A appeler quand le choix change, avant lookOf
inline void tellSystem (Choice c)
{
    c = meant (c);
#if QT_VERSION >= QT_VERSION_CHECK (6, 8, 0)
    QGuiApplication::styleHints()->setColorScheme (c == Choice::system ? Qt::ColorScheme::Unknown : c == Choice::light ? Qt::ColorScheme::Light : Qt::ColorScheme::Dark);
#endif
}
inline Look lookOf (Choice c)                         // le theme a montrer
{
    c = meant (c);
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
// A appeler une fois, la fenetre construite. choice : le reglage de l'appli ; change : apply et wear, comme quand l'utilisateur choisit
inline void follow (QObject* owner, const std::function<Choice()>& choice, const std::function<void()>& change)
{
#if QT_VERSION >= QT_VERSION_CHECK (6, 5, 0)
    QObject::connect (QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged, owner, [choice, change] { if (meant (choice()) == Choice::system) change(); });
#endif
    const QString file = commonFile(), folder = QFileInfo (file).absolutePath();
    QDir().mkpath (folder);
    auto* eye = new QFileSystemWatcher ({ folder }, owner);
    if (QFile::exists (file)) eye->addPath (file);
    auto was = std::make_shared<Choice> (commonChoice());
    const auto look = [=]
    {
        if (! eye->files().contains (file) && QFile::exists (file)) eye->addPath (file);              // remplace : a surveiller de nouveau
        const Choice c = commonChoice();
        if (c == *was) return;
        *was = c;
        if (choice() != Choice::hub) return;
        tellSystem (Choice::hub);
        change();
    };
    QObject::connect (eye, &QFileSystemWatcher::directoryChanged, owner, look);
    QObject::connect (eye, &QFileSystemWatcher::fileChanged, owner, look);
    QObject::connect (qApp, &QGuiApplication::applicationStateChanged, owner, look);                   // un changement manque se rattrape en revenant sur l'appli
}
}
