// Fuzzy Quick Audio Editor — la fenetre Export : nom, dossier, WAV ou AIFF, qualite, tout ou la selection. Licence : GPLv3.
#pragma once
#include "audio.h"

#include <QDialog>

#include <functional>


class QButtonGroup;
class QCheckBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QWidget;

// Des boutons cote a cote, un seul allume (maquette)
QWidget* segments (const QStringList& names, QButtonGroup*& group, QWidget* parent);

class ExportDialog : public QDialog
{
    Q_OBJECT
public:
    struct Part { QString name; edit::Frames a = 0, b = 0; };
    enum What { wholeSound = 0, selectionOnly = 1, eachPart = 2 };
    ExportDialog (const QString& baseName, const QString& folder, double rate, int channels, edit::Frames whole, edit::Frames selection,
                  const std::vector<Part>& parts, QWidget* parent);
    QString file() const;
    void setTracks (const std::vector<bool>& ready, const QString& note);               // AE4b1 : les « parts » sont les pistes ; note : Mute ou Solo
    QString soloText() const;
    void pickPart (int);                              // « Export This Part… » : elle seule cochee
    struct Target { QString file; edit::Frames a = 0, b = 0; QString title; int track = 0; int bus = -1; };
    void setBuses (const std::vector<std::pair<int, QString>>& full, const QStringList& dry, bool on);               // AE7b, 3a : un fichier par bus qui recoit du son
    QCheckBox* busBox = nullptr;
    void setSelection (edit::Frames a, edit::Frames b);                  // si c'est une partie, son nom est propose
    bool tagged() const;                              // FLAC, MP3, OGG
    std::vector<Target> targets() const;              // les parties cochees
    What chosen() const;
    QString folder() const { return place; }
    audio::Format format() const;
    void setFolder (const QString&);

    std::function<bool (const QString&)> isOriginal;  // un son ouvert : jamais ecrase
    std::function<bool (const QStringList&)> mayReplace;                 // ces fichiers existent : demander
    void accept() override;

    QLineEdit* name = nullptr;
    QLineEdit *title = nullptr, *artist = nullptr, *album = nullptr;     // jamais obligatoires
    QButtonGroup *kinds = nullptr, *qualities = nullptr, *mp3 = nullptr, *ogg = nullptr, *what = nullptr;
    QLabel *where = nullptr, *size = nullptr, *problem = nullptr;
    QWidget* tagBox = nullptr;
    std::vector<QCheckBox*> boxes;
    QPushButton* ok = nullptr;

private:
    void refresh();
    QString partFile (size_t) const;
    QString base;
    std::vector<Part> parts;
    QWidget *nameLabel = nullptr, *list = nullptr, *titleLabel = nullptr;
    QWidget *depthRow = nullptr, *mp3Row = nullptr, *oggRow = nullptr;
    QLabel *speed = nullptr, *partNote = nullptr, *soloNote = nullptr;
    bool tracks = false;
    std::vector<std::pair<int, QString>> buses;
    QLabel* busNote = nullptr;
    QString selectionName;
    void propose();                                   // nom et titre, tant qu'il n'y a rien ecrit
    QString place;
    double rate;
    int channels;
    edit::Frames whole, selection;
};
