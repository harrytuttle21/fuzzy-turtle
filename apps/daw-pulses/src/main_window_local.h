// Fuzzy John DAW Pulses — en-tete commun aux fichiers de la fenetre principale (main_window.cpp
// et mw_*.cpp, etape O3 : main_window.cpp decoupe par themes). Licence : GPLv3.
// Seulement pour ces fichiers : includes, raccourcis et petits outils (css, rgb, claviers...).
#pragma once
#include "main_window.h"
#include "note_repeat.h"

#include <QToolButton>

#include "engine_link.h"
#include "maschine_link.h"
#include "mixer_view.h"
#include "multi_view.h"
#include "pattern_view.h"
#include "tracker_view.h"
#include "step_view.h"
#include "drums_view.h"
#include "pattern_bar.h"
#include "scene_view.h"
#include "scene_grid_view.h"
#include "sound_links.h"
#include "palette_view.h"
#include "song_view.h"
#include "loop_dialog.h"
#include "piano_roll.h"
#include "generate_dialog.h"
#include "midi_import.h"
#include "keyboard_view.h"
#include "arp_view.h"
#include "music_tables.h"
#include "note_dialog.h"
#include "scale_menu.h"
#include "settings_dialog.h"
#include "pad_grid.h"
#include "piano_keys.h"
#include "transport.h"
#include "fuzzy/instrument_format.h"     // libs/fuzzy-core (copie unique, O1)
#include "plugins.h"

#include <QAbstractItemView>
#include <QAbstractSpinBox>
#include <QApplication>
#include <QCloseEvent>
#include <QComboBox>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenuBar>
#include <QPushButton>
#include <QSettings>
#include <QStandardPaths>
#include <QSlider>
#include <QSpinBox>
#include <QDockWidget>
#include <QToolBar>
#include <QMenu>
#include <QStyleOptionComboBox>
#include <QStylePainter>
#include <QCheckBox>
#include <QClipboard>
#include <QPixmap>
#include <QPainter>
#include <QUrl>
#include <QDesktopServices>
#include <QSplitter>
#include <QRegularExpression>
#include <QScrollBar>
#include <QScreen>
#include <QGuiApplication>
#include <QTextDocument>
#include <QRandomGenerator>
#include <QDateTime>
#include <QPointer>
#include <QEventLoop>
#include <QProcess>
#include <set>
#include <QRadioButton>
#include <QTimer>
#include <QSignalBlocker>
#include <QGroupBox>
#include <QFormLayout>
#include <QTreeWidget>
#include <QColorDialog>
#include <QActionGroup>
#include <QWidgetAction>
#include <QFileDialog>
#include <QInputDialog>
#include <QLineEdit>
#include <QFileInfo>
#include <QMessageBox>
#include <QDir>
#include <QDrag>
#include <QShortcut>
#include <QSaveFile>
#include <QJsonDocument>
#include <QJsonArray>
#include <QButtonGroup>
#include <QTabBar>
#include <QAbstractButton>
#include <QMimeData>
#include <QDialog>
#include <QScrollArea>
#include <QTableWidget>
#include <QListWidget>
#include <QDialogButtonBox>
#include <QHeaderView>
#include <QDialogButtonBox>
#include <QStackedWidget>
#include <QGraphicsOpacityEffect>
#include <QStatusBar>
#include <QVBoxLayout>

#include <cstring>

using namespace session;
namespace fc = fuzzy::control;

namespace {
constexpr int kLayoutVersion = 12;                  // disposition des panneaux (2 : Pattern et Mixer en panneaux)

// Clavier musical de l'ordinateur : rangee du milieu = touches blanches, rangee du haut = noires.
struct KeyLayout { const char* notes; char octDown, octUp, velDown, velUp; };
const KeyLayout kAzerty { "qzsedftgyhujkolpm", 'w', 'x', 'c', 'v' };
const KeyLayout kQwerty { "awsedftgyhujkolp;", 'z', 'x', 'c', 'v' };

inline QString css (const QColor& c) { return c.name(); }

inline fc::Rgb rgb (const QColor& c) { return { (uint8_t) c.red(), (uint8_t) c.green(), (uint8_t) c.blue() }; }

} // namespace   (O3 : css / rgb « inline » : pas d'avertissement dans les fichiers qui ne s'en servent pas)
