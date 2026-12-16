// Fuzzy DAW Pulses — molette et touchpad sur un reglage (RC4b2). Un cran de molette = 1 pas ; touchpad et
// souris Apple : selon la distance parcourue (avant : un pas par evenement, des dizaines par geste).
// L'elan apres le geste (inertie du Mac) et le glissement horizontal ne comptent pas. Licence : GPLv3.
#pragma once

#include <QWheelEvent>

// Cmd sur Mac (ou Ctrl) : sans cette touche, la molette ne change pas la valeur
inline bool wheelChangesValue (const QWheelEvent* e)
{
    return e->modifiers() & (Qt::ControlModifier | Qt::MetaModifier);
}

// perNotch : pas pour un cran de molette ; pixels : distance pour un pas au touchpad ; rest : garde le reste
inline int wheelSteps (const QWheelEvent* e, double& rest, int perNotch, double pixels)
{
    if (e->phase() == Qt::ScrollBegin)
        rest = 0;
    if (e->phase() == Qt::ScrollMomentum)
        return 0;
    const bool touch = ! e->pixelDelta().isNull();
    rest += touch ? e->pixelDelta().y() / pixels : e->angleDelta().y() / 120.0 * perNotch;
    const int n = (int) rest;
    rest -= n;
    return n;
}
