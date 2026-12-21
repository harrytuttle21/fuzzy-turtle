"""Boîtes de dialogue : copie/déplacement, conflits, erreurs, compression, extraction, favoris, À propos."""
from __future__ import annotations

import os
import platform
import sys

from PySide6.QtCore import Qt, QSize
from PySide6.QtGui import QGuiApplication
from PySide6.QtWidgets import (QAbstractItemView, QCheckBox, QComboBox, QDialog, QDialogButtonBox, QFormLayout,
                               QGridLayout, QGroupBox, QHBoxLayout, QLabel, QLineEdit, QListWidget,
                               QListWidgetItem, QMessageBox, QPushButton, QSlider, QSpinBox, QTableWidget,
                               QTableWidgetItem, QTextBrowser, QVBoxLayout, QWidget, QHeaderView)

from .. import APP_NAME, BUILD, LICENSE, PUBLISHER, VERSION
from ..core import transfers as T
from ..core.archives import WRITE_FORMATS
from ..i18n import tr
from ..vfs.base import human_size
from . import icons
from .common import ElidedLabel, fmt_date


# =============================================================================
class CopyDialog(QDialog):
    """Confirmation copie/déplacement avec cible éditable et options de transfert."""

    def __init__(self, parent, op: str, count: int, first_name: str, target: str):
        super().__init__(parent)
        self.setWindowTitle(tr("Copy") if op == "copy" else tr("Move"))
        self.setMinimumWidth(560)
        self.setMaximumWidth(900)
        lay = QVBoxLayout(self)
        what = first_name if count == 1 else tr("{n} items", n=count)
        lab = ElidedLabel(tr("Copy {what} to:", what=what) if op == "copy" else tr("Move {what} to:", what=what),
                          mode=Qt.ElideMiddle)
        lay.addWidget(lab)
        self.target = QLineEdit(target)
        lay.addWidget(self.target)

        box = QGroupBox(tr("Options"))
        f = QFormLayout(box)
        self.conflict = QComboBox()
        for label, val in ((tr("Ask"), None), (tr("Overwrite"), T.OVERWRITE), (tr("Skip"), T.SKIP),
                           (tr("Overwrite if newer"), T.OVERWRITE_OLDER), (tr("Rename automatically"), T.RENAME)):
            self.conflict.addItem(label, val)
        f.addRow(tr("If the file exists:"), self.conflict)
        self.priority = QComboBox()
        self.priority.addItem(tr("High"), T.PRIO_HIGH)
        self.priority.addItem(tr("Normal"), T.PRIO_NORMAL)
        self.priority.addItem(tr("Low"), T.PRIO_LOW)
        self.priority.setCurrentIndex(1)
        f.addRow(tr("Priority:"), self.priority)
        self.limit = QSpinBox()
        self.limit.setRange(0, 10_000_000)
        self.limit.setSuffix(" " + tr("KB/s"))
        self.limit.setSpecialValueText(tr("Unlimited"))
        f.addRow(tr("Speed limit:"), self.limit)
        self.keep_date = QCheckBox(tr("Preserve modification dates"))
        self.keep_date.setChecked(True)
        f.addRow("", self.keep_date)
        self.background = QCheckBox(tr("Run in background (do not show the transfer window)"))
        f.addRow("", self.background)
        lay.addWidget(box)

        bb = QDialogButtonBox(QDialogButtonBox.Ok | QDialogButtonBox.Cancel)
        bb.button(QDialogButtonBox.Ok).setText(tr("Start"))
        bb.accepted.connect(self.accept)
        bb.rejected.connect(self.reject)
        lay.addWidget(bb)
        self.target.setFocus()
        self.target.selectAll()


# =============================================================================
class ConflictDialog(QDialog):
    def __init__(self, parent, src, dst):
        super().__init__(parent)
        self.setWindowTitle(tr("File already exists"))
        self.result_value = (T.CANCEL, False)
        lay = QVBoxLayout(self)
        lay.addWidget(QLabel(tr("The target already contains:")))
        nm = ElidedLabel(dst.path or dst.name)
        f = nm.font()
        f.setBold(True)
        nm.setFont(f)
        lay.addWidget(nm)
        g = QGridLayout()
        g.addWidget(QLabel(tr("Source:")), 0, 0)
        g.addWidget(QLabel(f"{human_size(src.size)} — {fmt_date(src.mtime)}"), 0, 1)
        g.addWidget(QLabel(tr("Target:")), 1, 0)
        g.addWidget(QLabel(f"{human_size(dst.size)} — {fmt_date(dst.mtime)}"), 1, 1)
        newer = tr("source is newer") if src.mtime > dst.mtime + 1 else (
            tr("target is newer") if dst.mtime > src.mtime + 1 else tr("same date"))
        g.addWidget(QLabel(f"<i>{newer}</i>"), 2, 1)
        lay.addLayout(g)
        self.apply_all = QCheckBox(tr("Apply to all"))
        lay.addWidget(self.apply_all)
        row = QHBoxLayout()
        for label, val in ((tr("Overwrite"), T.OVERWRITE), (tr("Overwrite if newer"), T.OVERWRITE_OLDER),
                           (tr("Skip"), T.SKIP), (tr("Rename"), T.RENAME), (tr("Cancel"), T.CANCEL)):
            b = QPushButton(label)
            b.clicked.connect(lambda _=False, v=val: self._done(v))
            row.addWidget(b)
        lay.addLayout(row)

    def _done(self, v):
        self.result_value = (v, self.apply_all.isChecked())
        self.accept()


class ErrorDialog(QDialog):
    def __init__(self, parent, path, message):
        super().__init__(parent)
        self.setWindowTitle(tr("Transfer error"))
        self.result_value = T.CANCEL
        lay = QVBoxLayout(self)
        pl = ElidedLabel(path)
        f = pl.font()
        f.setBold(True)
        pl.setFont(f)
        lay.addWidget(pl)
        lab = QLabel(message)
        lab.setWordWrap(True)
        lab.setTextInteractionFlags(Qt.TextSelectableByMouse)
        lab.setMaximumWidth(640)
        lay.addWidget(lab)
        row = QHBoxLayout()
        for label, val in ((tr("Retry"), T.RETRY), (tr("Ignore"), T.IGNORE), (tr("Ignore all"), T.IGNORE_ALL),
                           (tr("Cancel"), T.CANCEL)):
            b = QPushButton(label)
            b.clicked.connect(lambda _=False, v=val: self._done(v))
            row.addWidget(b)
        lay.addLayout(row)
        self.setMinimumWidth(480)

    def _done(self, v):
        self.result_value = v
        self.accept()


# =============================================================================
class CompressDialog(QDialog):
    def __init__(self, parent, default_name: str, current_dir: str, opposite_dir: str | None):
        super().__init__(parent)
        self.setWindowTitle(tr("Compress"))
        self.setMinimumWidth(520)
        self.current_dir, self.opposite_dir = current_dir, opposite_dir
        f = QFormLayout(self)
        self.name = QLineEdit(default_name)
        f.addRow(tr("Archive name:"), self.name)
        self.fmt = QComboBox()
        for x in WRITE_FORMATS:
            self.fmt.addItem("." + x, x)
        self.fmt.currentIndexChanged.connect(self._fmt_changed)
        f.addRow(tr("Format:"), self.fmt)
        lv = QHBoxLayout()
        self.level = QSlider(Qt.Horizontal)
        self.level.setRange(0, 9)
        self.level.setValue(6)
        self.level_lab = QLabel("6")
        self.level.valueChanged.connect(lambda v: self.level_lab.setText(str(v) + (" (" + tr("store") + ")" if v == 0 else "")))
        lv.addWidget(self.level, 1)
        lv.addWidget(self.level_lab)
        f.addRow(tr("Compression level:"), lv)
        self.dest = QComboBox()
        self.dest.addItem(tr("Current folder"), "current")
        if opposite_dir:
            self.dest.addItem(tr("Opposite panel"), "opposite")
        from ..settings import settings
        self.dest.setCurrentIndex(max(0, self.dest.findData(settings().get("compress_dest", "opposite"))))
        f.addRow(tr("Destination:"), self.dest)
        self.password = QLineEdit()
        self.password.setEchoMode(QLineEdit.Password)
        self.password.setPlaceholderText(tr("optional (7z only)"))
        f.addRow(tr("Password:"), self.password)
        bb = QDialogButtonBox(QDialogButtonBox.Ok | QDialogButtonBox.Cancel)
        bb.accepted.connect(self.accept)
        bb.rejected.connect(self.reject)
        f.addRow(bb)
        self._fmt_changed()

    def _fmt_changed(self):
        self.password.setEnabled(self.fmt.currentData() == "7z")
        base = self.name.text()
        for x in WRITE_FORMATS:
            if base.endswith("." + x):
                base = base[: -len(x) - 1]
        self.name.setText(base + "." + self.fmt.currentData())

    def destination(self) -> str:
        d = self.opposite_dir if self.dest.currentData() == "opposite" else self.current_dir
        return os.path.join(d, self.name.text())


class ExtractDialog(QDialog):
    def __init__(self, parent, archive_names: list[str], current_dir: str, opposite_dir: str | None, subfolder: str):
        super().__init__(parent)
        self.setWindowTitle(tr("Extract"))
        self.setMinimumWidth(520)
        f = QFormLayout(self)
        f.addRow(tr("Archives:"), ElidedLabel(", ".join(archive_names[:5]) + (" …" if len(archive_names) > 5 else ""),
                                              mode=Qt.ElideRight))
        self.dest = QComboBox()
        self.dest.setSizeAdjustPolicy(QComboBox.AdjustToMinimumContentsLengthWithIcon)
        self.dest.setMinimumContentsLength(30)
        self.dest.addItem(tr("Current folder"), current_dir)
        if opposite_dir:
            self.dest.addItem(tr("Opposite panel"), opposite_dir)
        from ..settings import settings
        if settings().get("extract_dest", "opposite") == "opposite" and self.dest.count() > 1:
            self.dest.setCurrentIndex(1)
        f.addRow(tr("Destination:"), self.dest)
        self.sub = QCheckBox(tr("Into a sub-folder named after the archive"))
        self.sub.setChecked(True)
        f.addRow("", self.sub)
        self.password = QLineEdit()
        self.password.setEchoMode(QLineEdit.Password)
        self.password.setPlaceholderText(tr("optional"))
        f.addRow(tr("Password:"), self.password)
        self.test = QCheckBox(tr("Test archive integrity first"))
        f.addRow("", self.test)
        bb = QDialogButtonBox(QDialogButtonBox.Ok | QDialogButtonBox.Cancel)
        bb.accepted.connect(self.accept)
        bb.rejected.connect(self.reject)
        f.addRow(bb)


# =============================================================================
class FavoritesDialog(QDialog):
    def __init__(self, parent, favorites: list[dict]):
        super().__init__(parent)
        self.setWindowTitle(tr("Manage favorites"))
        self.resize(640, 380)
        lay = QVBoxLayout(self)
        self.table = QTableWidget(0, 2)
        self.table.setHorizontalHeaderLabels([tr("Name"), tr("Location")])
        self.table.horizontalHeader().setSectionResizeMode(1, QHeaderView.Stretch)
        self.table.setSelectionBehavior(QAbstractItemView.SelectRows)
        for fav in favorites:
            self._add(fav.get("name", ""), fav.get("url", ""))
        lay.addWidget(self.table)
        row = QHBoxLayout()
        for label, fn in ((tr("Add"), lambda: self._add(tr("New favorite"), os.path.expanduser("~"))),
                          (tr("Remove"), self._remove), (tr("Up"), lambda: self._move(-1)), (tr("Down"), lambda: self._move(1))):
            b = QPushButton(label)
            b.clicked.connect(fn)
            row.addWidget(b)
        row.addStretch(1)
        lay.addLayout(row)
        bb = QDialogButtonBox(QDialogButtonBox.Ok | QDialogButtonBox.Cancel)
        bb.accepted.connect(self.accept)
        bb.rejected.connect(self.reject)
        lay.addWidget(bb)

    def _add(self, name, url):
        r = self.table.rowCount()
        self.table.insertRow(r)
        self.table.setItem(r, 0, QTableWidgetItem(name))
        self.table.setItem(r, 1, QTableWidgetItem(url))

    def _remove(self):
        for r in sorted({i.row() for i in self.table.selectedIndexes()}, reverse=True):
            self.table.removeRow(r)

    def _move(self, d):
        r = self.table.currentRow()
        k = r + d
        if r < 0 or not (0 <= k < self.table.rowCount()):
            return
        for c in range(2):
            a, b = self.table.takeItem(r, c), self.table.takeItem(k, c)
            self.table.setItem(r, c, b)
            self.table.setItem(k, c, a)
        self.table.selectRow(k)

    def favorites(self):
        out = []
        for r in range(self.table.rowCount()):
            n, u = self.table.item(r, 0), self.table.item(r, 1)
            if u and u.text().strip():
                out.append({"name": (n.text() if n else "") or u.text(), "url": u.text().strip()})
        return out


# =============================================================================
def diagnostics_text() -> str:
    import PySide6
    from PySide6.QtCore import qVersion
    mods = []
    for name in ("paramiko", "py7zr", "cryptography", "keyring", "rarfile"):
        try:
            m = __import__(name)
            mods.append(f"  {name}: {getattr(m, '__version__', 'ok')}")
        except Exception:
            mods.append(f"  {name}: {tr('not installed')}")
    for name, mod in (("QtPdf", "PySide6.QtPdf"), ("QtMultimedia", "PySide6.QtMultimedia")):
        try:
            __import__(mod)
            mods.append(f"  {name}: ok")
        except Exception:
            mods.append(f"  {name}: {tr('unavailable')}")
    from .. import secrets
    lines = [
        f"{APP_NAME} {VERSION} (build {BUILD}) — {PUBLISHER}",
        f"OS: {platform.platform()} ({platform.system()} {platform.release()})",
        f"Architecture: {platform.machine()}",
        f"Python: {sys.version.split()[0]}",
        f"Qt: {qVersion()} / PySide6 {PySide6.__version__}",
        f"Screen: {QGuiApplication.primaryScreen().size().width()}x{QGuiApplication.primaryScreen().size().height()} "
        f"@{QGuiApplication.primaryScreen().devicePixelRatio()}x",
        f"Password storage: {secrets.backend_name()}",
        "Modules:",
    ] + mods
    return "\n".join(lines)


class AboutDialog(QDialog):
    def __init__(self, parent=None):
        super().__init__(parent)
        self.setWindowTitle(tr("About {app}", app=APP_NAME))
        self.setMinimumWidth(520)
        lay = QVBoxLayout(self)
        top = QHBoxLayout()
        ic = QLabel()
        ic.setPixmap(icons.app_icon().pixmap(QSize(96, 96)))
        top.addWidget(ic)
        info = QLabel(f"<h2 style='margin:0'>{APP_NAME}</h2>"
                      f"<p style='margin:2px 0'>{tr('Version')} <b>v{VERSION}</b> — build {BUILD}</p>"
                      f"<p style='margin:2px 0'>{tr('Publisher')} : <b>{PUBLISHER}</b></p>"
                      f"<p style='margin:2px 0; color:gray'>{LICENSE}</p>")
        info.setWordWrap(True)
        top.addWidget(info, 1)
        lay.addLayout(top)
        credits = QTextBrowser()
        credits.setOpenExternalLinks(True)
        credits.setMaximumHeight(170)
        credits.setHtml(
            "<b>" + tr("Third-party libraries") + "</b><ul>"
            "<li>Qt 6 / PySide6 — LGPL v3 (The Qt Company)</li>"
            "<li>Paramiko — LGPL 2.1 (SFTP)</li>"
            "<li>py7zr — LGPL 2.1 (7-Zip)</li>"
            "<li>Python standard library — PSF (ftplib, zipfile, tarfile, difflib)</li>"
            "<li>keyring — MIT (" + tr("optional") + ")</li>"
            "</ul>")
        lay.addWidget(credits)
        self.diag = diagnostics_text()
        row = QHBoxLayout()
        cp = QPushButton(tr("Copy system / diagnostic info"))
        cp.clicked.connect(self._copy)
        row.addWidget(cp)
        row.addStretch(1)
        ok = QPushButton(tr("Close"))
        ok.clicked.connect(self.accept)
        ok.setDefault(True)
        row.addWidget(ok)
        lay.addLayout(row)

    def _copy(self):
        QGuiApplication.clipboard().setText(self.diag)
        QMessageBox.information(self, APP_NAME, tr("Diagnostic information copied to the clipboard."))
