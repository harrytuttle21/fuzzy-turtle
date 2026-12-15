// Lot 5 (09/12) : vue Status supprimee ; etat de la Maschine dans Preferences > Hardware, etat du
// moteur dans Preferences > Audio, partie SOUND en haut de l'onglet Sound. Et le test des petits
// redimensionnements : on parcourt les vues et on mesure les panneaux (aucun ne doit bouger).
#include <QTemporaryDir>
#include "harness.h"

namespace {

using Sizes = QMap<QString, QRect>;

Sizes measure (MainWindow& w)
{
    Sizes s;
    for (auto* d : w.findChildren<QDockWidget*>())
        if (d->isVisible() && ! d->isFloating() && d->geometry().x() >= 0 && d->geometry().y() >= 0)   // onglet cache : hors de l'ecran
            s[d->objectName()] = d->geometry();
    s["<window>"] = w.geometry();
    if (auto* bar = w.findChild<QStatusBar*>())     // sans la creer (statusBar() la creerait)
        s["<statusbar>"] = bar->geometry();
    return s;
}

// Compare avec la derniere mesure de chaque panneau visible ; renvoie les changements
QStringList moved (Sizes& last, const Sizes& now)
{
    QStringList out;
    for (auto it = now.cbegin(); it != now.cend(); ++it)
    {
        if (last.contains (it.key()) && last[it.key()] != it.value())
        {
            const QRect a = last[it.key()], b = it.value();
            out << QString ("%1 %2x%3+%4+%5 -> %6x%7+%8+%9").arg (it.key())
                       .arg (a.width()).arg (a.height()).arg (a.x()).arg (a.y())
                       .arg (b.width()).arg (b.height()).arg (b.x()).arg (b.y());
        }
        last[it.key()] = it.value();
    }
    return out;
}

void clickTab (QTabBar* bar, const QString& text)
{
    if (! bar)
        return;
    for (int i = 0; i < bar->count(); ++i)
        if (bar->tabText (i).remove ('&') == text)
            bar->setCurrentIndex (i);
}

QTabBar* barWith (QWidget& root, const QString& text)
{
    for (auto* bar : root.findChildren<QTabBar*>())
        for (int i = 0; i < bar->count(); ++i)
            if (bar->tabText (i).remove ('&') == text && bar->isVisible())
                return bar;
    return nullptr;
}

} // namespace

FT_TEST_MAIN ("lot5_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    ft::wait (300);
    Sizes first = measure (*w);                      // avant tout message

    ft::section ("Barre d'etat presente des le depart (sinon la fenetre se tasse au 1er message)");
    ft::check (w->findChild<QStatusBar*>() && w->findChild<QStatusBar*>()->isVisible(), "barre d'etat visible au depart");

    ft::section ("Plus de vue Status");
    bool status = false;
    for (auto* d : w->findChildren<QDockWidget*>())
        status |= d->objectName() == "statusDock" || d->windowTitle() == "Status";
    ft::check (! status, "aucun panneau Status");
    QMenu view;
    w->buildViewMenu (&view);
    bool ctrlI = false;
    for (QAction* a : view.actions())
        ctrlI |= a->shortcut() == QKeySequence ("Ctrl+I") || a->text().remove ('&') == "Status";
    ft::check (! ctrlI, "menu View : ni Status ni Ctrl+I");

    ft::section ("Onglet Sound : pas de ligne du son en plus (retour 09/12 : le titre et Play suffisent)");
    w->selectSound (3);
    ft::wait (40);
    bool line = false;
    for (auto* l : w->findChildren<QLabel*>())
        line |= l->text().contains ("the keyboard plays this sound");
    ft::check (! line, "plus de ligne « the keyboard plays this sound »");

    ft::section ("Preferences > Audio : etat du moteur ; Hardware : etat de la Maschine");
    w->setEngineText ("Audio engine: running — TEST");
    w->setMaschineText ("Maschine MK3: TEST");
    QString audioText, hwText, buttonText, longSize;
    bool longOk = false;
    QTimer::singleShot (300, [&]
    {
        if (auto* d = qobject_cast<SettingsDialog*> (QApplication::activeModalWidget()))
        {
            for (auto* f : d->findChildren<QFormLayout*>())   // comme le style du Mac : les champs restent a leur taille
                f->setFieldGrowthPolicy (QFormLayout::FieldsStayAtSizeHint);
            d->adjustSize();
            d->resize (880, 560);
            QApplication::processEvents();
            audioText = d->engineStatus->text();
            d->tabs->setCurrentIndex (d->tabs->count() - 1);
            for (int i = 0; i < d->tabs->count(); ++i)
                if (d->tabs->tabText (i) == "Hardware")
                    d->tabs->setCurrentIndex (i);
            QApplication::processEvents();
            hwText = w->maschineLabel ? w->maschineLabel->text() : QString();
            buttonText = w->maschineButton ? w->maschineButton->text() : QString();
            d->tabs->currentWidget()->grab().save ("lot5_hardware.png");
            d->grab().save ("lot5_settings_hw.png");
            d->tabs->setCurrentIndex (0);
            for (int i = 0; i < d->tabs->count(); ++i)
                if (d->tabs->tabText (i) == "Audio")
                    d->tabs->setCurrentIndex (i);
            QApplication::processEvents();
            d->grab().save ("lot5_settings_audio.png");
            w->setEngineText ("Audio engine: running \u2014 MiniFuse 4 (USB Audio Class 2.0), 48000 Hz, buffer 256, latency 12.3 ms, 3 dropouts");
            QApplication::processEvents();
            d->grab().save ("lot5_settings_audio_long.png");
            longOk = d->engineStatus->height() >= d->engineStatus->heightForWidth (d->engineStatus->width()) - 1
                     && d->engineStatus->width() > 300;
            longSize = QString ("%1 x %2 (il faut %3)").arg (d->engineStatus->width()).arg (d->engineStatus->height())
                           .arg (d->engineStatus->heightForWidth (d->engineStatus->width()));
            w->setEngineText ("Audio engine: stopped");
            audioText += " | " + d->engineStatus->text();
            d->accept();
        }
    });
    w->openSettings (0);
    ft::check (audioText.startsWith ("Audio engine: running — TEST | Audio engine: stopped"), "Audio : " + audioText);
    ft::check (hwText == "Maschine MK3: TEST", "Hardware : " + hwText);
    ft::check (longOk, "texte long du moteur visible en entier : " + longSize);
    ft::check (buttonText == "Connect" || buttonText == "Give back to NI", "bouton : " + buttonText);
    ft::check (w->engineLabel.isNull() && w->maschineLabel.isNull(), "boite fermee : plus de label (pas de plantage)");
    w->setEngineText ("x");
    w->setMaschineText ("y");
    ft::check (true, "textes changes boite fermee : OK");

    // ------------------------------------------------------------ redimensionnements
    ft::section ("Parcours des vues : aucun panneau ne doit changer de taille");
    Sizes last = first;                              // depuis le depart (messages compris)
    QStringList all;
    auto step = [&] (const QString& what, const std::function<void()>& f)
    {
        f();
        ft::wait (250);
        const QStringList m = moved (last, measure (*w));
        if (! m.isEmpty())
            all << what + " : " + m.join ("; ");
    };
    QTabBar* top = ft::topTabs (*w);
    const QStringList topNames { "Piano Roll", "Patterns", "Tracker", "Mixer", "Mix Sounds", "Scenes", "Songs", "Multi Audio", "Piano Roll" };
    for (int round = 0; round < 2; ++round)          // 2e tour : les tailles ont eu le temps de se poser
    {
        for (const QString& n : topNames)
            step ("onglet " + n, [&] { clickTab (top, n); });
        for (const QString& n : { QString ("Roll"), QString ("Steps"), QString ("Track"), QString ("Roll") })
            step ("mode " + n, [&] {
                clickTab (top, "Piano Roll");
                for (auto* b : w->findChildren<QAbstractButton*>())
                    if (b->text() == n && b->isCheckable() && b->isVisible() && b->width() <= 80)
                        b->click();
            });
        if (QTabBar* left = barWith (*w, "Sound"))
            for (int i = 0; i < left->count(); ++i)
                step ("onglet du bas " + left->tabText (i), [&] { left->setCurrentIndex (i); });
        step ("Keyboard", [&] { w->setPadKeyboard (true); });
        step ("Pad mode", [&] { w->setPadKeyboard (false); });
        for (int g : { 1, 2, 0 })
            step (QString ("groupe %1").arg (g), [&] { w->selectGroup (g); });
        for (int s : { 5, 12, 1 })
            step (QString ("son %1").arg (s), [&] { w->selectSound (s); });
        if (round == 0)
        {
            for (const QString& line : all)
                std::printf ("    (1er tour) %s\n", qPrintable (line));
            all.clear();                             // 1er tour : mise en place
        }
    }
    ft::section ("Ouvrir un projet");
    QTemporaryDir tmp;
    {
        Project p;
        p.fromApp (w->sequencer, w->state, 120);
        p.name = "STAB";
        QString err;
        ft::check (p.save (tmp.path(), err), "projet ecrit " + err);
        step ("ouvrir le projet", [&] { w->openProjectFile (p.file, true); });
        step ("ouvrir encore", [&] { w->openProjectFile (p.file, true); });
    }
    for (const QString& line : all)
        std::printf ("    %s\n", qPrintable (line));
    ft::check (all.isEmpty(), QString ("%1 changement(s) de taille").arg (all.size()));
    w->grab().save ("lot5_window.png");
    if (QTabBar* left = barWith (*w, "Sound"))
        clickTab (left, "Sound");
    ft::wait (200);
    for (auto* d : w->findChildren<QDockWidget*>())
        if (d->objectName() == "soundDock")
            d->grab().save ("lot5_sound_tab.png");
})
