// Fuzzy Quick Audio Editor — la fenetre Export : nom, dossier, WAV ou AIFF, qualite, tout ou la selection. Licence : GPLv3.
#pragma once
#include "audio.h"

#include <QDialog>

#include <functional>

class QButtonGroup;
class QLabel;
class QLineEdit;
class QWidget;

// Des boutons cote a cote, un seul allume (maquette)
QWidget* segments (const QStringList& names, QButtonGroup*& group, QWidget* parent);

class ExportDialog : public QDialog
{
    Q_OBJECT
public:
    ExportDialog (const QString& baseName, const QString& folder, double rate, int channels, edit::Frames whole, edit::Frames selection, QWidget* parent);
    QString file() const;
    QString folder() const { return place; }
    audio::Format format() const;
    bool selectionOnly() const;
    void setFolder (const QString&);

    std::function<bool (const QString&)> isOriginal;  // un son ouvert : jamais ecrase
    std::function<bool (const QString&)> mayReplace;  // un fichier de ce nom existe : demander
    void accept() override;

    QLineEdit* name = nullptr;
    QButtonGroup *kinds = nullptr, *qualities = nullptr, *what = nullptr;
    QLabel *where = nullptr, *size = nullptr, *problem = nullptr;

private:
    void refresh();
    QString place;
    double rate;
    int channels;
    edit::Frames whole, selection;
};
