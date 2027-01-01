// Fuzzy Quick Audio Editor — le numero de version : a changer a chaque livraison (CMakeLists.txt le lit ici). Licence : GPLv3.
#include "version.h"

static const char kVersion[] = "0.10.1";
static const char kName[] = "AE5a1";
static const char kDate[] = "1 January 2027";

QString editorVersion() { return QString (kVersion); }
QString editorVersionName() { return QString (kName); }
QString editorVersionDate() { return QString (kDate); }
