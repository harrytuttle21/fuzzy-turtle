// Fuzzy VJing Player — la cadence : a quelle heure dessiner l'image suivante. Sans Qt. Licence : GPLv3.
// Une grille fixe : un reveil en retard ne decale pas les images d'apres. Compter a partir du reveil additionnait
// les retards du systeme (M2, 30/12 : 26 images par seconde au lieu de 30).
#pragma once

struct Pace
{
    double due = 0;                                                // l'heure de la prochaine image, en secondes
    void next (double now, double step)
    {
        due += step;
        if (due < now - step) due = now;                           // plus d'une image de retard : on repart de maintenant, sans rafale
    }
};
