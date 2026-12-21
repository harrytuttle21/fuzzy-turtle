"""Recherche avancée : critères multiples, résultats en direct, envoi vers un panneau."""
from __future__ import annotations

import threading

from PySide6.QtCore import QDateTime, QObject, Qt, Signal
from PySide6.QtWidgets import (QAbstractItemView, QCheckBox, QComboBox, QDateTimeEdit, QDialog, QFormLayout,
                               QGridLayout, QGroupBox, QHBoxLayout, QHeaderView, QLabel, QLineEdit, QPushButton,
                               QSpinBox, QTableWidget, QTableWidgetItem, QVBoxLayout)

from ..core.search import SearchCriteria, search
from ..i18n import tr
from ..vfs.base import human_size
from .common import fmt_date


class _Bridge(QObject):
    hit = Signal(object)
    dir = Signal(str)
    done = Signal()


class SearchDialog(QDialog):
    def __init__(self, main, provider, root, parent=None):
        super().__init__(parent)
        self.main, self.provider, self.root = main, provider, root
        self.setWindowTitle(tr("Advanced search"))
        self.resize(1000, 680)
        self.hits = []
        self._cancel = False
        self._thread = None
        self.bridge = _Bridge()
        self.bridge.hit.connect(self._add_hit)
        self.bridge.dir.connect(lambda d: self.status.setText(tr("Searching: {d}", d=d)))
        self.bridge.done.connect(self._finished)

        g = QGroupBox(tr("Criteria"))
        grid = QGridLayout(g)
        self.where = QLineEdit(provider.url(root) if not provider.is_local else root)
        self.where.setReadOnly(True)
        self.pattern = QLineEdit("*")
        self.pattern.setToolTip(tr("Wildcards separated by ';' (e.g. *.jpg;report_*.pdf) or a regular expression"))
        self.regex = QCheckBox(tr("Regular expression"))
        self.case = QCheckBox(tr("Case sensitive"))
        self.content = QLineEdit()
        self.content.setPlaceholderText(tr("text contained in the file (optional)"))
        self.content_rx = QCheckBox(tr("Regex"))
        self.min_size = QSpinBox()
        self.min_size.setRange(0, 10_000_000)
        self.min_size.setSuffix(" " + tr("KB"))
        self.min_size.setSpecialValueText(tr("any"))
        self.max_size = QSpinBox()
        self.max_size.setRange(0, 10_000_000)
        self.max_size.setSuffix(" " + tr("KB"))
        self.max_size.setSpecialValueText(tr("any"))
        self.use_after = QCheckBox(tr("Modified after"))
        self.after = QDateTimeEdit(QDateTime.currentDateTime().addDays(-7))
        self.after.setCalendarPopup(True)
        self.use_before = QCheckBox(tr("Modified before"))
        self.before = QDateTimeEdit(QDateTime.currentDateTime())
        self.before.setCalendarPopup(True)
        self.dirs = QCheckBox(tr("Include folders"))
        self.dirs.setChecked(True)
        self.hidden = QCheckBox(tr("Include hidden files"))
        self.archives = QCheckBox(tr("Search inside archives (.zip, .7z, .tar…)"))
        self.depth = QSpinBox()
        self.depth.setRange(0, 999)
        self.depth.setValue(64)

        r = 0
        grid.addWidget(QLabel(tr("Search in:")), r, 0)
        grid.addWidget(self.where, r, 1, 1, 4)
        r += 1
        grid.addWidget(QLabel(tr("File name:")), r, 0)
        grid.addWidget(self.pattern, r, 1, 1, 2)
        grid.addWidget(self.regex, r, 3)
        grid.addWidget(self.case, r, 4)
        r += 1
        grid.addWidget(QLabel(tr("Containing text:")), r, 0)
        grid.addWidget(self.content, r, 1, 1, 2)
        grid.addWidget(self.content_rx, r, 3)
        r += 1
        grid.addWidget(QLabel(tr("Size between:")), r, 0)
        grid.addWidget(self.min_size, r, 1)
        grid.addWidget(QLabel(tr("and")), r, 2, Qt.AlignCenter)
        grid.addWidget(self.max_size, r, 3)
        r += 1
        grid.addWidget(self.use_after, r, 0)
        grid.addWidget(self.after, r, 1)
        grid.addWidget(self.use_before, r, 2)
        grid.addWidget(self.before, r, 3)
        r += 1
        grid.addWidget(self.dirs, r, 0)
        grid.addWidget(self.hidden, r, 1)
        grid.addWidget(self.archives, r, 2, 1, 2)
        dl = QHBoxLayout()
        dl.addWidget(QLabel(tr("Max depth:")))
        dl.addWidget(self.depth)
        grid.addLayout(dl, r, 4)

        self.table = QTableWidget(0, 5)
        self.table.setHorizontalHeaderLabels([tr("Name"), tr("Folder"), tr("Size"), tr("Modified"), tr("Match")])
        h = self.table.horizontalHeader()
        h.setSectionResizeMode(1, QHeaderView.Stretch)
        h.resizeSection(0, 220)
        h.resizeSection(4, 220)
        self.table.verticalHeader().hide()
        self.table.setSelectionBehavior(QAbstractItemView.SelectRows)
        self.table.setEditTriggers(QAbstractItemView.NoEditTriggers)
        self.table.setSortingEnabled(True)
        self.table.doubleClicked.connect(lambda *_: self._goto())

        from .common import ElidedLabel
        self.status = ElidedLabel()
        self.start_btn = QPushButton(tr("Search"))
        self.start_btn.setDefault(True)
        self.start_btn.clicked.connect(self.start)
        self.stop_btn = QPushButton(tr("Stop"))
        self.stop_btn.clicked.connect(self.stop)
        self.stop_btn.setEnabled(False)
        goto = QPushButton(tr("Go to file"))
        goto.clicked.connect(self._goto)
        view = QPushButton(tr("View (F3)"))
        view.clicked.connect(self._view)
        feed = QPushButton(tr("Show results in panel"))
        feed.clicked.connect(self._feed)
        close = QPushButton(tr("Close"))
        close.clicked.connect(self.close)
        row = QHBoxLayout()
        for b in (self.start_btn, self.stop_btn):
            row.addWidget(b)
        row.addStretch(1)
        for b in (goto, view, feed, close):
            row.addWidget(b)

        lay = QVBoxLayout(self)
        lay.addWidget(g)
        lay.addLayout(row)
        lay.addWidget(self.table, 1)
        lay.addWidget(self.status)

    def criteria(self) -> SearchCriteria:
        return SearchCriteria(
            pattern=self.pattern.text() or "*", regex=self.regex.isChecked(), case_sensitive=self.case.isChecked(),
            content=self.content.text(), content_regex=self.content_rx.isChecked(),
            min_size=self.min_size.value() * 1024 if self.min_size.value() else None,
            max_size=self.max_size.value() * 1024 if self.max_size.value() else None,
            after=self.after.dateTime().toSecsSinceEpoch() if self.use_after.isChecked() else None,
            before=self.before.dateTime().toSecsSinceEpoch() if self.use_before.isChecked() else None,
            include_dirs=self.dirs.isChecked(), include_hidden=self.hidden.isChecked(),
            in_archives=self.archives.isChecked(), max_depth=self.depth.value())

    def start(self):
        try:
            c = self.criteria()
            import re
            if c.regex:
                re.compile(c.pattern)
            if c.content and c.content_regex:
                re.compile(c.content)
        except Exception as e:
            self.status.setText(tr("Invalid expression: {e}", e=e))
            return
        self.stop()
        self.hits.clear()
        self.table.setSortingEnabled(False)
        self.table.setRowCount(0)
        self._cancel = False
        self.start_btn.setEnabled(False)
        self.stop_btn.setEnabled(True)
        p, root, b = self.provider, self.root, self.bridge
        if not p.is_local and p.scheme not in ("arc",):
            try:
                p = p.clone()
            except Exception:
                pass
        import time
        last = [0.0]

        def on_dir(d):
            now = time.monotonic()
            if now - last[0] > 0.15:
                last[0] = now
                b.dir.emit(d)

        def work():
            try:
                search(p, root, c, b.hit.emit, lambda: self._cancel, on_dir)
            finally:
                b.done.emit()
        self._thread = threading.Thread(target=work, daemon=True)
        self._thread.start()

    def stop(self):
        self._cancel = True

    def _add_hit(self, h):
        self.hits.append(h)
        r = self.table.rowCount()
        self.table.insertRow(r)
        it = QTableWidgetItem(h.entry.name + ("/" if h.entry.is_dir else ""))
        it.setData(Qt.UserRole, len(self.hits) - 1)
        self.table.setItem(r, 0, it)
        self.table.setItem(r, 1, QTableWidgetItem(h.location if h.provider.scheme != "arc"
                                                  else f"{h.provider.display_name()}::{h.location}"))
        sz = QTableWidgetItem(human_size(h.entry.size) if not h.entry.is_dir else "")
        sz.setData(Qt.UserRole + 1, h.entry.size)
        self.table.setItem(r, 2, sz)
        self.table.setItem(r, 3, QTableWidgetItem(fmt_date(h.entry.mtime)))
        self.table.setItem(r, 4, QTableWidgetItem(h.line))

    def _finished(self):
        self.start_btn.setEnabled(True)
        self.stop_btn.setEnabled(False)
        self.table.setSortingEnabled(True)
        self.status.setText(tr("{n} result(s)", n=len(self.hits)) + (f" — {tr('stopped')}" if self._cancel else ""))

    def _current_hit(self):
        r = self.table.currentRow()
        if r < 0:
            return None
        return self.hits[self.table.item(r, 0).data(Qt.UserRole)]

    def _goto(self):
        h = self._current_hit()
        if h:
            p = h.provider if h.provider.scheme == "arc" else self.provider
            if p.scheme == "arc":
                from ..vfs import registry
                registry.register(p)
            self.main.active_panel().tab().navigate(p, h.location, select_name=h.entry.name)
            self.main.activateWindow()

    def _view(self):
        h = self._current_hit()
        if h and not h.entry.is_dir:
            self.main.view_file(h.provider, h.entry.path, h.entry.name)

    def _feed(self):
        if not self.hits:
            return
        from ..vfs.results import ResultsProvider
        from ..vfs import registry
        rp = registry.register(ResultsProvider(list(self.hits)))
        self.main.active_panel().tab().navigate(rp, "/")
        self.main.activateWindow()

    def closeEvent(self, e):
        self.stop()
        super().closeEvent(e)
