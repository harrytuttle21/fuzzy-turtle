"""Panneau de fichiers : onglets, barre de chemin, vues liste/icônes, recherche rapide, glisser-déposer."""
from __future__ import annotations

import json
import os
import sys

from PySide6.QtCore import (QEvent, QFileSystemWatcher, QItemSelectionModel, QSize, QStorageInfo, Qt,
                            QTimer, Signal)
from PySide6.QtGui import QAction, QColor, QKeyEvent, QKeySequence, QPalette, QPen
from PySide6.QtWidgets import (QAbstractItemView, QApplication, QComboBox, QFrame, QHBoxLayout, QHeaderView,
                               QLabel, QLineEdit, QListView, QMenu, QStackedWidget, QStyledItemDelegate, QTableView, QTabWidget,
                               QToolButton, QVBoxLayout, QWidget)

from ..i18n import tr
from ..settings import settings
from ..vfs import registry
from ..vfs.base import FileEntry, VfsError, human_size
from ..vfs.local import LOCAL
from . import icons
from .common import run_bg
from .file_model import COL_DATE, COL_EXT, COL_NAME, COL_SIZE, MIME_INTERNAL, FileListModel

VIEW_DETAILS, VIEW_SMALL, VIEW_MEDIUM = "details", "small", "medium"

NAV_KEYS = {Qt.Key_Up, Qt.Key_Down, Qt.Key_Left, Qt.Key_Right, Qt.Key_PageUp, Qt.Key_PageDown,
            Qt.Key_Home, Qt.Key_End}


class _CursorMixin:
    """Comme dans les gestionnaires « orthodoxes » : les flèches déplacent le curseur sans toucher
    à la sélection (Espace/Inser/clic pour sélectionner ; Maj+flèches pour étendre)."""

    def selectionCommand(self, index, event=None):
        if isinstance(event, QKeyEvent) and event.key() in NAV_KEYS and not (event.modifiers() & Qt.ShiftModifier):
            return QItemSelectionModel.NoUpdate
        return super().selectionCommand(index, event)

    def currentChanged(self, current, previous):
        super().currentChanged(current, previous)
        self.viewport().update()


class FileTable(_CursorMixin, QTableView):
    pass


class FileList(_CursorMixin, QListView):
    pass


class CursorDelegate(QStyledItemDelegate):
    """Dessine un cadre visible autour de la ligne du curseur."""

    def __init__(self, view):
        super().__init__(view)
        self.view = view

    def paint(self, painter, option, index):
        super().paint(painter, option, index)
        cur = self.view.currentIndex()
        if not cur.isValid() or cur.row() != index.row():
            return
        focus = self.view.hasFocus()
        col = QColor("#2E9E6A") if focus else QColor(128, 128, 128, 160)
        painter.save()
        pen = QPen(col, 1.6 if focus else 1)
        painter.setPen(pen)
        r = option.rect.adjusted(0, 0, -1, -1)
        if isinstance(self.view, QTableView):
            last = self.view.model().columnCount() - 1
            painter.drawLine(r.topLeft(), r.topRight())
            painter.drawLine(r.bottomLeft(), r.bottomRight())
            if index.column() == 0:
                painter.drawLine(r.topLeft(), r.bottomLeft())
            if index.column() == last:
                painter.drawLine(r.topRight(), r.bottomRight())
        else:
            painter.drawRoundedRect(r.adjusted(1, 1, -1, -1), 4, 4)
        painter.restore()


class PanelTab(QWidget):
    location_changed = Signal()
    selection_changed = Signal()
    open_entry = Signal(object)
    focus_in = Signal()
    switch_panel = Signal()
    drop_request = Signal(dict, str, bool)      # payload, dossier cible, déplacer ?
    context_menu = Signal(object)               # position globale
    error = Signal(str)
    request_new_tab = Signal(object, str)       # provider, path (onglet épinglé)

    def __init__(self, panel_id: str, parent=None):
        super().__init__(parent)
        self.panel_id = panel_id
        self.provider = LOCAL
        self.path = LOCAL.home()
        self.history: list[tuple] = []
        self.hist_idx = -1
        self.view_mode = VIEW_DETAILS
        self.pinned = False
        self.loading = False
        self._gen = 0
        self._pending_select = None

        s = settings()
        self.model = FileListModel(panel_id, self)
        self.model.show_hidden = s["show_hidden"]
        self.model.dirs_first = s["dirs_first"]

        self.table = FileTable()
        self.table.setModel(self.model)
        self.table.setSelectionBehavior(QAbstractItemView.SelectRows)
        self.table.setSelectionMode(QAbstractItemView.ExtendedSelection)
        self.table.setShowGrid(False)
        self.table.setAlternatingRowColors(True)
        self.table.setWordWrap(False)
        self.table.setTabKeyNavigation(False)
        self.table.setSortingEnabled(True)
        self.table.sortByColumn(COL_NAME, Qt.AscendingOrder)
        self.table.verticalHeader().hide()
        self.table.verticalHeader().setDefaultSectionSize(22)
        self.table.setIconSize(QSize(16, 16))
        self.table.setEditTriggers(QAbstractItemView.NoEditTriggers)
        self.table.setVerticalScrollMode(QAbstractItemView.ScrollPerPixel)
        hh = self.table.horizontalHeader()
        hh.setSectionResizeMode(COL_NAME, QHeaderView.Stretch)
        for c, w in ((COL_EXT, 60), (COL_SIZE, 90), (COL_DATE, 130), (4, 90)):
            hh.setSectionResizeMode(c, QHeaderView.Interactive)
            hh.resizeSection(c, w)
        hh.setHighlightSections(False)
        hh.setSortIndicatorShown(True)

        self.list = FileList()
        self.list.setModel(self.model)
        self.list.setSelectionModel(self.table.selectionModel())
        self.list.setSelectionMode(QAbstractItemView.ExtendedSelection)
        self.list.setViewMode(QListView.IconMode)
        self.list.setResizeMode(QListView.Adjust)
        self.list.setMovement(QListView.Static)
        self.list.setWordWrap(True)
        self.list.setUniformItemSizes(True)
        self.list.setLayoutMode(QListView.Batched)
        self.list.setBatchSize(400)
        self.list.setEditTriggers(QAbstractItemView.NoEditTriggers)
        self.list.setTabKeyNavigation(False)

        for v in (self.table, self.list):
            v.setDragEnabled(True)
            v.setAcceptDrops(True)
            v.setDropIndicatorShown(True)
            v.setDragDropMode(QAbstractItemView.DragDrop)
            v.setDefaultDropAction(Qt.CopyAction)
            v.setContextMenuPolicy(Qt.CustomContextMenu)
            v.customContextMenuRequested.connect(self._on_context)
            v.doubleClicked.connect(self._on_activate)
            v.installEventFilter(self)
            v.viewport().installEventFilter(self)
            v.setItemDelegate(CursorDelegate(v))

        self.table.selectionModel().selectionChanged.connect(lambda *_: self.selection_changed.emit())
        self.table.selectionModel().currentChanged.connect(lambda *_: self.selection_changed.emit())

        self.stack = QStackedWidget()
        self.stack.addWidget(self.table)
        self.stack.addWidget(self.list)

        # barre de recherche rapide / filtre rapide
        self.quick = QLineEdit()
        self.quick.setClearButtonEnabled(True)
        self.quick.hide()
        self.quick_mode = "search"
        self.quick.textChanged.connect(self._on_quick_text)
        self.quick.installEventFilter(self)
        self.quick_label = QLabel()
        self.quick_label.hide()
        qrow = QHBoxLayout()
        qrow.setContentsMargins(4, 2, 4, 2)
        qrow.addWidget(self.quick_label)
        qrow.addWidget(self.quick, 1)

        lay = QVBoxLayout(self)
        lay.setContentsMargins(0, 0, 0, 0)
        lay.setSpacing(0)
        lay.addWidget(self.stack, 1)
        lay.addLayout(qrow)

        self.watcher = QFileSystemWatcher(self)
        self.watcher.directoryChanged.connect(self._on_dir_changed)
        self._reload_timer = QTimer(self)
        self._reload_timer.setSingleShot(True)
        self._reload_timer.setInterval(350)
        self._reload_timer.timeout.connect(lambda: self.reload(keep_selection=True))

    # ------------------------------------------------------------------ vue
    def current_view(self) -> QAbstractItemView:
        return self.table if self.view_mode == VIEW_DETAILS else self.list

    def set_view_mode(self, mode: str):
        self.view_mode = mode
        if mode == VIEW_DETAILS:
            self.stack.setCurrentWidget(self.table)
        else:
            sz = 32 if mode == VIEW_SMALL else 64
            self.list.setIconSize(QSize(sz, sz))
            self.list.setGridSize(QSize(sz + 70, sz + 40))
            self.stack.setCurrentWidget(self.list)
        self.current_view().setFocus()

    def focus_view(self):
        self.current_view().setFocus()

    # ------------------------------------------------------------------ navigation
    def title(self) -> str:
        name = self.provider.basename(self.path) if not self.provider.is_root(self.path) else self.path
        if not self.provider.is_local:
            name = f"{self.provider.display_name()}: {name or '/'}"
        return ("📌 " if self.pinned else "") + (name or "/")

    def location_url(self) -> str:
        return self.provider.url(self.path)

    def navigate(self, provider, path: str, select_name: str | None = None, add_history=True, force=False):
        if self.pinned and not force and (provider is not self.provider or path != self.path):
            self.request_new_tab.emit(provider, path)
            return
        self._gen += 1
        gen = self._gen
        self.loading = True
        prev = (self.provider, self.path)

        def work():
            return provider.list_dir(path)

        def done(entries, err):
            if gen != self._gen:
                return
            self.loading = False
            if err is not None:
                self.error.emit(f"{path}\n\n{err}")
                if not self.model.provider:  # premier chargement : repli sur le dossier personnel
                    if provider is not LOCAL or path != LOCAL.home():
                        self.navigate(LOCAL, LOCAL.home(), force=True)
                return
            old_path = self.path
            self.provider, self.path = provider, path
            if add_history and (not self.history or self.history[self.hist_idx][1:] != (provider, path)):
                self.history = self.history[: self.hist_idx + 1]
                self.history.append((provider.url(path), provider, path))
                self.hist_idx = len(self.history) - 1
            has_parent = not provider.is_root(path) or provider.scheme == "arc"
            self.model.set_entries(provider, path, entries, has_parent)
            self._update_watch()
            sel = select_name if select_name is not None else self._pending_select
            self._pending_select = None
            # en remontant, se placer sur le dossier d'où l'on vient
            if sel is None and old_path and provider.parent(old_path) == path:
                sel = provider.basename(old_path)
            self._select_after_load(sel)
            self.location_changed.emit()
            self.selection_changed.emit()

        run_bg(work, done)

    def _select_after_load(self, name=None, names=None):
        v = self.current_view()
        sm = self.table.selectionModel()
        sm.clearSelection()
        row = self.model.row_of(name) if name else -1
        if names:
            for n in names:
                r = self.model.row_of(n)
                if r >= 0:
                    sm.select(self.model.index(r, 0), QItemSelectionModel.Select | QItemSelectionModel.Rows)
        if row < 0:
            row = 0
        if self.model.rowCount():
            idx = self.model.index(row, 0)
            sm.setCurrentIndex(idx, QItemSelectionModel.NoUpdate)
            v.scrollTo(idx)

    def reload(self, keep_selection=True):
        cur = self.current_entry()
        sel_names = [e.name for e in self.selected_entries(fallback=False)] if keep_selection else []
        gen = self._gen = self._gen + 1
        provider, path = self.provider, self.path

        def done(entries, err):
            if gen != self._gen:
                return
            if err is not None:
                # le dossier a disparu : remonter
                par = provider.parent(path)
                if par != path:
                    self.navigate(provider, par, add_history=False, force=True)
                return
            has_parent = not provider.is_root(path) or provider.scheme == "arc"
            self.model.set_entries(provider, path, entries, has_parent)
            self._select_after_load(cur.name if cur else None, sel_names)
            self.selection_changed.emit()

        run_bg(lambda: provider.list_dir(path), done)

    def _update_watch(self):
        if self.watcher.directories():
            self.watcher.removePaths(self.watcher.directories())
        if self.provider.is_local and settings()["auto_refresh"] and os.path.isdir(self.path):
            self.watcher.addPath(self.path)

    def _on_dir_changed(self, _):
        self._reload_timer.start()

    def go_up(self):
        if self.provider.scheme == "arc" and self.provider.is_root(self.path):
            # sortir de l'archive
            arc = self.provider.archive_path
            self.navigate(LOCAL, os.path.dirname(arc), select_name=os.path.basename(arc))
            return
        if not self.provider.is_root(self.path):
            self.navigate(self.provider, self.provider.parent(self.path))

    def go_back(self):
        if self.hist_idx > 0:
            self.hist_idx -= 1
            _, p, path = self.history[self.hist_idx]
            self.navigate(p, path, add_history=False)

    def go_forward(self):
        if self.hist_idx < len(self.history) - 1:
            self.hist_idx += 1
            _, p, path = self.history[self.hist_idx]
            self.navigate(p, path, add_history=False)

    # ------------------------------------------------------------------ sélection
    def current_entry(self) -> FileEntry | None:
        idx = self.current_view().currentIndex()
        if not idx.isValid():
            return None
        return self.model.entry(idx.row())

    def selected_entries(self, fallback=True) -> list[FileEntry]:
        rows = sorted({i.row() for i in self.table.selectionModel().selectedRows()})
        ents = [self.model.entry(r) for r in rows if not self.model.is_parent_row(r)]
        if not ents and fallback:
            cur = self.current_entry()
            if cur and cur is not self.model.parent_entry:
                ents = [cur]
        return ents

    def select_rows(self, predicate, mode=QItemSelectionModel.Select):
        sm = self.table.selectionModel()
        for r, e in enumerate(self.model.entries):
            if self.model.is_parent_row(r):
                continue
            if predicate(e):
                sm.select(self.model.index(r, 0), mode | QItemSelectionModel.Rows)

    def select_all(self):
        self.select_rows(lambda e: True)

    def deselect_all(self):
        self.table.selectionModel().clearSelection()

    def invert_selection(self):
        self.select_rows(lambda e: True, QItemSelectionModel.Toggle)

    def select_pattern(self, pattern: str, select=True, include_dirs=False):
        import fnmatch
        pats = [p.strip().lower() for p in pattern.split(";") if p.strip()]
        mode = QItemSelectionModel.Select if select else QItemSelectionModel.Deselect
        self.select_rows(lambda e: (include_dirs or not e.is_dir) and any(fnmatch.fnmatch(e.name.lower(), p) for p in pats), mode)

    def toggle_current(self, move_down=True):
        v = self.current_view()
        idx = v.currentIndex()
        if not idx.isValid():
            return
        e = self.model.entry(idx.row())
        if e is not self.model.parent_entry:
            self.table.selectionModel().select(idx, QItemSelectionModel.Toggle | QItemSelectionModel.Rows)
            if e.is_dir and settings()["space_calc_dir_size"] and \
                    self.table.selectionModel().isRowSelected(idx.row(), idx.parent()):
                self.calc_dir_size(e)
        if move_down and idx.row() + 1 < self.model.rowCount():
            nxt = self.model.index(idx.row() + 1, 0)
            self.table.selectionModel().setCurrentIndex(nxt, QItemSelectionModel.NoUpdate)
            v.scrollTo(nxt)
        self.selection_changed.emit()

    def calc_dir_size(self, e: FileEntry):
        p = self.provider
        run_bg(lambda: p.tree_size(e.path)[0],
               lambda r, err: (self.model.set_dir_size(e.path, r), self.selection_changed.emit()) if err is None else None)

    def calc_all_sizes(self):
        for e in self.selected_entries() or [x for x in self.model.entries if x.is_dir]:
            if e.is_dir and e is not self.model.parent_entry:
                self.calc_dir_size(e)

    def set_current_name(self, name):
        r = self.model.row_of(name)
        if r >= 0:
            idx = self.model.index(r, 0)
            self.table.selectionModel().setCurrentIndex(idx, QItemSelectionModel.NoUpdate)
            self.current_view().scrollTo(idx)

    # ------------------------------------------------------------------ recherche / filtre rapide
    def start_quick(self, mode: str, text: str = ""):
        self.quick_mode = mode
        self.quick_label.setText(tr("Quick filter:") if mode == "filter" else tr("Quick search:"))
        self.quick_label.show()
        self.quick.show()
        self.quick.setText(text)
        self.quick.setFocus()
        self.quick.setCursorPosition(len(text))

    def stop_quick(self):
        had_filter = self.quick_mode == "filter" and self.model.filter_text
        self.quick.blockSignals(True)
        self.quick.clear()
        self.quick.blockSignals(False)
        self.quick.hide()
        self.quick_label.hide()
        if had_filter:
            cur = self.current_entry()
            self.model.set_filter("")
            if cur:
                self.set_current_name(cur.name)
        self.focus_view()

    def _on_quick_text(self, text):
        if self.quick_mode == "filter":
            self.model.set_filter(text)
            if self.model.rowCount():
                start = 1 if self.model.parent_entry and self.model.rowCount() > 1 else 0
                idx = self.model.index(start, 0)
                self.table.selectionModel().setCurrentIndex(idx, QItemSelectionModel.NoUpdate)
        else:
            self._quick_jump(text, 0, 1)

    def _quick_jump(self, text, start_offset, step):
        if not text:
            return
        t = text.lower()
        n = self.model.rowCount()
        cur = self.current_view().currentIndex().row()
        start = max(0, cur) + start_offset
        order = [(start + i * step) % n for i in range(n)] if n else []
        for pred in (lambda nm: nm.startswith(t), lambda nm: t in nm):
            for r in order:
                e = self.model.entry(r)
                if e and not self.model.is_parent_row(r) and pred(e.name.lower()):
                    idx = self.model.index(r, 0)
                    self.table.selectionModel().setCurrentIndex(idx, QItemSelectionModel.NoUpdate)
                    self.current_view().scrollTo(idx)
                    return

    # ------------------------------------------------------------------ événements
    def _on_activate(self, idx):
        e = self.model.entry(idx.row())
        if e is not None:
            self.open_entry.emit(e)

    def _on_context(self, pos):
        v = self.current_view()
        if settings()["right_click_selects"]:
            return
        self.context_menu.emit(v.viewport().mapToGlobal(pos))

    def eventFilter(self, obj, ev):
        if not hasattr(self, "watcher"):   # pas encore construit
            return False
        t = ev.type()
        views = (self.table, self.list)
        if t in (QEvent.FocusIn, QEvent.FocusOut) and obj in views:
            obj.viewport().update()
            if t == QEvent.FocusIn:
                self.focus_in.emit()
        if obj is self.quick and t == QEvent.KeyPress:
            k = ev.key()
            if k == Qt.Key_Escape:
                self.stop_quick()
                return True
            if k in (Qt.Key_Return, Qt.Key_Enter):
                e = self.current_entry()
                if self.quick_mode == "search":
                    self.stop_quick()
                else:
                    self.focus_view()
                if e:
                    self.open_entry.emit(e)
                return True
            if k in (Qt.Key_Down, Qt.Key_Up):
                if self.quick_mode == "search":
                    self._quick_jump(self.quick.text(), 1 if k == Qt.Key_Down else -1, 1 if k == Qt.Key_Down else -1)
                else:
                    self.focus_view()
                    QApplication.sendEvent(self.current_view(), ev)
                return True
            if k == Qt.Key_Tab:
                self.stop_quick()
                self.switch_panel.emit()
                return True
        if obj in views and t == QEvent.KeyPress:
            return self._view_key(ev)
        if obj in (self.table.viewport(), self.list.viewport()):
            if t == QEvent.MouseButtonPress and ev.button() == Qt.RightButton and settings()["right_click_selects"]:
                v = self.current_view()
                idx = v.indexAt(ev.position().toPoint())
                if idx.isValid() and not self.model.is_parent_row(idx.row()):
                    self.table.selectionModel().select(idx, QItemSelectionModel.Toggle | QItemSelectionModel.Rows)
                    self.table.selectionModel().setCurrentIndex(idx, QItemSelectionModel.NoUpdate)
                return True
            if t in (QEvent.DragEnter, QEvent.DragMove):
                return self._drag_move(obj, ev)
            if t == QEvent.Drop:
                return self._drop(obj, ev)
        return super().eventFilter(obj, ev)

    def _view_key(self, ev) -> bool:
        k = ev.key()
        mods = ev.modifiers()
        ctrl = bool(mods & (Qt.ControlModifier | Qt.MetaModifier))
        if k == Qt.Key_Tab and not ctrl:
            self.switch_panel.emit()
            return True
        if k in (Qt.Key_Return, Qt.Key_Enter) and not ctrl and not (mods & Qt.AltModifier):
            e = self.current_entry()
            if e:
                self.open_entry.emit(e)
            return True
        if k == Qt.Key_Backspace and not ctrl:
            self.go_up()
            return True
        if k == Qt.Key_Space and not ctrl:
            self.toggle_current(settings()["space_moves_down"])
            return True
        if k == Qt.Key_Insert:
            self.toggle_current(True)
            return True
        if k == Qt.Key_Escape and self.model.filter_text:
            self.stop_quick()
            return True
        if k == Qt.Key_Asterisk and (mods & Qt.KeypadModifier):
            self.invert_selection()
            return True
        text = ev.text()
        if text and text.isprintable() and not ctrl and not (mods & Qt.AltModifier) and text not in ("+", "-", "*") \
                and k not in (Qt.Key_Space,):
            self.start_quick("search", text)
            return True
        return False

    def _target_dir_at(self, viewport, pos) -> str:
        v = self.table if viewport is self.table.viewport() else self.list
        idx = v.indexAt(pos)
        if idx.isValid():
            e = self.model.entry(idx.row())
            if e and e.is_dir:
                return e.path
        return self.path

    def _drag_move(self, viewport, ev):
        md = ev.mimeData()
        if not (md.hasFormat(MIME_INTERNAL) or md.hasUrls()) or not self.provider.writable:
            ev.ignore()
            return True
        target = self._target_dir_at(viewport, ev.position().toPoint())
        if md.hasFormat(MIME_INTERNAL):
            payload = json.loads(bytes(md.data(MIME_INTERNAL)).decode())
            if payload.get("provider") == self.provider.key() and (
                    target in payload["paths"] or all(self.provider.parent(p) == target for p in payload["paths"])):
                ev.ignore()
                return True
        move = bool(ev.modifiers() & (Qt.ShiftModifier | (Qt.ControlModifier if sys.platform == "darwin" else Qt.NoModifier)))
        ev.setDropAction(Qt.MoveAction if move else Qt.CopyAction)
        ev.accept()
        return True

    def _drop(self, viewport, ev):
        md = ev.mimeData()
        target = self._target_dir_at(viewport, ev.position().toPoint())
        move = bool(ev.modifiers() & (Qt.ShiftModifier | (Qt.ControlModifier if sys.platform == "darwin" else Qt.NoModifier)))
        if md.hasFormat(MIME_INTERNAL):
            payload = json.loads(bytes(md.data(MIME_INTERNAL)).decode())
        elif md.hasUrls():
            payload = {"panel": "", "provider": "file",
                       "paths": [u.toLocalFile() for u in md.urls() if u.isLocalFile()]}
        else:
            return False
        if not payload.get("paths"):
            return True
        ev.setDropAction(Qt.MoveAction if move else Qt.CopyAction)
        ev.accept()
        self.drop_request.emit(payload, target, move)
        return True

    # ------------------------------------------------------------------ session
    def state(self) -> dict:
        return {"url": self.location_url(), "view": self.view_mode, "pinned": self.pinned,
                "sort": [self.model.sort_col, int(self.model.sort_order.value if hasattr(self.model.sort_order, 'value') else self.model.sort_order)]}


class FilePanel(QFrame):
    """Un côté (gauche/droite) : sélecteur de disque, barre de chemin, onglets, barre d'état."""
    activated = Signal(object)
    status_changed = Signal()

    def __init__(self, side: str, main, parent=None):
        super().__init__(parent)
        self.side = side
        self.main = main
        self.setObjectName(f"panel_{side}")
        self.setFrameShape(QFrame.StyledPanel)
        self._active = False

        # rangée supérieure : disques + favoris + connexions
        self.drive_combo = QComboBox()
        self.drive_combo.setSizeAdjustPolicy(QComboBox.AdjustToContents)
        self.drive_combo.setToolTip(tr("Drives and network volumes"))
        self.drive_combo.activated.connect(self._on_drive)
        self.fav_btn = QToolButton()
        self.fav_btn.setIcon(icons.glyph_icon("favorites"))
        self.fav_btn.setToolTip(tr("Favorites"))
        self.fav_btn.setPopupMode(QToolButton.InstantPopup)
        self.fav_btn.setMenu(QMenu(self.fav_btn))
        self.fav_btn.menu().aboutToShow.connect(lambda: self.main.fill_favorites_menu(self.fav_btn.menu(), self))
        self.site_btn = QToolButton()
        self.site_btn.setIcon(icons.glyph_icon("sites"))
        self.site_btn.setToolTip(tr("Connections (SFTP / FTP / WebDAV)"))
        self.site_btn.setPopupMode(QToolButton.InstantPopup)
        self.site_btn.setMenu(QMenu(self.site_btn))
        self.site_btn.menu().aboutToShow.connect(lambda: self.main.fill_sites_menu(self.site_btn.menu(), self))
        self.disc_btn = QToolButton()
        self.disc_btn.setIcon(icons.glyph_icon("disconnect"))
        self.disc_btn.setToolTip(tr("Disconnect"))
        self.disc_btn.clicked.connect(lambda: self.main.disconnect_panel(self))
        self.home_btn = QToolButton()
        self.home_btn.setIcon(icons.glyph_icon("home"))
        self.home_btn.setToolTip(tr("Home folder"))
        self.home_btn.clicked.connect(lambda: self.tab().navigate(LOCAL, LOCAL.home()))
        self.free_label = QLabel()
        self.free_label.setStyleSheet("color: gray;")

        top = QHBoxLayout()
        top.setContentsMargins(4, 4, 4, 2)
        top.addWidget(self.drive_combo)
        top.addWidget(self.home_btn)
        top.addWidget(self.fav_btn)
        top.addWidget(self.site_btn)
        top.addWidget(self.disc_btn)
        top.addStretch(1)
        top.addWidget(self.free_label)

        # barre de chemin
        self.back_btn = self._tb("back", tr("Back"), lambda: self.tab().go_back())
        self.fwd_btn = self._tb("forward", tr("Forward"), lambda: self.tab().go_forward())
        self.up_btn = self._tb("up", tr("Parent folder"), lambda: self.tab().go_up())
        self.path_edit = QLineEdit()
        self.path_edit.setPlaceholderText(tr("Path or URL (sftp://, ftp://…)"))
        self.path_edit.returnPressed.connect(self._on_path_entered)
        self.refresh_btn = self._tb("refresh", tr("Refresh"), lambda: self.tab().reload())
        prow = QHBoxLayout()
        prow.setContentsMargins(4, 0, 4, 2)
        prow.setSpacing(2)
        for w in (self.back_btn, self.fwd_btn, self.up_btn):
            prow.addWidget(w)
        prow.addWidget(self.path_edit, 1)
        prow.addWidget(self.refresh_btn)

        self.tabs = QTabWidget()
        self.tabs.setDocumentMode(True)
        self.tabs.setMovable(True)
        self.tabs.setTabsClosable(True)
        self.tabs.setUsesScrollButtons(True)
        self.tabs.tabCloseRequested.connect(self.close_tab)
        self.tabs.currentChanged.connect(self._on_tab_changed)
        self.tabs.tabBar().setContextMenuPolicy(Qt.CustomContextMenu)
        self.tabs.tabBar().customContextMenuRequested.connect(self._tab_menu)
        self.tabs.tabBar().installEventFilter(self)
        newtab = QToolButton()
        newtab.setIcon(icons.glyph_icon("new_tab"))
        newtab.setToolTip(tr("New tab"))
        newtab.setAutoRaise(True)
        newtab.clicked.connect(lambda: self.duplicate_tab())
        self.tabs.setCornerWidget(newtab, Qt.TopRightCorner)

        from .common import ElidedLabel
        self.status = ElidedLabel(mode=Qt.ElideRight)
        self.status.setContentsMargins(6, 2, 6, 2)

        lay = QVBoxLayout(self)
        lay.setContentsMargins(2, 2, 2, 2)
        lay.setSpacing(0)
        lay.addLayout(top)
        lay.addLayout(prow)
        lay.addWidget(self.tabs, 1)
        lay.addWidget(self.status)

        self._vol_sig = None
        self.refresh_drives()
        self._vol_timer = QTimer(self)
        self._vol_timer.timeout.connect(self.refresh_drives)
        self._vol_timer.start(3000)
        self.set_active(False)

    def _tb(self, icon, tip, fn):
        b = QToolButton()
        b.setIcon(icons.glyph_icon(icon))
        b.setToolTip(tip)
        b.setAutoRaise(True)
        b.clicked.connect(fn)
        return b

    # ------------------------------------------------------------------ onglets
    def tab(self) -> PanelTab:
        return self.tabs.currentWidget()

    def tab_list(self) -> list[PanelTab]:
        return [self.tabs.widget(i) for i in range(self.tabs.count())]

    def add_tab(self, provider=None, path=None, view=VIEW_DETAILS, pinned=False, activate=True, sort=None) -> PanelTab:
        t = PanelTab(self.side, self)
        t.pinned = pinned
        t.location_changed.connect(lambda t=t: self._on_location(t))
        t.selection_changed.connect(lambda t=t: self._on_selection(t))
        t.focus_in.connect(lambda: self.activated.emit(self))
        t.switch_panel.connect(lambda: self.main.switch_panel())
        t.open_entry.connect(lambda e, t=t: self.main.open_entry(self, t, e))
        t.drop_request.connect(lambda payload, target, move: self.main.handle_drop(self, payload, target, move))
        t.context_menu.connect(lambda pos: self.main.show_context_menu(self, pos))
        t.error.connect(lambda msg: self.main.show_error(msg))
        t.request_new_tab.connect(lambda p, path: self.add_tab(p, path))
        if sort:
            try:
                t.model.sort_col = int(sort[0])
                t.model.sort_order = Qt.SortOrder(int(sort[1]))
                t.table.horizontalHeader().setSortIndicator(t.model.sort_col, t.model.sort_order)
            except Exception:
                pass
        t.set_view_mode(view)
        idx = self.tabs.addTab(t, "…")
        if pinned:
            self.tabs.tabBar().moveTab(idx, self._pinned_count() - 1 if self._pinned_count() else 0)
        if activate:
            self.tabs.setCurrentWidget(t)
        t.navigate(provider or LOCAL, path or LOCAL.home(), force=True)
        return t

    def _pinned_count(self):
        return sum(1 for t in self.tab_list() if t.pinned)

    def duplicate_tab(self, t: PanelTab | None = None):
        t = t or self.tab()
        if t is None:
            return self.add_tab()
        return self.add_tab(t.provider, t.path, t.view_mode)

    def close_tab(self, index: int):
        if self.tabs.count() <= 1:
            return
        t = self.tabs.widget(index)
        if t.pinned:
            return
        self.tabs.removeTab(index)
        t.deleteLater()

    def toggle_pin(self, t: PanelTab):
        t.pinned = not t.pinned
        i = self.tabs.indexOf(t)
        if t.pinned:
            self.tabs.tabBar().moveTab(i, max(0, self._pinned_count() - 1))
        self._update_tab_title(t)

    def _tab_menu(self, pos):
        bar = self.tabs.tabBar()
        i = bar.tabAt(pos)
        t = self.tabs.widget(i) if i >= 0 else self.tab()
        m = QMenu(self)
        m.addAction(tr("New tab"), lambda: self.duplicate_tab(t))
        m.addAction(tr("Duplicate tab"), lambda: self.duplicate_tab(t))
        m.addAction(tr("Unpin tab") if t.pinned else tr("Pin tab"), lambda: self.toggle_pin(t))
        m.addSeparator()
        a = m.addAction(tr("Close tab"), lambda: self.close_tab(self.tabs.indexOf(t)))
        a.setEnabled(not t.pinned and self.tabs.count() > 1)
        m.addAction(tr("Close other tabs"), lambda: self._close_others(t))
        m.exec(bar.mapToGlobal(pos))

    def _close_others(self, keep):
        for t in self.tab_list():
            if t is not keep and not t.pinned:
                self.tabs.removeTab(self.tabs.indexOf(t))
                t.deleteLater()

    def eventFilter(self, obj, ev):
        if obj is self.tabs.tabBar() and ev.type() == QEvent.MouseButtonDblClick:
            if self.tabs.tabBar().tabAt(ev.position().toPoint()) < 0:
                self.duplicate_tab()
                return True
        return super().eventFilter(obj, ev)

    def _update_tab_title(self, t):
        i = self.tabs.indexOf(t)
        if i >= 0:
            self.tabs.setTabText(i, t.title())
            self.tabs.setTabToolTip(i, t.location_url())

    def _on_tab_changed(self, _):
        t = self.tab()
        if t:
            self._on_location(t)
            self._on_selection(t)

    def _on_location(self, t: PanelTab):
        self._update_tab_title(t)
        if t is self.tab():
            p = t.provider
            if p.is_local:
                self.path_edit.setText(t.path)
            else:
                self.path_edit.setText(t.location_url() if p.scheme != "arc" else f"{p.archive_path}::{t.path}")
            self.disc_btn.setVisible(not p.is_local and p.scheme not in ("arc", "results"))
            self.back_btn.setEnabled(t.hist_idx > 0)
            self.fwd_btn.setEnabled(t.hist_idx < len(t.history) - 1)
            self._sync_drive_combo()
            self._update_free()
        self.status_changed.emit()

    def _on_selection(self, t: PanelTab):
        if t is not self.tab():
            return
        m = t.model
        files = [e for e in m.entries if not e.is_dir]
        dirs = [e for e in m.entries if e.is_dir and e is not m.parent_entry]
        sel = t.selected_entries(fallback=False)
        sel_size = sum(e.size if not e.is_dir else m.dir_sizes.get(e.path, 0) for e in sel)
        tot = sum(e.size for e in files)
        txt = tr("{sel} / {n} selected ({ssize} / {tsize}) — {f} files, {d} folders",
                 sel=len(sel), n=len(files) + len(dirs), ssize=human_size(sel_size), tsize=human_size(tot),
                 f=len(files), d=len(dirs))
        if m.filter_text:
            txt += "  · " + tr("filter: {t}", t=m.filter_text)
        if t.loading:
            txt = tr("Loading…")
        self.status.setText(txt)
        self.status_changed.emit()

    def _on_path_entered(self):
        self.main.go_to_location(self, self.path_edit.text().strip())

    # ------------------------------------------------------------------ disques
    def refresh_drives(self):
        vols = []
        for v in QStorageInfo.mountedVolumes():
            if not v.isValid() or not v.isReady():
                continue
            root = v.rootPath()
            if sys.platform == "darwin" and root not in ("/",) and not root.startswith("/Volumes"):
                continue
            if sys.platform.startswith("linux") and (root.startswith(("/snap", "/sys", "/proc", "/run", "/boot/efi", "/dev"))
                                                        or v.fileSystemType() in (b"tmpfs", b"squashfs", b"overlay")):
                if root != "/":
                    continue
            name = v.displayName() or root
            vols.append((name, root, bytes(v.fileSystemType()).decode(errors="ignore")))
        sig = tuple(vols)
        if sig == self._vol_sig:
            return
        self._vol_sig = sig
        self.drive_combo.blockSignals(True)
        self.drive_combo.clear()
        for name, root, fs in vols:
            label = name if name == root else f"{name}  ({root})"
            if fs.lower() in ("smbfs", "cifs", "nfs", "nfs4", "afpfs", "webdav", "fuse.sshfs"):
                label += "  ⇄"
            self.drive_combo.addItem(icons.glyph_icon("drive"), label, root)
        self.drive_combo.blockSignals(False)
        self._sync_drive_combo()
        # un volume démonté sous un onglet : revenir au dossier personnel
        for t in self.tab_list():
            if t.provider.is_local and not os.path.exists(t.path):
                t.navigate(LOCAL, LOCAL.home(), force=True)

    def _sync_drive_combo(self):
        t = self.tab()
        if t is None:
            return
        if not t.provider.is_local:
            self.drive_combo.setCurrentIndex(-1)
            return
        best, best_len = -1, -1
        for i in range(self.drive_combo.count()):
            root = self.drive_combo.itemData(i)
            if t.path.startswith(root) and len(root) > best_len:
                best, best_len = i, len(root)
        self.drive_combo.blockSignals(True)
        self.drive_combo.setCurrentIndex(best)
        self.drive_combo.blockSignals(False)

    def _on_drive(self, i):
        root = self.drive_combo.itemData(i)
        if root:
            self.tab().navigate(LOCAL, root)
            self.tab().focus_view()

    def _update_free(self):
        t = self.tab()
        if t and t.provider.is_local:
            si = QStorageInfo(t.path)
            if si.isValid():
                self.free_label.setText(tr("{free} free of {total}", free=human_size(si.bytesAvailable()),
                                           total=human_size(si.bytesTotal())))
                return
        self.free_label.setText(t.provider.display_name() if t else "")

    # ------------------------------------------------------------------ actif
    def set_active(self, active: bool):
        self._active = active
        dark = bool(QApplication.instance().property("fc_dark"))
        if active:
            self.setStyleSheet(f"QFrame#panel_{self.side} {{ border: 2px solid #2E9E6A; border-radius: 4px; }}")
        else:
            col = "#3A3D42" if dark else "#C9CDD3"
            self.setStyleSheet(f"QFrame#panel_{self.side} {{ border: 2px solid {col}; border-radius: 4px; }}")

    def is_active(self):
        return self._active

    def state(self) -> dict:
        return {"tabs": [t.state() for t in self.tab_list()], "current": self.tabs.currentIndex()}
