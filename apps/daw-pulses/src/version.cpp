// A changer a chaque livraison (CMakeLists.txt lit le numero ici, pour la fiche « Lire les informations » du Finder). Licence : GPLv3.
// 0.9.x : jusqu'a la V1.0 du cahier des charges (RC8).
#include "version.h"

static const char kVersion[] = "0.9.41";
static const char kName[] = "NOM1a";
static const char kDate[] = "1 January 2027";

QString appVersion() { return QString (kVersion); }
QString appVersionName() { return QString (kName); }
QString appVersionDate() { return QString (kDate); }
