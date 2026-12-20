"""Presse-papiers : copier/couper/coller, URLs Finder, coller dans un dossier, Maj = déplacer, largeur fixe de l'indicateur."""
import os, sys, tempfile, time
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
os.environ["QT_QPA_PLATFORM"] = "offscreen"
HOME = tempfile.mkdtemp(); os.environ["HOME"] = HOME
from PySide6.QtCore import QMimeData, QUrl
from PySide6.QtGui import QGuiApplication
from PySide6.QtWidgets import QApplication
app = QApplication([])
from fuzzycommander.settings import settings
settings()["confirm_copy"] = False
from fuzzycommander.ui.main_window import MainWindow
from fuzzycommander.vfs.local import LOCAL
from fuzzycommander.core import transfers as T

def pump(t=0.5):
    e = time.time() + t
    while time.time() < e: app.processEvents(); time.sleep(0.01)
def wait(w):
    e = time.time() + 15
    while (w.transfers.active() or w.transfers.queued()) and time.time() < e: pump(0.05)
    pump(0.4)

A, B, F = (os.path.join(HOME, x) for x in ("A", "B", "Finder"))
for d in (A, B, F, os.path.join(B, "sub")): os.makedirs(d)
for n in ("un.txt", "deux.txt"): open(os.path.join(A, n), "w").write(n)
open(os.path.join(F, "depuis_finder.txt"), "w").write("finder")
w = MainWindow(); w.show()
w.left.tab().navigate(LOCAL, A, force=True); w.right.tab().navigate(LOCAL, B, force=True); pump(0.8)
w.set_active_panel(w.left); w.left.tab().set_current_name("un.txt")
w.clip_copy()
md = QGuiApplication.clipboard().mimeData()
print("clipboard urls for Finder:", [u.toLocalFile().replace(HOME, "~") for u in md.urls()])
w.set_active_panel(w.right); w.paste(); wait(w)
print("paste copy ->", sorted(os.listdir(B)), "source kept:", os.path.exists(os.path.join(A, "un.txt")))
w.set_active_panel(w.left); w.left.tab().set_current_name("deux.txt"); w.clip_copy(cut=True)
w.set_active_panel(w.right); w.paste(target=os.path.join(B, "sub")); wait(w)
print("cut+paste into sub ->", os.listdir(os.path.join(B, "sub")), "source gone:", not os.path.exists(os.path.join(A, "deux.txt")))
# copie faite dans le Finder (URLs seules), collée avec Maj = déplacer
m = QMimeData(); m.setUrls([QUrl.fromLocalFile(os.path.join(F, "depuis_finder.txt"))]); QGuiApplication.clipboard().setMimeData(m)
w.paste(move=True); wait(w)
print("Finder paste (move) ->", sorted(os.listdir(B)), "Finder folder now:", os.listdir(F))
# coller au même endroit = duplication
w.right.tab().reload(); pump(0.5); w.right.tab().set_current_name("un.txt"); w.clip_copy(); w.paste(); wait(w)
print("paste in same folder ->", sorted(os.listdir(B)))
# largeur fixe de l'indicateur
widths = set()
for txt in ("1 transfer(s) — 5 % — 3 B/s", "12 transfer(s) — 100 % — 222.2 MB/s", "No transfer"):
    w.tr_btn.setText(txt); pump(0.05); widths.add(w.tr_btn.width())
print("indicator widths:", widths)
w.transfers.jobs.clear(); w.close(); print("CLIPBOARD OK")
