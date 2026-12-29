// N2 (29/12) : la colonne des groupes garde sa largeur quand on change de projet ou de groupe (un nom long l'elargissait),
// champs de texte avec un vrai fond et un vrai contour (transparents sur Mac dans une vue detachee), taille du texte de Notes.
#include "harness.h"
#include <QDockWidget>
#include <QPlainTextEdit>
#include <QScrollArea>
#include <QWheelEvent>

namespace
{
QString saveAs (MainWindow& w, const QString& dir, const QString& name)
{
    QString error;
    w.project.name = name;
    w.project.fromApp (w.sequencer, w.state, 120);
    ft::check (w.project.save (dir, error), "projet " + name + " enregistre " + error);
    return w.project.file;
}

void wheel (QWidget* on, int delta, Qt::KeyboardModifiers mods, Qt::ScrollPhase phase = Qt::NoScrollPhase)
{
    QWheelEvent e (QPointF (5, 5), on->mapToGlobal (QPointF (5, 5)), {}, { 0, delta }, Qt::NoButton, mods, phase, false);
    QApplication::sendEvent (on, &e);
}
}

FT_TEST_MAIN ("n2_test", {
    const QString shotDir = qEnvironmentVariable ("SHOT_DIR", QDir::tempPath());
    QTemporaryDir tmp;
    QDir().mkpath (shotDir);
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    ft::wait (600);

    ft::section ("1. Largeur de la colonne des groupes");
    const QString plain = saveAs (*w, tmp.path(), "COURT");
    for (int g = 0; g < 16; ++g)
        w->state.groupLabel[(size_t) g] = "DRUMS MASCHINE W";
    for (int i = 0; i < 256; ++i)
        w->state.soundLabel[(size_t) i] = "PERCUSSION LONGUE W";
    for (int i = 0; i < 8; ++i)
        w->sequencer.setPatternName (0, i, "PATTERN AU NOM LONG W");
    const QString wide = saveAs (*w, tmp.path(), "UN NOM DE PROJET ASSEZ LONG");
    const auto sizes = [&]
    {
        QStringList out;
        for (auto* d : w->findChildren<QDockWidget*>())
            if (d->isVisible() && ! d->isFloating())
                out << QString ("%1 %2/%3").arg (d->objectName()).arg (d->width()).arg (d->minimumSizeHint().width());
        return out.join (", ");
    };
    ft::check (w->openProjectFile (plain, true), "projet aux noms courts");
    ft::wait (300);
    w->resizeDocks ({ w->groupColDock }, { 210 }, Qt::Horizontal);
    ft::wait (200);
    const QString before = sizes();
    ft::check (w->groupColDock->width() == 210, QString ("la colonne fait 210 : %1").arg (w->groupColDock->width()));
    ft::check (w->openProjectFile (wide, true), "projet aux noms longs");
    ft::wait (400);
    ft::check (w->groupColDock->width() == 210 && w->patternSelDock->width() == 210, QString ("noms longs : toujours 210 (avant : 306) : %1").arg (w->groupColDock->width()));
    ft::check (sizes() == before, "aucune vue ne change de largeur ni de largeur minimale\n     " + before + "\n     " + sizes());
    for (int g : { 3, 9, 0 })
    {
        w->selectGroup (g);
        ft::wait (120);
        ft::check (w->groupColDock->width() == 210, QString ("groupe %1 choisi : 210").arg (g));
    }
    bool inside = true, cut = true;
    for (auto* b : w->groupColDock->findChildren<QPushButton*>())
        if (b->property ("groupAbs").isValid())
        {
            inside &= b->visibleRegion().boundingRect().width() == b->width();
            b->grab();
            cut &= b->text().contains ("DRUMS MASCHINE W") && b->toolTip() == b->text();
        }
    ft::check (inside, "les boutons des groupes tiennent dans la colonne (noms coupes)");
    ft::check (cut, "bouton coupe : le nom entier dans l'info-bulle");
    QLabel* title = nullptr;
    for (auto* l : w->patternSelPanel->findChildren<QLabel*>())
        if (l->property ("patternsTitle").toBool())
            title = l;
    w->grab().save (shotDir + "/n2_colonne.png");
    ft::check (title && title->text().contains ("DRUMS MASCHINE W") && title->toolTip() == title->text(), "titre coupe : le nom entier dans l'info-bulle");
    ft::check (w->openProjectFile (plain, true), "retour aux noms courts");
    ft::wait (300);
    w->patternSelPanel->grab();
    ft::check (w->groupColDock->width() == 210 && title && title->toolTip().isEmpty(), "210, et plus d'info-bulle (le titre tient)");

    ft::section ("2. Champs de texte : fond et contour pleins, vue detachee et agrandie");
    auto* notes = w->findChild<QPlainTextEdit*> ("notesText");
    auto* chords = w->findChild<QLineEdit*> ("notesChords0");
    auto* important = w->findChild<QLineEdit*> ("notesImportant");
    w->notesDock->show();
    w->notesDock->raise();
    w->notesDock->setFloating (true);
    ft::wait (300);
    w->notesDock->resize (900, 700);
    ft::wait (200);
    for (QWidget* f : std::initializer_list<QWidget*> { chords, notes })
    {
        const QImage img = f->grab().toImage().convertToFormat (QImage::Format_ARGB32);
        const int mx = img.width() / 2, my = img.height() / 2;
        bool line = true;
        for (const QPoint p : { QPoint (mx, 0), QPoint (mx, img.height() - 1), QPoint (0, my), QPoint (img.width() - 1, my) })
            line &= img.pixelColor (p) == QColor (0x4a, 0x4a, 0x56);
        ft::check (line && img.pixelColor (mx, my) == QColor (0x15, 0x15, 0x1a), f->objectName() + " : contour et fond dessines par l'appli, sans transparence");
    }
    ft::check (important->grab().toImage().pixelColor (important->width() / 2, 0) == QColor (0xb0, 0x80, 0x20), "Important garde son contour ambre");

    ft::section ("3. Taille du texte : A-, A+, Cmd + molette");
    auto* smaller = w->findChild<QPushButton*> ("notesSmaller");
    auto* bigger = w->findChild<QPushButton*> ("notesBigger");
    const auto px = [&] { return QFontInfo (notes->font()).pixelSize(); };
    ft::check (px() == 13 && ! smaller->isEnabled() && bigger->isEnabled(), QString ("au depart : 13, comme avant : %1").arg (px()));
    w->state.notes.notes = "Couplet : calme\nRefrain : fort";
    w->state.notes.chords[0] = "Dm  A7  Dm  Gm";
    w->state.notes.important = "Entrer sur le 3e temps";
    w->notesRefresh (true);
    w->notesDock->grab().save (shotDir + "/n2_notes_13.png");
    const int high = chords->height();
    bigger->click();
    bigger->click();
    ft::wait (60);
    ft::check (px() == 18 && QFontInfo (chords->font()).pixelSize() == 18 && chords->height() > high, QString ("A+ deux fois : 18, les champs grandissent : %1 -> %2").arg (high).arg (chords->height()));
    ft::check (QFontInfo (bigger->font()).pixelSize() == 13, "les boutons gardent leur taille");
    wheel (notes->viewport(), 120, Qt::ControlModifier);
    ft::check (px() == 22, "Cmd + molette dans le champ Notes : 22");
    wheel (chords, -60, Qt::ControlModifier);
    ft::check (px() == 22, "un demi-cran : rien");
    wheel (chords, -60, Qt::ControlModifier);
    ft::check (px() == 18, "un cran vers le bas : 18");
    wheel (notes->viewport(), 120, Qt::NoModifier);
    wheel (notes->viewport(), 480, Qt::ControlModifier, Qt::ScrollMomentum);
    ft::check (px() == 18, "molette seule, ou elan du trackpad : la taille ne change pas");
    for (int i = 0; i < 9; ++i)
        bigger->click();
    ft::wait (60);
    ft::check (px() == 40 && ! bigger->isEnabled(), "au plus grand : 40");
    ft::check (notes->toPlainText() == "Couplet : calme\nRefrain : fort" && chords->text() == "Dm  A7  Dm  Gm", "le texte n'a pas change");
    w->notesDock->grab().save (shotDir + "/n2_notes_40.png");
    ft::check (QSettings().value ("notes/textSize").toInt() == 40, "taille gardee");
    w->notesDock->setFloating (false);
    ft::wait (200);
    w->grab().save (shotDir + "/n2_fenetre_40.png");
    ft::check (w->groupColDock->width() == 210, "remise dans la fenetre : la colonne ne bouge pas");
    w.reset();
    auto again = ft::makeWindow (false);
    ft::check (QFontInfo (again->findChild<QPlainTextEdit*> ("notesText")->font()).pixelSize() == 40, "au lancement suivant : 40");
    again->engine->process.kill();
})
