// Fuzzy DAW Pulses — les messages des autres applis Fuzzy (HUB2, 29/12) : le Hub demande d'ouvrir un projet.
// Specification « format .fuzzy et protocole OSC » : /fuzzy/ping -> /fuzzy/pong, /fuzzy/open -> /fuzzy/opened, /fuzzy/focus.
// Port 57306, sur cet ordinateur seulement. Deja pris (l'appli ouverte deux fois) : la premiere repond. Licence : GPLv3.
#pragma once

#include <QObject>
#include <QString>
#include <QStringList>

#include <functional>

class AppLink : public QObject
{
public:
    static constexpr int kPort = 57306;              // FUZZY_DAW_PORT : un autre, pour les tests
    explicit AppLink (QObject* parent);

    // Rend vide si le projet est accepte (il s'ouvre juste apres), sinon la raison, en clair
    std::function<QString (const QString& file)> open;
    std::function<void()> focus;

    static int port();
    // Le project.json d'un chemin recu (lui-meme, ou son dossier NOM.fuzzy) ; vide : ce n'est pas un projet
    static QString projectFile (const QString& path);

private:
    void read();
    class QUdpSocket* socket;
    QStringList seen;                                // demandes deja traitees : la meme recue deux fois ne compte qu'une fois
};
