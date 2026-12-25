// Fuzzy John DAW Pulses — champ « Chord: Dm » (Tracker, Piano Roll). K1, 25/12. Licence : GPLv3.
// Largeur voulue fixe (la barre ne bouge pas quand le nom change) ; il cede sa place si la barre est trop etroite.
#pragma once
#include "keyboard_view.h"
#include "sequencer.h"

#include <QLabel>

class ChordField : public QLabel
{
public:
    explicit ChordField (QWidget* parent = nullptr) : QLabel (parent)
    {
        setObjectName ("chordField");
        setSizePolicy (QSizePolicy::Maximum, QSizePolicy::Preferred);
        setText (tr ("Chord: %1").arg (QStringLiteral ("\u2014")));
        setToolTip (tr ("Chord of the cursor line, for the chosen sound; while playing with FOLLOW on, the last chord played.\n"
                        "3 different notes at least (2 notes: only a fifth, D5). Notes on the same line."));
    }
    QSize sizeHint() const override
    {
        return { fontMetrics().horizontalAdvance (tr ("Chord: %1").arg ("C#mMaj7/G#")) + 6, QLabel::sizeHint().height() };
    }
    QSize minimumSizeHint() const override { return { 0, QLabel::minimumSizeHint().height() }; }

    // Appele par une vue a la fin de son dessin : on ne cherche le nom que si les notes ont change ; le texte est pose apres
    void show (const seq::Cell& c, bool playing)
    {
        if (playing && c.empty())
            return;                                  // en lecture : le dernier accord reste jusqu'a la note suivante
        if (c.note == note && c.extra == extra)
            return;
        note = c.note;
        extra = c.extra;
        ++lookups;
        const QString name = music::chordTitle (music::notesOf (c));
        QMetaObject::invokeMethod (this, [this, name] { setText (tr ("Chord: %1").arg (name.isEmpty() ? QStringLiteral ("\u2014") : name)); }, Qt::QueuedConnection);
    }
    int lookups = 0;                                 // (tests)

private:
    int note = -1;
    decltype (seq::Cell::extra) extra = seq::Cell().extra;
};
