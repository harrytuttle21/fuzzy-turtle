// Fuzzy VJing Player — les reglages d'un texte, a droite. Le public ne voit un nouveau texte qu'a la touche Entree. Licence : GPLv3.
#pragma once
#include "shape_panel.h"
#include "title.h"

#include <QHash>

class QFontComboBox;
class QLineEdit;

class TitlePanel : public QWidget
{
    Q_OBJECT
public:
    TitlePanel();
    void show (int id, const Title& t, bool onScreen);           // id : sa place ; un texte pas encore envoye y est garde
    using QWidget::show;
    void setLive (bool on);
    bool isTyping() const;                            // le clavier est a la case, pas aux clips
    void type();                                      // y mettre le curseur
    void setPage (bool look);                         // Text : les mots et leur place ; Look : police, couleur, taille
    OverRow* over = nullptr;
    ColorRow* row = nullptr;
    QLineEdit* line = nullptr;
    QPushButton *send = nullptr, *beat = nullptr, *moves[Title::kMoves] {}, *places[Title::kPlaces] {}, *sides[Title::kSides] {}, *writings[2] {};
    QFontComboBox* font = nullptr;
    QPushButton* styles[Title::kStyles] {};
    QSlider *size = nullptr, *speed = nullptr, *angle = nullptr, *amount = nullptr;
    QLabel* info = nullptr;
signals:
    void changed (const Title& t);
    void panicAsked();                                // Echap reste Panic, meme pendant qu'on ecrit
protected:
    bool eventFilter (QObject* o, QEvent* e) override;
private:
    void change (const std::function<void (Title&)>& f);
    void commit();
    void say();
    Title now;
    int slot = 0;
    bool seen = false;
    QHash<int, QString> drafts;
    QLabel *sizeText = nullptr, *speedText = nullptr, *speedName = nullptr, *angleText = nullptr, *amountName = nullptr, *amountText = nullptr;
    QWidget* pages[2] {};
};
