// Fuzzy John DAW Pulses — fenetre principale : page PARAMS de la Maschine (V6z1) : les parametres d'un plugin
// (instrument d'un son ou effet) sous les 8 encodeurs. Ouverte par 7 EDIT dans PLUG-IN (instrument) ou 6 EDIT dans
// MIXER > FX (effet) ; V6z2 : Shift + EDIT = la fenetre (inverse du choix 1b du 12/12). 2a, 3a, nouveau 4a.
// Encodeurs : la valeur (Shift : fin ; parametre a crans : un cran a la fois). < > ou 4D : pages.
// 5 LEARN tenu + encodeur : page AUTO = ce parametre va sur la page USER ; page USER = le parametre touche dans la
// fenetre du plugin va sous cet encodeur. 6 WINDOW : la fenetre. 7 CLEAR tenu + encodeur : retire le lien. 8 BACK.
// Liens : JSON {"plugin": nom, "links": [[place, index, nom], ...]} dans le son ou l'effet (State::soundParams,
// State::fxParams), enregistres dans le projet (cle « param_links »). Licence : GPLv3.
#include "maschine_draw.h"

#include <fuzzy/effects.h>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

using namespace maschinedraw;

namespace
{
constexpr qint64 kTouchedFor = 30000;                // un parametre touche dans la fenetre : utilisable 30 s
QString plain (const QString& text)
{
    QString out;
    for (const QChar c : text.normalized (QString::NormalizationForm_D))
        if (c.unicode() >= 32 && c.unicode() < 127)
            out += c;
        else if (c.category() != QChar::Mark_NonSpacing)
            out += '?';
    return out;
}
QString shortText (const QString& text, int n) { return text.size() <= n ? text : text.left (n - 2) + ".."; }
}

// ------------------------------------------------------------------------------ liens

QString MainWindow::paramLinksJson() const
{
    using S = session::State;
    if (prmKind == 0)
        return state.soundParams[(size_t) S::index (prmA, prmB)];
    return prmA >= 0 && prmA < S::kFxChains && prmB >= 0 && prmB < S::kFxSlots ? state.fxParams[(size_t) prmA][(size_t) prmB] : QString();
}

void MainWindow::setParamLinksJson (const QString& json)
{
    using S = session::State;
    if (prmKind == 0)
        state.soundParams[(size_t) S::index (prmA, prmB)] = json;
    else if (prmA >= 0 && prmA < S::kFxChains && prmB >= 0 && prmB < S::kFxSlots)
        state.fxParams[(size_t) prmA][(size_t) prmB] = json;
}

QList<MainWindow::ParamLink> MainWindow::paramLinks() const
{
    QList<ParamLink> out;
    const QJsonObject o = QJsonDocument::fromJson (paramLinksJson().toUtf8()).object();
    if (o["plugin"].toString() != prmPlugin)         // liens d'un autre plugin : ils ne comptent pas
        return out;
    for (const auto v : o["links"].toArray())
        if (const QJsonArray l = v.toArray(); l.size() >= 3 && l[0].toInt (-1) >= 0 && l[1].toInt (-1) >= 0)
            out << ParamLink { l[0].toInt(), l[1].toInt(), l[2].toString() };
    std::sort (out.begin(), out.end(), [] (const ParamLink& x, const ParamLink& y) { return x.pos < y.pos; });
    return out;
}

void MainWindow::setParamLinks (const QList<ParamLink>& links)
{
    if (links.isEmpty())
    {
        setParamLinksJson ({});
        return;
    }
    QJsonArray list;
    for (const ParamLink& l : links)
        list.append (QJsonArray { l.pos, l.index, l.name });
    setParamLinksJson (QString::fromUtf8 (QJsonDocument (QJsonObject { { "plugin", prmPlugin }, { "links", list } }).toJson (QJsonDocument::Compact)));
}

int MainWindow::paramUserPages() const
{
    // Au moins une page USER (pour y apprendre) ; une page vide en plus quand la derniere est pleine
    const QList<ParamLink> links = paramLinks();
    if (links.isEmpty())
        return 1;
    int used = 0;
    for (const ParamLink& l : links)
        used = std::max (used, l.pos / 8 + 1);
    int lastCount = 0;
    for (const ParamLink& l : links)
        lastCount += l.pos / 8 == used - 1;
    return used + (lastCount == 8 ? 1 : 0);
}

int MainWindow::paramPages() const
{
    return paramUserPages() + (prmTotal > 0 ? (prmTotal + 7) / 8 : 0);
}

int MainWindow::paramIndexAt (int knob) const
{
    const int user = paramUserPages();
    if (prmPage >= user)                             // page AUTO
    {
        const int index = (prmPage - user) * 8 + knob;
        return index < prmTotal ? index : -1;
    }
    for (const ParamLink& l : paramLinks())
        if (l.pos == prmPage * 8 + knob)
            return l.index;
    return -1;
}

// ------------------------------------------------------------------------------ ouvrir, demander

void MainWindow::paramsOpen (int kind, int a, int b)
{
    using S = session::State;
    const QString path = kind == 0 ? state.samples[(size_t) S::index (a, b)] : state.fxPath[(size_t) a][(size_t) b];
    if (! plugins::isPluginSound (path))
    {
        toast ("NO PLUGIN HERE");
        return;
    }
    if (! prmConnected)                              // les reponses du moteur
    {
        prmConnected = true;
        connect (engine, &EngineLink::paramsReceived, this, [this] (int k, int x, int y, int total, int first, const QList<EngineLink::PluginParam>& list)
        {
            if (k != prmKind || x != prmA || y != prmB)
                return;
            const int pagesBefore = paramPages();
            prmTotal = total;
            for (int i = 0; i < list.size(); ++i)
                prmCache.insert (first + i, { list[i].name, list[i].text, list[i].value, list[i].steps });
            if (maschineMode == ModeParams)
            {
                if (pagesBefore != paramPages() && prmPage >= paramUserPages() && first == 0 && list.isEmpty())
                    paramsRequest();                 // le total vient d'arriver : la page AUTO peut etre demandee
                refreshMaschine();
            }
        });
        connect (engine, &EngineLink::paramChanged, this, [this] (int k, int x, int y, int index, float value, const QString& text)
        {
            if (k != prmKind || x != prmA || y != prmB || ! prmCache.contains (index))
                return;
            prmCache[index].value = value;
            prmCache[index].text = text;
            if (maschineMode == ModeParams)
                refreshMaschine();
        });
        connect (engine, &EngineLink::paramTouched, this, [this] (int k, int x, int y, int index, const QString& name, float value, const QString& text)
        {
            if (k != prmKind || x != prmA || y != prmB)
                return;
            prmTouched = index;
            prmTouchedName = name;
            prmTouchedMs = QDateTime::currentMSecsSinceEpoch();
            auto& v = prmCache[index];
            v.name = name;
            v.value = value;
            v.text = text;
            if (maschineMode == ModeParams)
            {
                toast (shortText ("TOUCHED: " + plain (name), 30) + "  (LEARN + encoder)");
                refreshMaschine();
            }
        });
    }
    prmKind = kind;
    prmA = a;
    prmB = b;
    prmPlugin = plugins::nameOf (path);
    prmBack = maschineMode;
    prmCache.clear();
    prmTotal = -2;
    prmTouched = -1;
    prmAcc.fill (0);
    prmLearn = prmClear = false;
    prmPage = paramLinks().isEmpty() ? paramUserPages() : 0;   // choix 2a : USER d'abord, s'il y a des liens
    setMaschineMode (ModeParams);
    paramsRequest();
    toast ("PARAMS " + shortText (plain (prmPlugin).toUpper(), 30));
}

QString MainWindow::paramsFile() const               // P2 : le fichier de reglages du plugin affiche
{
    using S = session::State;
    if (prmKind == 0)
        return state.samples[(size_t) S::index (prmA, prmB)];
    return prmA >= 0 && prmA < S::kFxChains && prmB >= 0 && prmB < S::kFxSlots ? state.fxPath[(size_t) prmA][(size_t) prmB] : QString();
}

void MainWindow::paramsRequest()
{
    const int user = paramUserPages();
    if (prmTotal == -2 || prmPage < user)
        engine->getParams (prmKind, prmA, prmB, 0, prmPage >= user ? 8 : 0);   // le total (et la 1re page AUTO)
    if (prmPage >= user && prmTotal >= 0)
        engine->getParams (prmKind, prmA, prmB, (prmPage - user) * 8, 8);
    else if (prmPage < user)
        for (const ParamLink& l : paramLinks())
            if (l.pos / 8 == prmPage)
                engine->getParams (prmKind, prmA, prmB, l.index, 1);
}

// ------------------------------------------------------------------------------ boutons, encodeurs

void MainWindow::paramsHeld (const QString& name, bool down)
{
    (name == "screen_5" ? prmLearn : prmClear) = down;
    if (down)
        toast (name == "screen_5" ? QString ("LEARN: turn an encoder") : QString ("CLEAR: turn the encoder of the link to remove"));
    refreshMaschine();
}

bool MainWindow::paramsModeButton (const QString& name)
{
    if (name == "plug_in" && prmBack == ModePlugin && ! maschineShift)   // PLUG-IN : retour (puis le bouton ferme)
        return false;
    if (! name.startsWith ("screen_") && ! name.startsWith ("nav_"))
        return false;
    if (name == "screen_6")                          // WINDOW : la fenetre du plugin
    {
        if (prmKind == 0)
            openPluginWindow (prmA, prmB);
        else
            openFxWindow (prmA, prmB);
        toast ("PLUGIN WINDOW");
    }
    else if (name == "screen_4")                     // P2 : SYNC : le plugin suit, ou non, le tempo et la lecture
    {
        const bool on = ! plugins::syncOn (paramsFile());
        setPluginSync ({ paramsFile() }, on);
        toast (on ? "SYNC ON: FOLLOWS TEMPO AND PLAY" : "SYNC OFF: PLAYS ON ITS OWN");
    }
    else if (name == "screen_8")                     // BACK
    {
        setMaschineMode (prmBack == ModeParams ? ModeNone : prmBack, true);
        return true;
    }
    else if (name == "nav_prev" || name == "nav_next" || name == "nav_left" || name == "nav_right")
    {
        const int to = std::clamp (prmPage + (name == "nav_next" || name == "nav_right" ? 1 : -1), 0, std::max (0, paramPages() - 1));
        if (to != prmPage)
        {
            prmPage = to;
            prmAcc.fill (0);
            paramsRequest();
        }
    }
    refreshMaschine();
    return true;
}

bool MainWindow::paramsKnob (int knob, int delta)
{
    if (maschineMode != ModeParams || knob < 0 || knob > 7)
        return false;
    const int user = paramUserPages();
    const bool onUser = prmPage < user;
    const int pos = prmPage * 8 + knob;
    if (prmClear)                                    // CLEAR tenu : retirer le lien de cet encodeur
    {
        if (! onUser)
        {
            toast ("CLEAR works on the USER pages");
            return true;
        }
        QList<ParamLink> links = paramLinks();
        const qsizetype before = links.size();
        links.erase (std::remove_if (links.begin(), links.end(), [pos] (const ParamLink& l) { return l.pos == pos; }), links.end());
        if (links.size() != before)
        {
            setParamLinks (links);
            toast (QString ("LINK %1 REMOVED").arg (knob + 1));
            prmPage = std::min (prmPage, std::max (0, paramPages() - 1));
            refreshMaschine();
        }
        return true;
    }
    if (prmLearn)                                    // LEARN tenu
    {
        int index = -1;
        QString name;
        int target = pos;
        if (! onUser)                                // page AUTO : ce parametre va sur la 1re place libre des pages USER
        {
            index = paramIndexAt (knob);
            name = prmCache.value (index).name;
            QSet<int> used;
            for (const ParamLink& l : paramLinks())
            {
                used << l.pos;
                if (l.index == index)
                {
                    toast (shortText (plain (name), 20) + QString (": already on USER %1, knob %2").arg (l.pos / 8 + 1).arg (l.pos % 8 + 1));
                    return true;
                }
            }
            target = 0;
            while (used.contains (target))
                ++target;
        }
        else if (prmTouched >= 0 && QDateTime::currentMSecsSinceEpoch() - prmTouchedMs < kTouchedFor)
        {
            index = prmTouched;                      // page USER : le parametre touche dans la fenetre du plugin
            name = prmTouchedName;
        }
        else
        {
            toast ("Touch a control in the plugin window first");
            return true;
        }
        if (index < 0)
            return true;
        QList<ParamLink> links = paramLinks();
        links.erase (std::remove_if (links.begin(), links.end(), [target] (const ParamLink& l) { return l.pos == target; }), links.end());
        links << ParamLink { target, index, name };
        setParamLinks (links);
        if (onUser)
            prmTouched = -1;
        toast (shortText (plain (name), 20) + QString (" -> USER %1, knob %2").arg (target / 8 + 1).arg (target % 8 + 1));
        paramsRequest();
        refreshMaschine();
        return true;
    }
    const int index = paramIndexAt (knob);
    if (index < 0)
    {
        if (onUser)
            toast ("Empty: hold LEARN and turn this encoder");
        return true;
    }
    if (! prmCache.contains (index) || prmCache[index].name.isEmpty())
        return true;                                 // pas encore lu dans le moteur
    ParamValue& v = prmCache[index];
    float value = v.value;
    if (v.steps > 1)                                 // a crans : un cran a la fois
    {
        int& acc = prmAcc[(size_t) knob];
        acc += delta;
        const int n = acc / 12;
        acc %= 12;
        if (! n)
            return true;
        const int at = (int) std::lround (value * (float) (v.steps - 1));
        const int k = v.steps == fzfx::comp::kKeys && v.name == "Side-chain" ? nextTrigger (at, n)   // SC1 : saute les pads vides
                                                                             : std::clamp (at + n, 0, v.steps - 1);
        value = (float) k / (float) (v.steps - 1);
    }
    else
        value = std::clamp (value + (float) delta * paramsStep(), 0.0f, 1.0f);   // A1 : un demi-tour = toute la plage (Encoder speed) ; Shift : 5 fois plus fin
    if (std::abs (value - v.value) < 1e-6f)
        return true;
    v.value = value;                                 // tout de suite a l'ecran ; le texte vient du moteur
    engine->setParam (prmKind, prmA, prmB, index, value);
    touchPlugin (paramsFile());                      // P3e
    refreshMaschine();
    return true;
}

// ------------------------------------------------------------------------------ lumieres, ecrans

void MainWindow::paintParamsLights (fc::Mk3Lights& l) const
{
    l.setButton (prmBack == ModeMixer ? "mixer" : "plug_in", fc::Shade::Bright);
    l.setButton ("screen_4", plugins::syncOn (paramsFile()) ? fc::Shade::Bright : fc::Shade::Dim);   // P2
    l.setButton ("screen_5", prmLearn ? fc::Shade::Bright : fc::Shade::Dim);
    l.setButton ("screen_6", fc::Shade::Dim);
    l.setButton ("screen_7", prmClear ? fc::Shade::Bright : prmPage < paramUserPages() ? fc::Shade::Dim : fc::Shade::Off);
    l.setButton ("screen_8", fc::Shade::Dim);
    l.setButton ("nav_prev", prmPage > 0 ? fc::Shade::Dim : fc::Shade::Off);
    l.setButton ("nav_next", prmPage + 1 < paramPages() ? fc::Shade::Dim : fc::Shade::Off);
}

void MainWindow::paintParamsHalf (fc::Canvas& c, const QColor& acc, int half) const
{
    const int user = paramUserPages();
    const bool onUser = prmPage < user;
    const QString page = onUser ? QString ("USER %1/%2").arg (prmPage + 1).arg (user)
                                : QString ("AUTO %1/%2").arg (prmPage - user + 1).arg (std::max (1, paramPages() - user));
    const QString where = prmKind == 0 ? QString ("%1 %2").arg (groupName (prmA)).arg (prmB, 2, 10, QChar ('0'))
                                       : fxChainName (prmA) + QString (" FX %1").arg (prmB + 1);
    if (half == 0)
        bar (c, "PARAMS  " + shortText (plain (prmPlugin), 26), "", { "", "", "", "SYNC" }, plugins::syncOn (paramsFile()) ? 8 : 0, acc);   // P2 : 4 = Sync
    else
        bar (c, "", "", { "LEARN", "WINDOW", onUser ? "CLEAR" : "", "BACK" }, (prmLearn ? 1 : 0) | (prmClear ? 4 : 0), acc);   // V6z2 : 6 = la fenetre
    if (half == 0)
        c.text (8, 31, (where + "  " + page + (prmTotal >= 0 ? QString ("  (%1 parameters)").arg (prmTotal) : QString())).toStdString(), rgb (acc));
    else
        c.text (8, 31, page.toStdString(), rgb (acc));
    if (prmTotal == -1)
    {
        if (half == 0)
            c.text (12, 70, "The plugin is not open in the audio engine.", fc::kWhite);
        return;
    }
    for (int k = 0; k < 4; ++k)
    {
        const int knob = half * 4 + k, x = k * 120, index = paramIndexAt (knob);
        if (index < 0)
        {
            centered (c, x, 120, 60, onUser ? "empty" : "-", kGrey);
            if (onUser && prmLearn)
                centered (c, x, 120, 80, "turn = learn", kAmber);
            continue;
        }
        const ParamValue v = prmCache.value (index);
        const bool known = ! v.name.isEmpty();
        centered (c, x, 120, 54, shortText (plain (known ? v.name : QString ("#%1").arg (index + 1)), 14), fc::kWhite);
        c.frameRect (x + 40, 76, 40, 130, fc::Rgb { 70, 70, 80 }, 1);
        if (known)
        {
            const int h = (int) std::lround (126.0f * std::clamp (v.value, 0.0f, 1.0f));
            if (h)
                c.fillRect (x + 42, 204 - h, 36, h, rgb (acc));
            if (v.steps > 1)                         // a crans : petits traits
                for (int s = 1; s < std::min (v.steps, 16); ++s)
                    c.fillRect (x + 36, 204 - 126 * s / (v.steps - 1), 4, 1, kSoft);
        }
        centered (c, x, 120, 212, known ? shortText (plain (v.text), 14) : QString ("..."), known ? fc::kWhite : kGrey);
    }
    if (half == 1 && prmLearn)                       // aide de LEARN
    {
        const bool touched = prmTouched >= 0 && QDateTime::currentMSecsSinceEpoch() - prmTouchedMs < kTouchedFor;
        c.text (8, 236, (onUser ? (touched ? "Turn: " + shortText (plain (prmTouchedName), 20) + " goes here"
                                           : QString ("Touch a control in the plugin window"))
                                : QString ("Turn: this one goes to the USER page")).toStdString(), kAmber);
    }
    else if (half == 0)
        c.text (8, 236, "< > or 4D: pages.  Shift + encoder: fine", kSoft);
    if (half == 1 && QDateTime::currentMSecsSinceEpoch() < toastUntil)
    {
        c.fillRect (0, 250, 480, 22, fc::Rgb { 30, 30, 38 });
        c.text (8, 253, toastText.left (58).toStdString(), rgb (acc));
    }
}
