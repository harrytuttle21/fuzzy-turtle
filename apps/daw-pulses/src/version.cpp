// A changer a chaque livraison (CMakeLists.txt lit le numero ici, pour la fiche « Lire les informations » du Finder). Licence : GPLv3.
// 0.9.x : jusqu'a la V1.0 du cahier des charges (RC8).
#include "version.h"

static const char kVersion[] = "0.9.33";
static const char kName[] = "PF1b";
static const char kDate[] = "29 December 2026";

QString appVersion() { return QString (kVersion); }
QString appVersionName() { return QString (kName); }
QString appVersionDate() { return QString (kDate); }
