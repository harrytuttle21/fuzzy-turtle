// V6u1 (11/12) : Export / Import Group garde le nom donne a un son (V6r).
//   - l'export ecrit « label » seulement pour un son renomme ;
//   - l'import relit « label » ;
//   - ancien fichier (sans « label ») : « name » repris seulement s'il differe du nom automatique.
#include "harness.h"

#include <QJsonDocument>
#include <QTemporaryDir>

namespace {
QJsonObject readJson (const QString& path)
{
    QFile f (path);
    f.open (QIODevice::ReadOnly);
    return QJsonDocument::fromJson (f.readAll()).object();
}
}

FT_TEST_MAIN ("v6u1_group_label_test", {
    ft::FakeEngine fake;
    auto w = ft::makeWindow();
    ft::wait (100);
    QTemporaryDir tmp;
    const auto at = [] (int g, int p) { return (size_t) session::State::index (g, p); };

    ft::section ("Export : cle label seulement pour un son renomme");
    w->state.group = 0;
    w->selectGroup (0);
    w->state.soundLabel[at (0, 5)] = "Lead Bass";
    const QString autoName2 = w->padName (0, 2);
    const QString gfile = tmp.filePath ("grp.fzgroup");
    ft::check (w->exportGroupTo (gfile, false), "groupe exporte");
    QJsonObject doc = readJson (gfile);
    QJsonObject snd = doc["sounds"].toObject();
    ft::check (snd["5"].toObject()["label"].toString() == "Lead Bass", "son 5 : label « Lead Bass »");
    ft::check (! snd["2"].toObject().contains ("label"), "son 2 (nom automatique) : pas de label");
    ft::check (snd["2"].toObject()["name"].toString() == autoName2, "son 2 : name = nom affiche (comme avant)");

    ft::section ("Import : le nom donne revient");
    w->state.group = 1;
    w->selectGroup (1);
    w->importGroupFrom (gfile, doc);
    ft::wait (80);
    ft::check (w->state.soundLabel[at (1, 5)] == "Lead Bass", "groupe B, son 5 : « Lead Bass »");
    ft::check (w->padName (1, 5) == "Lead Bass", "nom affiche : « Lead Bass »");
    ft::check (w->state.soundLabel[at (1, 2)].isEmpty(), "groupe B, son 2 : pas de nom donne (suit le sample)");

    ft::section ("Ancien fichier (sans label) : name repris s'il differe du nom automatique");
    QJsonObject sounds = doc["sounds"].toObject();
    for (const QString& k : sounds.keys())
    {
        QJsonObject s = sounds[k].toObject();
        s.remove ("label");
        sounds[k] = s;
    }
    doc["sounds"] = sounds;
    w->state.group = 2;
    w->selectGroup (2);
    w->state.soundLabel[at (2, 7)] = "Old";                  // remplace par l'import
    w->importGroupFrom (gfile, doc);
    ft::wait (80);
    ft::check (w->state.soundLabel[at (2, 5)] == "Lead Bass", "son 5 : « Lead Bass » repris (≠ nom automatique)");
    ft::check (w->state.soundLabel[at (2, 2)].isEmpty(), "son 2 : name = nom automatique : pas fige");
    ft::check (w->state.soundLabel[at (2, 7)].isEmpty(), "son 7 : nom de l'ancien son du groupe retire");

    ft::section ("Cmd+Z annule l'import (noms compris)");
    w->undo (false);
    ft::wait (80);
    ft::check (w->state.soundLabel[at (2, 7)] == "Old" && w->state.soundLabel[at (2, 5)].isEmpty(),
               "annule : noms d'avant l'import");
    w->state.group = 0;
    w->selectGroup (0);
})
