// V6z1 (19/12) : page PARAMS de la Maschine : les parametres d'un plugin sous les encodeurs, pages USER / AUTO,
// LEARN (page AUTO, ou parametre touche dans la fenetre), CLEAR, liens gardes dans le projet et suivant le son.
#include "harness.h"
#include "plugins.h"

namespace
{
using S = session::State;

QString make (const QString& path, const QString& name)
{
    QDir().mkpath (QFileInfo (path).absolutePath());
    QFile f (path);
    f.open (QIODevice::WriteOnly);
    f.write (QString ("<FUZZYPLUGIN name=\"%1\"><PLUGIN name=\"%1\" format=\"VST3\" file=\"/x/%1.vst3\"/><STATE>s</STATE></FUZZYPLUGIN>")
                 .arg (name).toUtf8());
    return path;
}

QList<EngineLink::PluginParam> page (int first, int n)
{
    QList<EngineLink::PluginParam> out;
    for (int i = first; i < first + n; ++i)
        out.append ({ QString ("P%1").arg (i + 1), QString ("%1 %").arg (50), 0.5f, i == 1 ? 3 : 0 });
    return out;
}

std::vector<ft::OscMessage> gets (ft::FakeEngine& fake) { return fake.only ("/fuzzy/proto/params/get"); }
}

FT_TEST_MAIN ("v6z1_test", {
    ft::FakeEngine fake;
    QTemporaryDir tmp;
    auto w = ft::makeWindow();
    const size_t a05 = (size_t) S::index (0, 5), a06 = (size_t) S::index (0, 6);
    w->state.samples[a05] = make (tmp.path() + "/A-05.fzplugin", "Lofi Keys 2");
    w->selectSound (5);
    ft::wait (50);

    ft::section ("1. PLUG-IN + 7 EDIT : la page PARAMS (V6z2) ; sans liens : la 1re page AUTO");
    ft::press (*w, "plug_in");
    fake.clear();
    ft::press (*w, "screen_7");
    ft::wait (50);
    ft::check (fake.count ("/fuzzy/proto/plugin/edit") == 0, "7 EDIT seul : pas de fenetre");
    ft::check (w->maschineMode == MainWindow::ModeParams && w->prmKind == 0 && w->prmA == 0 && w->prmB == 5, "mode PARAMS, instrument A 05");
    const auto g1 = gets (fake);
    ft::check (! g1.empty() && g1.front().arg (0) == 0 && g1.front().arg (2) == 5 && g1.front().arg (4) == 8, "le moteur est questionne (8 parametres)");
    ft::check (w->prmPage == w->paramUserPages() && w->paramUserPages() == 1, "page AUTO 1 (la page USER est vide)");
    emit w->engine->paramsReceived (0, 0, 5, 20, 0, page (0, 8));
    ft::check (w->prmTotal == 20 && w->paramPages() == 4, "20 parametres : 1 page USER + 3 AUTO");
    ft::screens (*w).save ("v6z1_auto.png");

    ft::section ("2. Encodeurs : la valeur ; un parametre a crans avance d'un cran");
    fake.clear();
    w->soundKnob (1, 13);
    ft::wait (50);
    auto sets = fake.only ("/fuzzy/proto/params/set");
    ft::check (! sets.empty() && sets.back().arg (3) == 0 && std::abs (sets.back().args.value (4).toDouble() - (0.5 + 13.0 / 500)) < 0.001, "encodeur 1 : P1 plus haut (A1 : un demi-tour = toute la plage)");
    w->soundKnob (2, 12);
    ft::wait (50);
    sets = fake.only ("/fuzzy/proto/params/set");
    ft::check (sets.size() == 2 && std::abs (sets.back().args.value (4).toDouble() - 1.0) < 0.001, "encodeur 2 (3 crans) : 0.5 -> 1, un cran");
    emit w->engine->paramChanged (0, 0, 5, 0, 0.6f, "60 %");
    ft::check (w->prmCache[0].text == "60 %", "texte du moteur affiche");

    ft::section ("3. LEARN tenu + encodeur sur une page AUTO : sur la page USER (choix 3a)");
    ft::button (*w, "screen_5", true);
    w->soundKnob (3, 5);
    w->soundKnob (1, 5);
    w->soundKnob (3, 5);                             // deja appris : rien
    ft::button (*w, "screen_5", false);
    QList<MainWindow::ParamLink> links = w->paramLinks();
    ft::check (links.size() == 2 && links[0].pos == 0 && links[0].index == 2 && links[0].name == "P3" && links[1].pos == 1 && links[1].index == 0,
               "P3 sur USER 1 encodeur 1, P1 sur l'encodeur 2");
    ft::check (w->state.soundParams[a05].contains ("Lofi Keys 2"), "gardes avec le son, pour ce plugin : " + w->state.soundParams[a05]);

    ft::section ("4. Pages : < vers la page USER");
    fake.clear();
    w->prmPage = 1;
    ft::press (*w, "nav_prev");
    ft::wait (50);
    ft::check (w->prmPage == 0 && w->paramIndexAt (0) == 2 && w->paramIndexAt (1) == 0 && w->paramIndexAt (2) == -1, "USER 1 : P3, P1, vide");
    ft::check (gets (fake).size() >= 2, "les valeurs des liens sont demandees");
    ft::screens (*w).save ("v6z1_user.png");

    ft::section ("5. LEARN par la fenetre du plugin : touche, puis LEARN + encodeur sur la page USER");
    emit w->engine->paramTouched (0, 0, 5, 7, "Reverb", 0.3f, "30 %");
    ft::button (*w, "screen_5", true);
    ft::screens (*w).save ("v6z1_learn.png");
    w->soundKnob (4, 5);
    ft::button (*w, "screen_5", false);
    ft::check (w->paramIndexAt (3) == 7, "Reverb sous l'encodeur 4");

    ft::section ("6. CLEAR tenu + encodeur : le lien part");
    ft::button (*w, "screen_7", true);
    w->soundKnob (1, 3);
    ft::button (*w, "screen_7", false);
    ft::check (w->paramIndexAt (0) == -1 && w->paramLinks().size() == 2, "encodeur 1 vide, 2 liens restent");

    ft::section ("7. Projet, copie du son, UNDO, autre plugin");
    const QString saved = w->state.soundParams[a05];
    w->project.fromApp (w->sequencer, w->state, w->bpmBox->value());
    {
        S st;
        seq::Sequencer sq;
        int bpm = 0;
        w->project.toApp (sq, st, bpm);
        ft::check (st.soundParams[a05] == saved, "enregistre et relu (param_links)");
    }
    w->transferSound (0, 5, 0, 6, MainWindow::Transfer::Copy);
    ft::check (w->state.soundParams[a06] == saved, "copie du son : les liens suivent");
    w->rememberSounds ({ { 0, 5 } }, {}, "test");
    w->state.soundParams[a05].clear();
    w->undo (false);
    ft::check (w->state.soundParams[a05] == saved, "UNDO : les liens reviennent");
    const QString lofi = w->state.samples[a05];
    w->state.samples[a05] = make (tmp.path() + "/other.fzplugin", "Crushy");
    w->prmPlugin = plugins::nameOf (w->state.samples[a05]);
    ft::check (w->paramLinks().isEmpty(), "un autre plugin sur le pad : les liens ne comptent pas");
    w->state.samples[a05] = lofi;
    w->prmPlugin = "Lofi Keys 2";

    ft::section ("8. 8 BACK : retour a PLUG-IN ; Shift + 7 : la fenetre (V6z2)");
    ft::press (*w, "screen_8");
    ft::check (w->maschineMode == MainWindow::ModePlugin, "retour en PLUG-IN");
    fake.clear();
    ft::shift (*w, true);
    ft::press (*w, "screen_7");
    ft::shift (*w, false);
    ft::wait (50);
    ft::check (fake.count ("/fuzzy/proto/plugin/edit") == 1 && w->maschineMode == MainWindow::ModePlugin, "Shift + 7 : la fenetre, on reste en PLUG-IN");
    ft::press (*w, "plug_in");

    ft::section ("9. Effet : MIXER > FX + 6 EDIT ; Shift + 6 : la fenetre ; les liens suivent un deplacement");
    w->state.fxPath[0][1] = make (tmp.path() + "/rev.fzplugin", "Rev");
    w->syncFx();
    ft::press (*w, "mixer");
    w->mixShowGroups = 1;
    ft::press (*w, "screen_2");                      // vue FX
    w->fxSel = QPoint (0, 1);                        // groupe A, effet 2
    fake.clear();
    ft::shift (*w, true);
    ft::press (*w, "screen_6");
    ft::shift (*w, false);
    ft::wait (50);
    ft::check (fake.count ("/fuzzy/proto/fx/edit") == 1 && w->maschineMode == MainWindow::ModeMixer, "Shift + 6 : la fenetre de l'effet");
    ft::press (*w, "screen_6");
    ft::check (w->maschineMode == MainWindow::ModeParams && w->prmKind == 1 && w->prmA == 0 && w->prmB == 1, "6 EDIT : la page PARAMS de l'effet");
    ft::press (*w, "screen_8");
    ft::check (w->maschineMode == MainWindow::ModeMixer && w->mixFx, "8 BACK : retour a MIXER > FX");
    ft::press (*w, "mixer");
    w->state.fxPath[0][1] = make (tmp.path() + "/rev.fzplugin", "Rev");
    w->syncFx();
    fake.clear();
    w->paramsOpen (1, 0, 1);
    ft::wait (50);
    ft::check (w->maschineMode == MainWindow::ModeParams && ! gets (fake).empty() && gets (fake).front().arg (0) == 1, "effet A 2 : kind 1");
    emit w->engine->paramsReceived (1, 0, 1, 4, 0, page (0, 4));
    ft::button (*w, "screen_5", true);
    w->soundKnob (2, 5);
    ft::button (*w, "screen_5", false);
    ft::check (w->state.fxParams[0][1].contains ("Rev"), "lien garde avec l'effet");
    w->moveFx (0, 1, 3, false);
    ft::check (w->state.fxParams[0][3].contains ("Rev") && w->state.fxParams[0][1].isEmpty(), "deplace avec l'effet");
    w->setFx (0, 3, make (tmp.path() + "/eq.fzplugin", "EQ"));
    ft::check (w->state.fxParams[0][3].isEmpty(), "autre effet a la place : plus de liens");
    ft::press (*w, "screen_8");
})
