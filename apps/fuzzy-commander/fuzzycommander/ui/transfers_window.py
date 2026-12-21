"""Fenêtre du gestionnaire de transferts + journal des erreurs."""
from __future__ import annotations

from PySide6.QtCore import Qt
from PySide6.QtWidgets import (QAbstractItemView, QComboBox, QDialog, QFileDialog, QFormLayout, QHBoxLayout,
                               QHeaderView, QLabel, QProgressBar, QPushButton, QSpinBox, QTableWidget,
                               QTableWidgetItem, QToolButton, QVBoxLayout, QWidget)

from ..core import transfers as T
from ..i18n import tr
from ..vfs.base import human_size
from . import icons
from .common import ElidedLabel, fmt_eta

STATE_LABELS = {
    T.QUEUED: "Queued", T.PREPARING: "Preparing", T.RUNNING: "Running", T.PAUSED: "Paused",
    T.DONE: "Done", T.FAILED: "Failed", T.CANCELLED: "Cancelled",
}
OP_LABELS = {"copy": "Copy", "move": "Move", "delete": "Delete", "task": "Task"}
PRIO_LABELS = {T.PRIO_HIGH: "High", T.PRIO_NORMAL: "Normal", T.PRIO_LOW: "Low"}


class TransfersWindow(QDialog):
    def __init__(self, manager: T.TransferManager, parent=None):
        super().__init__(parent)
        self.m = manager
        self.setWindowTitle(tr("Transfer manager"))
        self.resize(900, 420)
        self.setWindowFlag(Qt.WindowStaysOnTopHint, False)
        self.rows: dict[int, int] = {}

        self.table = QTableWidget(0, 8)
        self.table.setHorizontalHeaderLabels([tr("#"), tr("Operation"), tr("Description"), tr("State"),
                                              tr("Progress"), tr("Speed"), tr("Remaining"), tr("Priority")])
        h = self.table.horizontalHeader()
        h.setSectionResizeMode(2, QHeaderView.Stretch)
        for c, w in ((0, 40), (1, 90), (3, 90), (4, 160), (5, 90), (6, 80), (7, 80)):
            h.resizeSection(c, w)
        self.table.verticalHeader().hide()
        self.table.setSelectionBehavior(QAbstractItemView.SelectRows)
        self.table.setSelectionMode(QAbstractItemView.SingleSelection)
        self.table.setTextElideMode(Qt.ElideMiddle)
        self.table.setEditTriggers(QAbstractItemView.NoEditTriggers)
        self.table.itemSelectionChanged.connect(self._update_details)

        # détails de la tâche sélectionnée
        self.cur_label = ElidedLabel("—")
        self.file_bar = QProgressBar()
        self.file_bar.setRange(0, 1000)
        self.totals = ElidedLabel("", mode=Qt.ElideRight)
        self.limit = QSpinBox()
        self.limit.setRange(0, 10_000_000)
        self.limit.setSuffix(" " + tr("KB/s"))
        self.limit.setSpecialValueText(tr("Unlimited"))
        self.limit.valueChanged.connect(self._set_limit)
        self.global_limit = QSpinBox()
        self.global_limit.setRange(0, 10_000_000)
        self.global_limit.setSuffix(" " + tr("KB/s"))
        self.global_limit.setSpecialValueText(tr("Unlimited"))
        self.global_limit.setValue(self.m.global_limit // 1024)
        self.global_limit.valueChanged.connect(lambda v: setattr(self.m, "global_limit", v * 1024))
        self.prio = QComboBox()
        for p in (T.PRIO_HIGH, T.PRIO_NORMAL, T.PRIO_LOW):
            self.prio.addItem(tr(PRIO_LABELS[p]), p)
        self.prio.activated.connect(self._set_prio)
        self.concurrent = QSpinBox()
        self.concurrent.setRange(1, 8)
        self.concurrent.setValue(self.m.max_concurrent)
        self.concurrent.valueChanged.connect(self._set_concurrent)

        form = QFormLayout()
        form.addRow(tr("Current file:"), self.cur_label)
        form.addRow(tr("File progress:"), self.file_bar)
        form.addRow(tr("Totals:"), self.totals)
        lim = QHBoxLayout()
        lim.addWidget(QLabel(tr("This transfer:")))
        lim.addWidget(self.limit)
        lim.addSpacing(16)
        lim.addWidget(QLabel(tr("All transfers:")))
        lim.addWidget(self.global_limit)
        lim.addSpacing(16)
        lim.addWidget(QLabel(tr("Simultaneous:")))
        lim.addWidget(self.concurrent)
        lim.addStretch(1)
        form.addRow(tr("Speed limit:"), lim)

        btns = QHBoxLayout()
        self.b_pause = self._btn("pause", tr("Pause"), self._pause)
        self.b_resume = self._btn("resume", tr("Resume"), self._resume)
        self.b_cancel = self._btn("cancel", tr("Cancel"), self._cancel)
        self.b_up = self._btn("prio_up", tr("Move up in queue"), lambda: self._move(-1))
        self.b_down = self._btn("prio_down", tr("Move down in queue"), lambda: self._move(1))
        for b in (self.b_pause, self.b_resume, self.b_cancel, self.b_up, self.b_down):
            btns.addWidget(b)
        btns.addWidget(QLabel(tr("Priority:")))
        btns.addWidget(self.prio)
        btns.addStretch(1)
        b_pause_all = QPushButton(tr("Pause all"))
        b_pause_all.clicked.connect(lambda: [j.pause() for j in self.m.active()])
        b_resume_all = QPushButton(tr("Resume all"))
        b_resume_all.clicked.connect(lambda: [j.resume() for j in self.m.active()])
        b_clear = QPushButton(tr("Clear finished"))
        b_clear.clicked.connect(self._clear)
        b_log = QPushButton(icons.glyph_icon("log"), tr("Error log"))
        b_log.clicked.connect(self.show_log)
        b_bg = QPushButton(tr("Background"))
        b_bg.setToolTip(tr("Hide this window; transfers continue"))
        b_bg.clicked.connect(self.hide)
        for b in (b_pause_all, b_resume_all, b_clear, b_log, b_bg):
            btns.addWidget(b)

        lay = QVBoxLayout(self)
        lay.addWidget(self.table, 1)
        lay.addLayout(form)
        lay.addLayout(btns)

        self.m.job_added.connect(self._on_job)
        self.m.job_updated.connect(self._on_job)
        for j in self.m.jobs:
            self._on_job(j)

    def _btn(self, icon, tip, fn):
        b = QToolButton()
        b.setIcon(icons.glyph_icon(icon))
        b.setToolTip(tip)
        b.clicked.connect(fn)
        return b

    def selected_job(self) -> T.Job | None:
        r = self.table.currentRow()
        if r < 0:
            return None
        it = self.table.item(r, 0)
        jid = it.data(Qt.UserRole) if it else None
        return next((j for j in self.m.jobs if j.id == jid), None)

    def _rebuild(self):
        self.table.setRowCount(0)
        self.rows.clear()
        for j in self.m.jobs:
            self._on_job(j)

    def _on_job(self, job):
        if job is None:
            self._rebuild()
            return
        r = self.rows.get(job.id)
        if r is None:
            r = self.table.rowCount()
            self.table.insertRow(r)
            self.rows[job.id] = r
            for c in range(8):
                self.table.setItem(r, c, QTableWidgetItem())
            bar = QProgressBar()
            bar.setRange(0, 1000)
            bar.setTextVisible(True)
            self.table.setCellWidget(r, 4, bar)
        it = self.table.item(r, 0)
        it.setText(str(job.id))
        it.setData(Qt.UserRole, job.id)
        self.table.item(r, 1).setText(tr(OP_LABELS.get(job.op, job.op)))
        self.table.item(r, 2).setText(job.title)
        st = tr(STATE_LABELS.get(job.state, job.state))
        if job.errors:
            st += f" ({len(job.errors)} ⚠)"
        self.table.item(r, 3).setText(st)
        bar = self.table.cellWidget(r, 4)
        bar.setValue(int(job.percent * 10))
        bar.setFormat(f"{job.percent:.0f} %")
        self.table.item(r, 5).setText(f"{human_size(int(job.speed))}/s" if job.speed > 0 else "")
        self.table.item(r, 6).setText(fmt_eta(job.eta) if job.state == T.RUNNING else "")
        self.table.item(r, 7).setText(tr(PRIO_LABELS.get(job.priority, "")))
        if self.selected_job() is job or (self.table.currentRow() < 0 and job.state == T.RUNNING):
            self._update_details()

    def _update_details(self):
        j = self.selected_job()
        if j is None:
            j = next((x for x in self.m.jobs if x.state == T.RUNNING), None)
        if j is None:
            self.cur_label.setText("—")
            self.file_bar.setValue(0)
            self.totals.setText("")
            return
        self.cur_label.setText(j.current or "—")
        self.file_bar.setValue(int(1000 * j.current_done / j.current_size) if j.current_size else 0)
        self.totals.setText(tr("{fd}/{ft} files — {bd} / {bt}", fd=j.files_done, ft=j.files_total,
                               bd=human_size(j.bytes_done), bt=human_size(j.bytes_total)))
        self.limit.blockSignals(True)
        self.limit.setValue(j.speed_limit // 1024)
        self.limit.blockSignals(False)
        self.prio.setCurrentIndex(self.prio.findData(j.priority))
        self.b_pause.setEnabled(j.state in (T.RUNNING, T.PREPARING))
        self.b_resume.setEnabled(j.state == T.PAUSED)
        self.b_cancel.setEnabled(j.state in (T.QUEUED, T.PREPARING, T.RUNNING, T.PAUSED))

    def _pause(self):
        j = self.selected_job()
        if j:
            j.pause()

    def _resume(self):
        j = self.selected_job()
        if j:
            j.resume()

    def _cancel(self):
        j = self.selected_job()
        if j:
            j.cancel()

    def _move(self, d):
        j = self.selected_job()
        if j:
            self.m.move_in_queue(j, d)

    def _set_prio(self, _):
        j = self.selected_job()
        if j:
            self.m.set_priority(j, self.prio.currentData())

    def _set_limit(self, v):
        j = self.selected_job()
        if j:
            j.speed_limit = v * 1024

    def _set_concurrent(self, v):
        self.m.max_concurrent = v
        self.m._schedule()

    def _clear(self):
        self.m.clear_finished()

    def show_log(self):
        ErrorLogDialog(self.m, self).exec()


class ErrorLogDialog(QDialog):
    def __init__(self, manager, parent=None):
        super().__init__(parent)
        self.m = manager
        self.setWindowTitle(tr("Error log"))
        self.resize(820, 360)
        self.table = QTableWidget(0, 4)
        self.table.setHorizontalHeaderLabels([tr("Time"), tr("#"), tr("Path"), tr("Error")])
        self.table.horizontalHeader().setSectionResizeMode(3, QHeaderView.Stretch)
        self.table.horizontalHeader().resizeSection(2, 300)
        self.table.verticalHeader().hide()
        self.table.setEditTriggers(QAbstractItemView.NoEditTriggers)
        import time
        for rec in self.m.error_log:
            r = self.table.rowCount()
            self.table.insertRow(r)
            for c, v in enumerate((time.strftime("%H:%M:%S", time.localtime(rec.when)), str(rec.job_id), rec.path, rec.message)):
                self.table.setItem(r, c, QTableWidgetItem(v))
        lay = QVBoxLayout(self)
        lay.addWidget(self.table)
        row = QHBoxLayout()
        exp = QPushButton(tr("Export…"))
        exp.clicked.connect(self._export)
        clr = QPushButton(tr("Clear"))
        clr.clicked.connect(self._clear)
        close = QPushButton(tr("Close"))
        close.clicked.connect(self.accept)
        row.addWidget(exp)
        row.addWidget(clr)
        row.addStretch(1)
        row.addWidget(close)
        lay.addLayout(row)

    def _export(self):
        p, _ = QFileDialog.getSaveFileName(self, tr("Export log"), "fuzzycommander-errors.log", "Log (*.log *.txt)")
        if p:
            self.m.export_log(p)

    def _clear(self):
        self.m.error_log.clear()
        self.table.setRowCount(0)
