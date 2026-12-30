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
    void pickPart (int);                              // « Export This Part… » : elle seule cochee
    struct Target { QString file; edit::Frames a = 0, b = 0; };
    std::vector<Target> targets() const;              // les parties cochees
    What chosen() const;
    QString folder() const { return place; }
    audio::Format format() const;
    void setFolder (const QString&);

    std::function<bool (const QString&)> isOriginal;  // un son ouvert : jamais ecrase
    std::function<bool (const QStringList&)> mayReplace;                 // ces fichiers existent : demander
    void accept() override;

    QLineEdit* name = nullptr;
    QButtonGroup *kinds = nullptr, *qualities = nullptr, *what = nullptr;
    QLabel *where = nullptr, *size = nullptr, *problem = nullptr;
    std::vector<QCheckBox*> boxes;
    QPushButton* ok = nullptr;

private:
    void refresh();
    QString partFile (size_t) const;
    QString base;
    std::vector<Part> parts;
    QWidget *nameLabel = nullptr, *list = nullptr;
    QString place;
    double rate;
    int channels;
    edit::Frames whole, selection;
};
