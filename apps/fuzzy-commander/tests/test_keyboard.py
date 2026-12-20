"""Interactions clavier (offscreen) : Tab, recherche rapide, Entrée, Retour arrière, Espace, F5, F7…"""
import os, sys, tempfile, time
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
os.environ["QT_QPA_PLATFORM"] = "offscreen"
HOME = tempfile.mkdtemp(); os.environ["HOME"] = HOME
from PySide6.QtCore import Qt
from PySide6.QtTest import QTest
from PySide6.QtWidgets import QApplication
app = QApplication([])
from fuzzycommander.settings import settings
s = settings(); s["confirm_copy"] = False
from fuzzycommander.ui import main_window
from fuzzycommander.ui.main_window import MainWindow
from fuzzycommander.vfs.local import LOCAL

def pump(t=0.4):
    e = time.time() + t
    while time.time() < e:
        app.processEvents(); time.sleep(0.01)

A = os.path.join(HOME, "A"); B = os.path.join(HOME, "B")
os.makedirs(os.path.join(A, "zeta")); os.makedirs(B)
for n in ("alpha.txt", "beta.txt", "gamma.log"):
    open(os.path.join(A, n), "w").write(n)
w = MainWindow(); w.show()
w.left.tab().navigate(LOCAL, A, force=True); w.right.tab().navigate(LOCAL, B, force=True); pump(0.8)
w.set_active_panel(w.left); v = w.left.tab().current_view(); v.setFocus(); pump()
QTest.keyClick(v, Qt.Key_Tab); pump()
print("Tab -> active right:", w.active_panel() is w.right)
QTest.keyClick(w.right.tab().current_view(), Qt.Key_Tab); pump()
print("Tab -> active left:", w.active_panel() is w.left)
QTest.keyClicks(v, "gam"); pump()
print("quick search ->", w.left.tab().current_entry().name)
QTest.keyClick(w.left.tab().quick, Qt.Key_Escape); pump()
w.left.tab().set_current_name("alpha.txt")
QTest.keyClick(v, Qt.Key_Space); pump()
print("space selects:", [e.name for e in w.left.tab().selected_entries(False)], "cursor ->", w.left.tab().current_entry().name)
QTest.keyClick(v, Qt.Key_Down); pump()
print("arrow keeps selection:", [e.name for e in w.left.tab().selected_entries(False)], "cursor ->", w.left.tab().current_entry().name)
QTest.keyClick(v, Qt.Key_Up); pump()
QTest.keyClick(v, Qt.Key_Space); pump()
print("space on beta:", [e.name for e in w.left.tab().selected_entries(False)])
QTest.keyClick(v, Qt.Key_F5); pump(1.5)
print("F5 copied:", sorted(os.listdir(B)))
w.left.tab().set_current_name("zeta"); QTest.keyClick(v, Qt.Key_Return); pump(0.8)
print("Enter ->", w.left.tab().path)
QTest.keyClick(v, Qt.Key_Backspace); pump(0.8)
print("Backspace ->", w.left.tab().path, "cursor on", w.left.tab().current_entry().name)
w.left.tab().set_current_name("gamma.log")
main_window.confirm = lambda *a, **k: True
from fuzzycommander.core import transfers as T
w.transfers.error.disconnect()
w.transfers.error.connect(lambda job, path, msg: (print("  error dialog:", msg[:60]), job.answer(T.RETRY)))
QTest.keyClick(v, Qt.Key_F8); pump(1.5)
print("F8 deleted (trash):", "gamma.log" not in os.listdir(A))
QTest.keyClick(v, Qt.Key_T, Qt.ControlModifier); pump(0.6)
print("Ctrl+T tabs:", w.left.tabs.count())
QTest.keyClick(w.left.tab().current_view(), Qt.Key_2, Qt.ControlModifier); pump(0.3)
print("Ctrl+2 view:", w.left.tab().view_mode)
w.transfers.jobs.clear(); w.close(); print("KEYBOARD OK")
