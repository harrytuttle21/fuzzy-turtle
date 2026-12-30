// Fuzzy Hub — le numero de version : a changer a chaque livraison (CMakeLists.txt le lit ici). Licence : GPLv3.
#include "version.h"

static const char kVersion[] = "0.2.2";
static const char kName[] = "VJ1c";
static const char kDate[] = "30 December 2026";

QString hubVersion() { return QString (kVersion); }
QString hubVersionName() { return QString (kName); }
QString hubVersionDate() { return QString (kDate); }
