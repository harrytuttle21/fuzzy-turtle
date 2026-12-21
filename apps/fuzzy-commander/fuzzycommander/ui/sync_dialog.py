"""Comparaison / synchronisation de dossiers gauche ↔ droite avec prévisualisation des opérations."""
from __future__ import annotations

import threading

from PySide6.QtCore import QObject, Qt, Signal
from PySide6.QtGui import QColor
from PySide6.QtWidgets import (QAbstractItemView, QCheckBox, QComboBox, QDialog, QHBoxLayout, QHeaderView, QLabel,
                               QMenu, QMessageBox, QPushButton, QTableWidget, QTableWidgetItem, QVBoxLayout)

from ..core import sync as S
from ..core import transfers as T
from ..i18n import tr
from ..vfs.base import human_size
from .common import fmt_date

STATUS_TXT = {S.ONLY_LEFT: "Only left", S.ONLY_RIGHT: "Only right", S.LEFT_NEWER: "Left newer",
              S.RIGHT_NEWER: "Right newer", S.DIFFERENT: "Different", S.EQUAL: "Identical"}
ACTION_TXT = {S.A_NONE: "", S.A_TO_RIGHT: "→", S.A_TO_LEFT: "←", S.A_DEL_RIGHT: "✕ →", S.A_DEL_LEFT: "← ✕"}
STATUS_COL = {S.ONLY_LEFT: "#2F80ED", S.ONLY_RIGHT: "#9B51E0", S.LEFT_NEWER: "#2E9E6A", S.RIGHT_NEWER: "#F2994A",
              S.DIFFERENT: "#E5484D", S.EQUAL: None}


class _B(QObject):
    done = Signal(object, object)
    progress = Signal(str)


class SyncDialog(QDialog):
    def __init__(self, main, lp, lpath, rp, rpath, parent=None):
        super().__init__(parent)
        self.main, self.lp, self.lpath, self.rp, self.rpath = main, lp, lpath, rp, rpath
        self.setWindowTitle(tr("Synchronize folders"))
        self.resize(1150, 700)
        self.rows: list[S.SyncRow] = []
        self._cancel = False
        self.b = _B()
        self.b.done.connect(self._compared)
        self.b.progress.connect(lambda s: self.status.setText(tr("Comparing: {p}", p=s)))

        head = QHBoxLayout()
        head.addWidget(QLabel(f"<b>{tr('Left')}</b> : {lp.url(lpath) if not lp.is_local else lpath}"), 1)
        head.addWidget(QLabel(f"<b>{tr('Right')}</b> : {rp.url(rpath) if not rp.is_local else rpath}"), 1)

        opts = QHBoxLayout()
        self.by_date = QCheckBox(tr("Date"))
        self.by_date.setChecked(True)
        self.by_size = QCheckBox(tr("Size"))
        self.by_size.setChecked(True)
        self.content = QComboBox()
        self.content.addItem(tr("No content check"), None)
        self.content.addItem("CRC32", "crc32")
        self.content.addItem("SHA-256", "sha256")
        self.recursive = QCheckBox(tr("Sub-folders"))
        self.recursive.setChecked(True)
        self.hidden = QCheckBox(tr("Hidden files"))
        self.mode = QComboBox()
        self.mode.addItem(tr("Bidirectional (newest wins)"), S.MODE_BIDIR)
        self.mode.addItem(tr("Mirror left → right"), S.MODE_MIRROR_LR)
        self.mode.addItem(tr("Mirror right → left"), S.MODE_MIRROR_RL)
        self.mode.currentIndexChanged.connect(self._remode)
        self.cmp_btn = QPushButton(tr("Compare"))
        self.cmp_btn.setDefault(True)
        self.cmp_btn.clicked.connect(self.compare)
        for w in (QLabel(tr("Compare by:")), self.by_date, self.by_size, self.content, self.recursive, self.hidden):
            opts.addWidget(w)
        opts.addStretch(1)
        opts.addWidget(QLabel(tr("Mode:")))
        opts.addWidget(self.mode)
        opts.addWidget(self.cmp_btn)

        filt = QHBoxLayout()
        filt.addWidget(QLabel(tr("Show:")))
        self.show_filters = {}
        for st in (S.ONLY_LEFT, S.ONLY_RIGHT, S.LEFT_NEWER, S.RIGHT_NEWER, S.DIFFERENT, S.EQUAL):
            cb = QCheckBox(tr(STATUS_TXT[st]))
            cb.setChecked(st != S.EQUAL)
            cb.toggled.connect(self._fill)
            self.show_filters[st] = cb
            filt.addWidget(cb)
        filt.addStretch(1)

        self.table = QTableWidget(0, 6)
        self.table.setHorizontalHeaderLabels([tr("File"), tr("Left size"), tr("Left date"), tr("Action"),
                                              tr("Right date"), tr("Right size")])
        h = self.table.horizontalHeader()
        h.setSectionResizeMode(0, QHeaderView.Stretch)
        for c, w in ((1, 90), (2, 130), (3, 70), (4, 130), (5, 90)):
            h.resizeSection(c, w)
        self.table.verticalHeader().hide()
        self.table.setSelectionBehavior(QAbstractItemView.SelectRows)
        self.table.setEditTriggers(QAbstractItemView.NoEditTriggers)
        self.table.setContextMenuPolicy(Qt.CustomContextMenu)
        self.table.customContextMenuRequested.connect(self._menu)

        from .common import ElidedLabel
        self.status = ElidedLabel()
        bottom = QHBoxLayout()
        bottom.addWidget(self.status, 1)
        self.diff_btn = QPushButton(tr("Compare contents (diff)"))
        self.diff_btn.clicked.connect(self._diff)
        self.go_btn = QPushButton(tr("Synchronize…"))
        self.go_btn.clicked.connect(self.synchronize)
        self.go_btn.setEnabled(False)
        close = QPushButton(tr("Close"))
        close.clicked.connect(self.close)
        for b in (self.diff_btn, self.go_btn, close):
            bottom.addWidget(b)

        lay = QVBoxLayout(self)
        lay.addLayout(head)
        lay.addLayout(opts)
        lay.addLayout(filt)
        lay.addWidget(self.table, 1)
        lay.addLayout(bottom)

    def compare(self):
        self.cmp_btn.setEnabled(False)
        self.go_btn.setEnabled(False)
        self._cancel = False
        args = dict(by_date=self.by_date.isChecked(), by_size=self.by_size.isChecked(),
                    by_content=self.content.currentData(), recursive=self.recursive.isChecked(),
                    include_hidden=self.hidden.isChecked())
        lp, rp = self.lp, self.rp

        def work():
            try:
                rows = S.compare(lp, self.lpath, rp, self.rpath, cancel=lambda: self._cancel,
                                 progress=self.b.progress.emit, **args)
                self.b.done.emit(rows, None)
            except Exception as e:
                self.b.done.emit(None, e)
        threading.Thread(target=work, daemon=True).start()

    def _compared(self, rows, err):
        self.cmp_btn.setEnabled(True)
        if err:
            self.status.setText(tr("Error: {e}", e=err))
            return
        self.rows = rows
        S.assign_actions(self.rows, self.mode.currentData())
        self._fill()

    def _remode(self):
        if self.rows:
            S.assign_actions(self.rows, self.mode.currentData())
            self._fill()

    def _fill(self):
        vis = [r for r in self.rows if self.show_filters[r.status].isChecked()]
        self.visible = vis
        self.table.setRowCount(len(vis))
        for i, r in enumerate(vis):
            name = QTableWidgetItem(r.rel + ("/" if r.is_dir else ""))
            col = STATUS_COL.get(r.status)
            name.setToolTip(tr(STATUS_TXT[r.status]))
            if col:
                name.setForeground(QColor(col))
            self.table.setItem(i, 0, name)
            l, rr = r.left, r.right
            self.table.setItem(i, 1, QTableWidgetItem(human_size(l.size) if l and not l.is_dir else ""))
            self.table.setItem(i, 2, QTableWidgetItem(fmt_date(l.mtime) if l else ""))
            a = QTableWidgetItem(ACTION_TXT[r.action])
            a.setTextAlignment(Qt.AlignCenter)
            if r.action in (S.A_DEL_LEFT, S.A_DEL_RIGHT):
                a.setForeground(QColor("#E5484D"))
            self.table.setItem(i, 3, a)
            self.table.setItem(i, 4, QTableWidgetItem(fmt_date(rr.mtime) if rr else ""))
            self.table.setItem(i, 5, QTableWidgetItem(human_size(rr.size) if rr and not rr.is_dir else ""))
        counts = {}
        for r in self.rows:
            counts[r.status] = counts.get(r.status, 0) + 1
        todo = sum(1 for r in self.rows if r.action != S.A_NONE)
        self.status.setText(" · ".join(f"{tr(STATUS_TXT[k])}: {v}" for k, v in counts.items()) +
                            "  —  " + tr("{n} operation(s) planned", n=todo))
        self.go_btn.setEnabled(todo > 0)

    def _menu(self, pos):
        rows = sorted({i.row() for i in self.table.selectedIndexes()})
        if not rows:
            return
        m = QMenu(self)
        for label, act in ((tr("Copy to the right →"), S.A_TO_RIGHT), (tr("← Copy to the left"), S.A_TO_LEFT),
                           (tr("Do nothing"), S.A_NONE), (tr("Delete on the right"), S.A_DEL_RIGHT),
                           (tr("Delete on the left"), S.A_DEL_LEFT)):
            m.addAction(label, lambda a=act: self._set_action(rows, a))
        m.exec(self.table.viewport().mapToGlobal(pos))

    def _set_action(self, rows, act):
        for i in rows:
            r = self.visible[i]
            if act == S.A_TO_RIGHT and not r.left or act == S.A_TO_LEFT and not r.right:
                continue
            if act == S.A_DEL_RIGHT and not r.right or act == S.A_DEL_LEFT and not r.left:
                continue
            r.action = act
        self._fill()

    def _diff(self):
        i = self.table.currentRow()
        if i < 0:
            return
        r = self.visible[i]
        if r.left and r.right and not r.is_dir:
            self.main.diff_files(self.lp, r.left.path, self.rp, r.right.path)

    def synchronize(self):
        todo = [r for r in self.rows if r.action != S.A_NONE]
        n_r = sum(1 for r in todo if r.action == S.A_TO_RIGHT)
        n_l = sum(1 for r in todo if r.action == S.A_TO_LEFT)
        n_d = sum(1 for r in todo if r.action in (S.A_DEL_LEFT, S.A_DEL_RIGHT))
        msg = tr("Copy {r} item(s) to the right, {l} to the left and delete {d} item(s)?", r=n_r, l=n_l, d=n_d)
        if QMessageBox.question(self, tr("Synchronize"), msg) != QMessageBox.Yes:
            return
        rows = list(self.rows)
        lp, rp, lpath, rpath = self.lp, self.rp, self.lpath, self.rpath

        def task(job):
            lpc = lp.clone() if not lp.is_local else lp
            rpc = rp.clone() if not rp.is_local else rp
            try:
                S.execute(rows, lpc, lpath, rpc, rpath, job)
            finally:
                if lpc is not lp:
                    lpc.close()
                if rpc is not rp:
                    rpc.close()
        job = T.Job("task", title=tr("Synchronize {a} ↔ {b}", a=lp.basename(lpath), b=rp.basename(rpath)), task_fn=task)
        job.files_total = len(todo)
        self.main.transfers.add(job)
        self.main.show_transfers()
        job_done = lambda j: (self.compare() if j is job else None)
        self.main.transfers.job_finished.connect(job_done)
