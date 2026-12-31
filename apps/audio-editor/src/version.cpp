// Fuzzy Quick Audio Editor — le numero de version : a changer a chaque livraison (CMakeLists.txt le lit ici). Licence : GPLv3.
#include "version.h"

static const char kVersion[] = "0.9.0";
static const char kName[] = "AE4f";
static const char kDate[] = "31 December 2026";

QString editorVersion() { return QString (kVersion); }
QString editorVersionName() { return QString (kName); }
QString editorVersionDate() { return QString (kDate); }
