// 23/12 : affichage : Settings s'ouvre assez grande (rien d'ecrase), garde sa taille ; petites listes deroulantes lisibles.
#include "harness.h"
#include "settings_dialog.h"

namespace
{
// Tous les champs visibles de la page ont-ils au moins leur hauteur normale ?
QString squashed (QWidget* root)
{
    QStringList bad;
    for (QWidget* x : root->findChildren<QWidget*>())
        if (x->isVisible() && (qobject_cast<QComboBox*> (x) || qobject_cast<QPushButton*> (x) || qobject_cast<QLineEdit*> (x) || qobject_cast<QSpinBox*> (x))
            && ! qobject_cast<QLineEdit*> (x->parentWidget() ? x : nullptr) && x->height() < x->minimumSizeHint().height())
            bad << QString ("%1 %2/%3").arg (x->metaObject()->className()).arg (x->height()).arg (x->minimumSizeHint().height());
    return bad.join (", ");
}
}

FT_TEST_MAIN ("p3b1_display_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    const auto withSettings = [&] (int page, const std::function<void (SettingsDialog*)>& look)
    {
        QTimer::singleShot (250, w.get(), [&]
        {
            auto* d = qobject_cast<SettingsDialog*> (QApplication::activeModalWidget());
            ft::check (d != nullptr, "Settings ouverte");
            if (d)
            {
                look (d);
                d->accept();
            }
        });
        w->openSettings (page);
        ft::wait (30);
    };
    ft::section ("1. Settings");
    QSize first;
    withSettings (-1, [&] (SettingsDialog* d)
    {
        first = d->size();
        d->grab().save ("p3b1_general.png");
        ft::check (squashed (d).isEmpty(), QString ("General : rien d'ecrase (%1 x %2) %3").arg (d->width()).arg (d->height()).arg (squashed (d)));
        for (const char* title : { "Audio", "Layout", "Colors", "Keys", "MIDI", "MIDI Learn", "Hardware", "Plugins" })
        {
            d->showPage (QString (title));
            ft::wait (30);
            ft::check (squashed (d).isEmpty(), QString (title) + " " + squashed (d));
        }
        d->grab().save ("p3b1_plugins.png");
        d->showPage (QString ("General"));
        d->resize (700, 460);
        ft::wait (30);
        ft::check (squashed (d).isEmpty() && d->height() == 460, QString ("reduite a la main (%1 x %2) : une barre de defilement, rien d'ecrase").arg (d->width()).arg (d->height()));
        d->grab().save ("p3b1_reduite.png");
    });
    withSettings (-1, [&] (SettingsDialog* d) { ft::check (d->size() == QSize (700, 460), "taille choisie gardee"); d->resize (first); });
    withSettings (-1, [&] (SettingsDialog* d) { ft::check (d->size() == first, "remise a la bonne taille"); });

    ft::section ("2. Liste Notes / Pads du clavier");
    auto* box = w->findChild<QComboBox*> ("pcMode");
    ft::check (box != nullptr, "trouvee");
    box->setFixedWidth (54);                         // comme sur Mac : plus etroite que ses choix
    box->showPopup();
    ft::wait (60);
    auto* view = box->view();
    ft::check (view->window()->width() >= view->sizeHintForColumn (0) + 20 && view->window()->width() > 54,
               QString ("liste ouverte : %1 px pour %2").arg (view->window()->width()).arg (view->sizeHintForColumn (0)));
    view->window()->grab().save ("p3b1_liste.png");
    box->hidePopup();
})
