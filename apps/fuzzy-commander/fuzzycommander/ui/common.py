"""Utilitaires UI : threads de fond, ouverture système, téléchargement temporaire, outils externes."""
from __future__ import annotations

import os
import shlex
import shutil
import subprocess
import sys
import tempfile
import time

from PySide6.QtCore import QObject, QRunnable, QThreadPool, QUrl, Signal, Qt
from PySide6.QtGui import QDesktopServices
from PySide6.QtCore import QSize
from PySide6.QtGui import QPainter
from PySide6.QtWidgets import QApplication, QLabel, QMessageBox, QProgressDialog, QSizePolicy, QStyle, QStyleOption

from ..i18n import tr

IS_MAC = sys.platform == "darwin"
IS_WIN = os.name == "nt"


def fmt_date(ts: float) -> str:
    if not ts:
        return ""
    return time.strftime("%Y-%m-%d %H:%M", time.localtime(ts))


def fmt_eta(sec) -> str:
    if sec is None:
        return "—"
    sec = int(sec)
    h, rem = divmod(sec, 3600)
    m, s = divmod(rem, 60)
    return f"{h}:{m:02d}:{s:02d}" if h else f"{m}:{s:02d}"


class _Signals(QObject):
    done = Signal(object, object)   # résultat, exception


class Task(QRunnable):
    """Exécute fn() dans le pool de threads ; callback(résultat, erreur) sur le thread UI."""

    def __init__(self, fn, callback=None):
        super().__init__()
        self.fn = fn
        self.signals = _Signals()
        if callback:
            self.signals.done.connect(callback, Qt.QueuedConnection)
        self.setAutoDelete(True)

    def run(self):
        try:
            r = self.fn()
            self.signals.done.emit(r, None)
        except Exception as e:  # noqa
            self.signals.done.emit(None, e)


_keep = set()


def run_bg(fn, callback=None):
    t = Task(fn, callback)
    sig = t.signals
    _keep.add(sig)
    sig.done.connect(lambda *a: _keep.discard(sig))
    QThreadPool.globalInstance().start(t)
    return t


def run_with_progress(parent, label: str, fn):
    """Exécute fn() en arrière-plan avec une boîte d'attente ; renvoie le résultat ou lève l'erreur."""
    from PySide6.QtCore import QEventLoop
    dlg = QProgressDialog(label, None, 0, 0, parent)
    dlg.setWindowModality(Qt.WindowModal)
    dlg.setMinimumDuration(400)
    dlg.setCancelButton(None)
    loop = QEventLoop()
    box = {}

    def cb(res, err):
        box["r"], box["e"] = res, err
        loop.quit()

    run_bg(fn, cb)
    loop.exec()
    dlg.close()
    if box.get("e"):
        raise box["e"]
    return box.get("r")


def open_with_system(path: str):
    QDesktopServices.openUrl(QUrl.fromLocalFile(path))


def reveal_in_file_manager(path: str):
    try:
        if IS_MAC:
            subprocess.Popen(["open", "-R", path])
        elif IS_WIN:
            subprocess.Popen(["explorer", "/select,", os.path.normpath(path)])
        else:
            QDesktopServices.openUrl(QUrl.fromLocalFile(os.path.dirname(path)))
    except Exception:
        QDesktopServices.openUrl(QUrl.fromLocalFile(os.path.dirname(path)))


_temp_root = None


def temp_dir() -> str:
    global _temp_root
    if _temp_root is None:
        _temp_root = tempfile.mkdtemp(prefix="fuzzycommander_")
    return _temp_root


def cleanup_temp():
    if _temp_root:
        shutil.rmtree(_temp_root, ignore_errors=True)


def fetch_to_temp(provider, path: str, parent=None, max_size: int | None = None) -> str:
    """Copie un fichier distant (ou dans une archive) en local temporaire ; renvoie le chemin local."""
    lp = provider.local_path(path)
    if lp:
        return lp
    sub = tempfile.mkdtemp(dir=temp_dir())
    target = os.path.join(sub, provider.basename(path))

    def work():
        with provider.open_read(path) as fin, open(target, "wb") as fout:
            n = 0
            while True:
                b = fin.read(1 << 20)
                if not b:
                    break
                fout.write(b)
                n += len(b)
                if max_size and n > max_size:
                    break
        return target

    return run_with_progress(parent, tr("Downloading {name}…", name=provider.basename(path)), work)


def run_external(command: str, ctx: dict, cwd: str | None = None):
    """Lance un outil externe. Variables : %P chemin actif, %O chemin opposé, %F fichier(s) sélectionné(s)."""
    try:
        parts = shlex.split(command, posix=not IS_WIN)
    except ValueError:
        parts = command.split()
    out = []
    for p in parts:
        if p == "%F" and isinstance(ctx.get("%F"), list):
            out.extend(ctx["%F"])
            continue
        for k, v in ctx.items():
            if isinstance(v, list):
                v = v[0] if v else ""
            p = p.replace(k, v or "")
        out.append(p)
    if not out:
        return
    exe = out[0]
    if IS_MAC and exe.endswith(".app"):
        out = ["open", "-a", exe] + out[1:]
    subprocess.Popen(out, cwd=cwd if cwd and os.path.isdir(cwd) else None)


def open_terminal(directory: str | None, ssh: str | None = None, custom: str = ""):
    """Ouvre un terminal dans le dossier (ou une session ssh)."""
    if custom:
        run_external(custom, {"%P": directory or "", "%O": "", "%F": ""}, directory)
        return
    if IS_MAC:
        if ssh:
            script = f'tell application "Terminal" to do script "{ssh}"'
            subprocess.Popen(["osascript", "-e", script, "-e", 'tell application "Terminal" to activate'])
        else:
            subprocess.Popen(["open", "-a", "Terminal", directory or os.path.expanduser("~")])
    elif IS_WIN:
        if shutil.which("wt"):
            args = ["wt", "-d", directory or "."] if not ssh else ["wt", "cmd", "/k", ssh]
        else:
            args = ["cmd", "/c", "start", "cmd", "/K", ssh if ssh else f'cd /d "{directory}"']
        subprocess.Popen(args, shell=False)
    else:
        for term in ("x-terminal-emulator", "gnome-terminal", "konsole", "xfce4-terminal", "xterm"):
            if shutil.which(term):
                if ssh:
                    subprocess.Popen([term, "-e", ssh])
                else:
                    subprocess.Popen([term], cwd=directory)
                return
        raise RuntimeError(tr("No terminal found"))


def error_box(parent, msg: str, title: str | None = None):
    QMessageBox.critical(parent, title or tr("Error"), msg)


def confirm(parent, msg: str, title: str | None = None, default_yes=True) -> bool:
    r = QMessageBox.question(parent, title or tr("Confirmation"), msg,
                             QMessageBox.Yes | QMessageBox.No,
                             QMessageBox.Yes if default_yes else QMessageBox.No)
    return r == QMessageBox.Yes


class ElidedLabel(QLabel):
    """Étiquette qui ne fait jamais grandir sa fenêtre : un texte trop long (chemin…) est raccourci
    avec « … » au milieu ; le texte complet reste visible en info-bulle."""

    def __init__(self, text="", parent=None, mode=Qt.ElideMiddle):
        super().__init__(parent)
        self._full = ""
        self._mode = mode
        self.setSizePolicy(QSizePolicy.Ignored, QSizePolicy.Preferred)
        self.setMinimumWidth(40)
        self.setText(text)

    def setText(self, text):
        self._full = text or ""
        self.setToolTip(self._full if len(self._full) > 40 else "")
        super().setText(self._full)
        self.update()

    def text(self):
        return self._full

    def sizeHint(self):
        h = super().sizeHint().height()
        return QSize(min(super().sizeHint().width(), 400), h)

    def minimumSizeHint(self):
        return QSize(40, super().minimumSizeHint().height())

    def paintEvent(self, e):
        p = QPainter(self)
        r = self.contentsRect()
        txt = self.fontMetrics().elidedText(self._full, self._mode, r.width())
        p.setPen(self.palette().color(self.foregroundRole()))
        p.drawText(r, int(self.alignment()) or int(Qt.AlignLeft | Qt.AlignVCenter), txt)
