// Fuzzy Quick Audio Editor — le numero de version : a changer a chaque livraison (CMakeLists.txt le lit ici). Licence : GPLv3.
#include "version.h"

static const char kVersion[] = "0.6.0";
static const char kName[] = "AE4b2";
static const char kDate[] = "30 December 2026";

QString editorVersion() { return QString (kVersion); }
QString editorVersionName() { return QString (kName); }
QString editorVersionDate() { return QString (kDate); }
