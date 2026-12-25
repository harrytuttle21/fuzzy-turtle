#pragma once
#include "sequencer.h"

#include <QWidget>

#include <functional>

class QComboBox;
class QLabel;
class QPushButton;

// Barre PATTERNS / SCENES (en haut de la fenetre), comme les modes PATTERN et SCENE de la Maschine :
//  - PATTERNS : les 16 patterns de la banque pour le groupe choisi ; clic = le jouer (en lecture :
//    a la fin du pattern en cours, cadre orange en attendant), 2e clic = eteint (silence),
//    clic sur un vide = nouveau pattern ;
//    clic droit = dupliquer, renommer, effacer...
//  - SCENES : un pattern par groupe ; clic sur un vide = y ranger ce qui joue, clic = lancer.
class PatternBar : public QWidget
{
    Q_OBJECT
public:
    PatternBar (seq::Sequencer& sequencer, const session::State& state, QWidget* parent = nullptr);

    void refresh (bool force = false);               // redessine si quelque chose a change
    std::function<bool()> isPlaying;                 // lecture en cours ? (changements en attente)
    std::function<void (int group)> startAudition;   // Play d'un pattern : ce groupe seul, lecture lancee
    std::function<void()> stopPlayback;              // Stop (pendant l'ecoute)
    std::function<void()> endAudition;               // une scene lancee : tous les groupes rejouent
    std::function<void()> patternClicked;            // clic sur un pattern : Play joue les patterns (Song eteinte)
    std::function<void()> undoAction;                // lot 2b : « Undo » du menu d'un pattern (annuler de la fenetre)
    // lot 2b : Clear (full = faux) ou suppression complete ; RC4a : ask = faux : sans question (Maschine) ; vrai si efface
    bool erasePattern (int group, int index, bool full, bool ask = true);
    // V6y12 : deplacer un pattern (case pleine : echange) ; les scenes suivent ; annulable
    bool movePattern (int group, int from, int to);
    // Les cases a glisser : celles de la barre et de Pattern select (slot = 0-15 dans la banque) ;
    // un bouton de banque survole pendant le glisser change de banque (by = -1 / +1)
    void makeDraggable (QPushButton* cell, int slot);
    void makeRowDraggable (QPushButton* row);        // L1 : une ligne de la liste : son pattern est dans « patternIndex » (0-63)
    void makeBankTarget (QPushButton* button, int by);
    bool copyPattern (int group, int index);         // lot 2b : faux si le pattern n'existe pas
    bool pastePattern (int group, int index);        // lot 2b : faux si rien n'est copie
    // Presse-papiers (barre du haut et listes) : un pattern, une scene
    seq::Pattern clipPattern;
    std::string clipPatternName;
    seq::Memo clipPatternMemo;                       // RC4b4
    int clipPatternSlot = 0;                         // V6y4 : case copiee (nom « P5 #2 » d'un pattern sans nom)
    bool clipPatternFull = false;
    seq::Scene clipScene;
    bool clipSceneFull = false;
    int patternBank = 0, sceneBank = 0;

signals:
    void patternMoved (int to);                      // V6y12
    void changed();                                  // pattern ou scene change : rafraichir les vues
    void message (const QString& text);              // petit message (barre d'etat / Maschine)
    void aboutToChange (int group);                  // avant de modifier un pattern (annuler)
    void beforeEdit (int group, const QString& label);   // avant de modifier patterns / scenes (annuler tout)
    void editSceneFx (int scene);                    // V6t1 : menu « Edit FX... » (fenetre dans MainWindow)

public:
    void choosePattern (int index);                  // aussi pour la Maschine (PATTERN + pad)
    void playPattern (int group, int index);         // Play : allume (jamais n'eteint), lance la lecture
    void chooseScene (int index);                    // SCENE + pad
    void patternMenu (int index, const QPoint& at);
    void sceneMenu (int index, const QPoint& at);
    void storeScene (int index);                     // ranger ce qui joue dans la scene
    void renamePattern (int group, int index);
    void renameScene (int index);
    // RC4b2c : View > Names Only : les noms sans leur numero (listes, ecrans de la Maschine) ; sans nom : le numero
    static inline bool namesOnly = false;
    static QString listName (int index, const QString& given, const QString& automatic);   // ligne d'une liste
    static QString sceneLabel (const seq::Sequencer& s, int index);   // « S1 Dm Bb » ; Names Only : « Dm Bb » (RC4b2d)
    static QStringList nameLines (const QString& name, int width);   // 1 ou 2 lignes, coupees aux espaces
    static QString patternName (const seq::Sequencer& s, int group, int index);   // nom, sinon « Pat3 »
    static QString sceneName (const seq::Sequencer& s, int index);                // nom, sinon « S3 »

protected:
    bool eventFilter (QObject* watched, QEvent* event) override;   // V6y12 : glisser une case
    void resizeEvent (class QResizeEvent* e) override;             // RC4b2c : les noms suivent la largeur
    void showEvent (class QShowEvent* e) override;

private:
    void startPatternDrag (QPushButton* cell, int index);
    QPoint dragPress;
    int dragIndex = -1;                              // pattern sous le clic (-1 : rien a glisser)
    QString dropStyle;                               // style de la case visee, remis quand on la quitte
    class QTimer* bankTimer = nullptr;
    int freeSlot (int from) const;
    bool confirm (const QString& question, const QString& detail);   // Yes / Cancel (Cancel par defaut)                   // premier emplacement libre apres `from`
    QString fitName (QPushButton* b, const QString& text, bool bold);   // RC4b2c
    QString patternLabel (int g, int index) const;

    seq::Sequencer& sequencer;
    const session::State& state;
    QLabel *patTitle = nullptr, *sceneTitle = nullptr;
    QList<QPushButton*> patButtons, sceneButtons;
    QPushButton *patBankButton = nullptr, *sceneBankButton = nullptr;
    QComboBox *patList = nullptr, *sceneList = nullptr;   // listes deroulantes
    QString lastKey;                                 // pour ne redessiner qu'au besoin
};
