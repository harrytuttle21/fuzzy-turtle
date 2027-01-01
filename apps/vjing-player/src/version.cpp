// Fuzzy VJing Player — le numero de version : a changer a chaque livraison (CMakeLists.txt le lit ici). Licence : GPLv3.
#include "version.h"

static const char kVersion[] = "0.15.1";
static const char kName[] = "VJ7c";
static const char kDate[] = "1 January 2027";

QString vjVersion() { return QString (kVersion); }
QString vjVersionName() { return QString (kName); }
QString vjVersionDate() { return QString (kDate); }
