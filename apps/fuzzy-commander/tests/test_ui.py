"""Test d'intégration de l'interface (offscreen) : opérations principales + ouverture de toutes les fenêtres."""
import os
import sys
import tempfile
import time
import zipfile

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
os.environ["QT_QPA_PLATFORM"] = "offscreen"
HOME = tempfile.mkdtemp()
os.environ["HOME"] = HOME
SHOTS = sys.argv[1] if len(sys.argv) > 1 else "/tmp/fc_shots"
os.makedirs(SHOTS, exist_ok=True)

from PySide6.QtCore import QTimer, Qt
from PySide6.QtGui import QColor, QImage, QPainter, QPdfWriter, QPageSize
from PySide6.QtWidgets import QApplication, QMessageBox

app = QApplication([])
from fuzzycommander.i18n import set_language
from fuzzycommander.settings import settings
from fuzzycommander.theme import apply_theme

s = settings()
s["confirm_copy"] = False
s["confirm_delete"] = False
set_language("fr")
apply_theme(app, "dark")
errors = []
from fuzzycommander.ui import common, main_window
main_window.error_box = lambda parent, msg, title=None: errors.append(msg)
main_window.confirm = lambda *a, **k: True
from fuzzycommander.ui.main_window import MainWindow
from fuzzycommander.core import transfers as T

# --- données de test
D = os.path.join(HOME, "Données")
os.makedirs(os.path.join(D, "sous dossier"))
for i in range(5):
    open(os.path.join(D, f"photo_{i}.txt"), "w").write(f"ligne {i}\nbonjour\n")
open(os.path.join(D, "a.txt"), "w").write("un\ndeux\ntrois\nquatre\n")
open(os.path.join(D, "b.txt"), "w").write("un\nDEUX\ntrois\ncinq\nsix\n")
open(os.path.join(D, "latin.txt"), "wb").write("Élève à l'école — coût 5 €".encode("cp1252"))
open(os.path.join(D, "notes.md"), "w").write("# Titre\n\n* point **gras**\n")
img = QImage(640, 400, QImage.Format_RGB32)
img.fill(QColor("#2E9E6A"))
p = QPainter(img)
p.fillRect(100, 100, 300, 150, QColor("#F2C94C"))
p.end()
img.save(os.path.join(D, "image.png"))
pw = QPdfWriter(os.path.join(D, "doc.pdf"))
pw.setPageSize(QPageSize(QPageSize.A4))
p = QPainter(pw)
p.drawText(200, 400, "Fuzzy Commander — page 1")
pw.newPage()
p.drawText(200, 400, "Page 2")
p.end()
with zipfile.ZipFile(os.path.join(D, "lettre.docx"), "w") as z:
    z.writestr("word/document.xml", """<?xml version="1.0"?><w:document xmlns:w="http://schemas.openxmlformats.org/wordprocessingml/2006/main"><w:body>
<w:p><w:pPr><w:pStyle w:val="Heading1"/></w:pPr><w:r><w:t>Objet du courrier</w:t></w:r></w:p>
<w:p><w:r><w:rPr><w:b/></w:rPr><w:t>Bonjour</w:t></w:r><w:r><w:t xml:space="preserve"> madame,</w:t></w:r></w:p></w:body></w:document>""")
open(os.path.join(D, "binaire.dat"), "wb").write(bytes(range(256)) * 10)
import wave, struct
with wave.open(os.path.join(D, "son.wav"), "w") as w:
    w.setnchannels(1); w.setsampwidth(2); w.setframerate(22050)
    w.writeframes(b"".join(struct.pack("<h", int(8000 * ((i // 50) % 2 * 2 - 1))) for i in range(22050)))
DST = os.path.join(HOME, "Destination")
os.makedirs(DST)


def pump(sec=0.5):
    end = time.time() + sec
    while time.time() < end:
        app.processEvents()
        time.sleep(0.01)


def wait_jobs(win, t=20):
    end = time.time() + t
    while (win.transfers.active() or win.transfers.queued()) and time.time() < end:
        pump(0.05)
    pump(0.3)


def shot(widget, name):
    widget.grab().save(os.path.join(SHOTS, name))


w = MainWindow()
w.resize(1400, 820)
w.show()
L, R = w.left, w.right
L.tab().navigate(L.tab().provider, D, force=True)
R.tab().navigate(R.tab().provider, DST, force=True)
pump(1)
w.set_active_panel(L)
names = [e.name for e in L.tab().model.entries]
print("left entries:", names)
assert "photo_0.txt" in names

# sélection par motif + copie F5
L.tab().select_pattern("photo_*.txt")
print("selected:", len(L.tab().selected_entries()))
w.copy_move("copy")
wait_jobs(w)
print("copied:", sorted(os.listdir(DST)))
assert len([n for n in os.listdir(DST) if n.startswith("photo_")]) == 5

# conflit -> réponse automatique « renommer pour tous »
w.transfers.conflict.disconnect()
w.transfers.conflict.connect(lambda job, a, b: job.answer((T.RENAME, True)))
L.tab().select_pattern("photo_*.txt")
w.copy_move("copy")
wait_jobs(w)
print("after conflict-rename:", len(os.listdir(DST)))

# nouveau dossier via provider + renommage par lot
from fuzzycommander.ui.rename_dialog import BatchRenameDialog
R.tab().reload()
pump(0.6)
w.set_active_panel(R)
R.tab().select_pattern("photo_*")
ents = R.tab().selected_entries()
dlg = BatchRenameDialog(w, R.tab().provider, DST, ents, {e.name for e in R.tab().model.all_entries})
dlg.name_mask.setText("vacances_[C]")
dlg.case.setCurrentIndex(2)
dlg.update_preview()
dlg.show()
pump(0.3)
shot(dlg, "batch_rename.png")
dlg._apply()
print("renamed:", sorted(os.listdir(DST))[:4])

# compression puis navigation dans l'archive
w.set_active_panel(L)
from fuzzycommander.core import archives as AR
AR.compress([os.path.join(D, "a.txt"), os.path.join(D, "sous dossier")], os.path.join(D, "paquet.7z"), "7z")
L.tab().reload()
pump(0.6)
arc = next(e for e in L.tab().model.entries if e.name == "paquet.7z")
w.open_entry(L, L.tab(), arc)
pump(0.6)
print("inside archive:", [e.name for e in L.tab().model.entries], L.path_edit.text())
L.tab().set_current_name("a.txt")
w.copy_move("copy")
wait_jobs(w)
print("extracted from 7z view:", os.path.exists(os.path.join(DST, "a.txt")))
L.tab().go_up()
pump(0.6)

# vues icônes + session
L.tab().set_view_mode("medium")
pump(0.3)
shot(w, "main_icons.png")
L.tab().set_view_mode("details")

# filtre rapide
L.tab().start_quick("filter", "photo")
pump(0.3)
print("filtered rows:", L.tab().model.rowCount())
shot(w, "main_filter.png")
L.tab().stop_quick()

# fenêtres
from fuzzycommander.ui.viewer import ViewerWindow
for f in ("image.png", "latin.txt", "doc.pdf", "lettre.docx", "notes.md", "binaire.dat") + (("son.wav",) if os.environ.get("FC_TEST_AUDIO") else ()):
    try:
        v = ViewerWindow(os.path.join(D, f), f, w)
        v.resize(800, 520)
        v.show()
        pump(0.8)
        shot(v, f"viewer_{f.replace('.', '_')}.png")
        print("viewer", f, "->", v.info.text()[:80])
        v.close()
    except Exception as e:
        import traceback; traceback.print_exc()
        print("VIEWER FAIL", f, e)

from fuzzycommander.ui.diff_dialog import DiffDialog
dd = DiffDialog(os.path.join(D, "a.txt"), os.path.join(D, "b.txt"), "a.txt", "b.txt", w)
dd.show(); pump(0.3); shot(dd, "diff.png"); print("diff:", dd.summary.text()); dd.close()

from fuzzycommander.ui.search_dialog import SearchDialog
from fuzzycommander.vfs.local import LOCAL
sd = SearchDialog(w, LOCAL, HOME, w)
sd.pattern.setText("*.txt"); sd.content.setText("bonjour"); sd.show(); sd.start()
end = time.time() + 10
while not sd.start_btn.isEnabled() and time.time() < end:
    pump(0.1)
pump(0.3)
print("search:", sd.status.text())
shot(sd, "search.png")
sd._feed(); pump(0.6)
print("results panel:", L.tab().title(), L.tab().model.rowCount())
shot(w, "main_results.png")
sd.close()
L.tab().navigate(LOCAL, D, force=True); pump(0.5)

from fuzzycommander.ui.sync_dialog import SyncDialog
sy = SyncDialog(w, LOCAL, D, LOCAL, DST, w)
sy.show(); sy.compare()
end = time.time() + 10
while not sy.rows and time.time() < end:
    pump(0.1)
pump(0.3)
print("sync:", sy.status.text())
shot(sy, "sync.png"); sy.close()

from fuzzycommander.ui.settings_dialog import SettingsDialog
for i in (0, 3, 4):
    sdlg = SettingsDialog(s, w.command_labels(), w, i)
    sdlg.show(); pump(0.2); shot(sdlg, f"settings_{i}.png"); sdlg.close()

from fuzzycommander.ui.site_manager import SiteManager
sm = SiteManager([{"id": "x1", "name": "Mon serveur", "protocol": "sftp", "host": "exemple.fr", "port": 22, "user": "harry"},
                  {"id": "x2", "name": "kDrive", "protocol": "webdav", "host": "https://123.connect.kdrive.infomaniak.com", "port": 443, "user": "moi"}], w)
sm.show(); pump(0.2); shot(sm, "sites.png"); sm.close()

from fuzzycommander.ui.dialogs import AboutDialog, CopyDialog, ConflictDialog, CompressDialog
ab = AboutDialog(w); ab.show(); pump(0.2); shot(ab, "about.png"); print(ab.diag.splitlines()[0]); ab.close()
cd = CopyDialog(w, "copy", 3, "x", DST); cd.show(); pump(0.2); shot(cd, "copy_dialog.png"); cd.close()

# transferts : un gros fichier limité pour voir la fenêtre en action
big = os.path.join(D, "gros.bin")
open(big, "wb").write(os.urandom(4_000_000))
job = w.transfers.add(T.Job("copy", [(LOCAL, big)], LOCAL, DST, title="gros.bin → Destination", speed_limit=1_500_000))
w.show_transfers()
pump(1.2)
w.transfers_win.table.selectRow(w.transfers_win.rows[job.id])
pump(0.3)
shot(w.transfers_win, "transfers.png")
shot(w, "main_transfer.png")
wait_jobs(w)

from fuzzycommander.ui.palette import CommandPalette
items = [(a.text().replace("&", ""), "Commande", a.shortcut().toString(), a.trigger, a.icon()) for a in w.cmds.values()]
cp = CommandPalette(items, w); cp.edit.setText("comp"); cp.show(); pump(0.2); shot(cp, "palette.png"); cp.close()

# thème clair
w.set_theme("light"); pump(0.3); shot(w, "main_light.png")
w.save_session()
print("session:", list(s["session"].keys()), len(s["session"]["left"]["tabs"]))
print("errors:", errors)
w.transfers.jobs.clear()
w.close()
print("UI OK")
