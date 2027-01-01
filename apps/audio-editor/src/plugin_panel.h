// Fuzzy Quick Audio Editor — AE6a : choisir un effet (Fuzzy, plugins, favoris), et la fenetre Plugin Settings. Licence : GPLv3.
#pragma once
#include "plugin_list.h"

#include <QDialog>
#include <QFrame>

#include <functional>

class QButtonGroup;
class QCheckBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QTableWidget;

class PluginPicker : public QFrame                    // la liste qui s'ouvre sous « + Add effect »
{
    Q_OBJECT
public:
    PluginPicker (plugins::Search&, QWidget* parent);
    void open (QWidget* near);
    void showTab (int);
    int count() const;                                // les lignes visibles
    void take (int row);                              // parmi les visibles
    enum Tab { fuzzy, others, favorites };
    QButtonGroup* tabs = nullptr;
    QLineEdit* search = nullptr;
    QListWidget* list = nullptr;
    QLabel* from = nullptr;
    QPushButton *settings = nullptr, *find = nullptr;
    void fill();

signals:
    void fuzzyChosen (const QString& kind);
    void pluginChosen (const plugins::Info&);
    void settingsWanted();

protected:
    bool eventFilter (QObject*, QEvent*) override;

private:
    void filter();
    void choose (int row);
    plugins::Search& searching;
    std::vector<plugins::Info> shown;
};

class PluginDialog : public QDialog
{
    Q_OBJECT
public:
    PluginDialog (plugins::Search&, QWidget* parent);
    QButtonGroup* source = nullptr;
    QLabel *now = nullptr, *folders = nullptr;
    QCheckBox *vst = nullptr, *au = nullptr, *own = nullptr;
    QPushButton *add = nullptr, *clear = nullptr, *find = nullptr;
    QTableWidget* table = nullptr;
    std::function<QString()> askFolder;               // (remplace par les tests)
    bool rulesChanged = false;                        // les plugins ouverts doivent changer de place
    void refresh();

private:
    plugins::Search& searching;
};
