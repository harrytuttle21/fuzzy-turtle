"""Modèle de liste de fichiers (virtualisé par Qt : supporte des dizaines de milliers d'entrées)."""
from __future__ import annotations

import json

from PySide6.QtCore import QAbstractTableModel, QMimeData, QModelIndex, Qt, QUrl
from PySide6.QtGui import QColor, QFont, QPalette
from PySide6.QtWidgets import QApplication

from ..i18n import tr
from ..vfs.base import FileEntry, human_size
from . import icons
from .common import fmt_date

COL_NAME, COL_EXT, COL_SIZE, COL_DATE, COL_ATTR = range(5)
MIME_INTERNAL = "application/x-fuzzycommander-items"

ENTRY_ROLE = Qt.UserRole + 1


def _natural_key(s: str):
    import re
    return [int(t) if t.isdigit() else t.lower() for t in re.split(r"(\d+)", s)]


class FileListModel(QAbstractTableModel):
    def __init__(self, panel_id: str, parent=None):
        super().__init__(parent)
        self.panel_id = panel_id
        self.provider = None
        self.path = ""
        self.all_entries: list[FileEntry] = []
        self.entries: list[FileEntry] = []
        self.parent_entry: FileEntry | None = None
        self.show_hidden = False
        self.dirs_first = True
        self.sort_col = COL_NAME
        self.sort_order = Qt.AscendingOrder
        self.filter_text = ""
        self.dir_sizes: dict[str, int] = {}

    # --- chargement ---------------------------------------------------------------
    def set_entries(self, provider, path, entries, has_parent: bool):
        self.beginResetModel()
        if provider is not self.provider or path != self.path:
            self.dir_sizes = {}
        self.provider = provider
        self.path = path
        self.all_entries = entries
        self.parent_entry = FileEntry("..", provider.parent(path), True) if has_parent else None
        self._rebuild()
        self.endResetModel()

    def _rebuild(self):
        ents = self.all_entries
        if not self.show_hidden:
            ents = [e for e in ents if not e.hidden]
        if self.filter_text:
            import fnmatch
            ft = self.filter_text.lower()
            if any(c in ft for c in "*?["):
                ents = [e for e in ents if fnmatch.fnmatch(e.name.lower(), ft)]
            else:
                ents = [e for e in ents if ft in e.name.lower()]
        rev = self.sort_order == Qt.DescendingOrder
        c = self.sort_col
        if c == COL_EXT:
            key = lambda e: (e.ext, _natural_key(e.name))
        elif c == COL_SIZE:
            key = lambda e: (self.dir_sizes.get(e.path, -1) if e.is_dir else e.size, _natural_key(e.name))
        elif c == COL_DATE:
            key = lambda e: (e.mtime, _natural_key(e.name))
        elif c == COL_ATTR:
            key = lambda e: (e.mode, _natural_key(e.name))
        else:
            key = lambda e: _natural_key(e.name)
        if self.dirs_first:
            dirs = sorted([e for e in ents if e.is_dir], key=key if c != COL_EXT else (lambda e: _natural_key(e.name)),
                          reverse=rev if c != COL_EXT else False)
            files = sorted([e for e in ents if not e.is_dir], key=key, reverse=rev)
            ents = dirs + files
        else:
            ents = sorted(ents, key=key, reverse=rev)
        self.entries = ([self.parent_entry] if self.parent_entry else []) + ents

    def refresh_view(self):
        self.beginResetModel()
        self._rebuild()
        self.endResetModel()

    def set_filter(self, text: str):
        self.filter_text = text
        self.refresh_view()

    def sort(self, column, order=Qt.AscendingOrder):
        self.sort_col, self.sort_order = column, order
        self.refresh_view()

    def set_dir_size(self, path, size):
        self.dir_sizes[path] = size
        for i, e in enumerate(self.entries):
            if e.path == path:
                idx = self.index(i, COL_SIZE)
                self.dataChanged.emit(idx, idx)
                break

    def row_of(self, name: str) -> int:
        for i, e in enumerate(self.entries):
            if e.name == name:
                return i
        return -1

    def entry(self, row: int) -> FileEntry | None:
        if 0 <= row < len(self.entries):
            return self.entries[row]
        return None

    def is_parent_row(self, row: int) -> bool:
        return bool(self.parent_entry) and row == 0

    # --- Qt ---------------------------------------------------------------------------------
    def rowCount(self, parent=QModelIndex()):
        return 0 if parent.isValid() else len(self.entries)

    def columnCount(self, parent=QModelIndex()):
        return 5

    def headerData(self, section, orientation, role=Qt.DisplayRole):
        if orientation == Qt.Horizontal and role == Qt.DisplayRole:
            return [tr("Name"), tr("Ext"), tr("Size"), tr("Modified"), tr("Attributes")][section]
        if orientation == Qt.Horizontal and role == Qt.TextAlignmentRole and section == COL_SIZE:
            return int(Qt.AlignRight | Qt.AlignVCenter)
        return None

    def data(self, index, role=Qt.DisplayRole):
        if not index.isValid():
            return None
        e = self.entries[index.row()]
        col = index.column()
        is_up = self.parent_entry is e
        if role == Qt.DisplayRole:
            if col == COL_NAME:
                if is_up:
                    return ".."
                return e.name if (e.is_dir or not e.ext) else e.stem
            if is_up:
                return ""
            if col == COL_EXT:
                return e.ext
            if col == COL_SIZE:
                if e.is_dir:
                    s = self.dir_sizes.get(e.path)
                    return human_size(s) if s is not None else tr("<DIR>")
                return human_size(e.size)
            if col == COL_DATE:
                return fmt_date(e.mtime)
            if col == COL_ATTR:
                return e.mode
        elif role == Qt.EditRole and col == COL_NAME:
            return e.name
        elif role == Qt.DecorationRole and col == COL_NAME:
            if is_up:
                return icons.up_icon()
            return icons.entry_icon(e, bool(self.provider and self.provider.is_local))
        elif role == Qt.TextAlignmentRole:
            if col == COL_SIZE:
                return int(Qt.AlignRight | Qt.AlignVCenter)
            return int(Qt.AlignLeft | Qt.AlignVCenter)
        elif role == Qt.ForegroundRole:
            if e.hidden and not is_up:
                col_ = QApplication.palette().color(QPalette.Text)
                col_.setAlphaF(0.5)
                return col_
            if e.is_link:
                return QColor("#14A3B8")
        elif role == Qt.FontRole and col == COL_NAME and e.is_dir and not is_up:
            f = QFont()
            f.setBold(True)
            return f
        elif role == Qt.ToolTipRole and col == COL_NAME and not is_up:
            tip = e.name
            if e.is_link:
                tip += " ⇢ " + tr("symbolic link")
            return tip
        elif role == ENTRY_ROLE:
            return e
        return None

    def flags(self, index):
        f = super().flags(index)
        if not index.isValid():
            return f | Qt.ItemIsDropEnabled
        e = self.entries[index.row()]
        f |= Qt.ItemIsDragEnabled if e is not self.parent_entry else Qt.NoItemFlags
        if e.is_dir:
            f |= Qt.ItemIsDropEnabled
        return f

    # --- glisser-déposer ---------------------------------------------------------------------
    def supportedDragActions(self):
        return Qt.CopyAction | Qt.MoveAction

    def supportedDropActions(self):
        return Qt.CopyAction | Qt.MoveAction

    def mimeTypes(self):
        return ["text/uri-list", MIME_INTERNAL]

    def mimeData(self, indexes):
        rows = sorted({i.row() for i in indexes})
        ents = [self.entries[r] for r in rows if not self.is_parent_row(r)]
        md = QMimeData()
        if self.provider is not None and self.provider.is_local:
            md.setUrls([QUrl.fromLocalFile(e.path) for e in ents])
        payload = {"panel": self.panel_id, "provider": self.provider.key() if self.provider else "",
                   "paths": [e.path for e in ents]}
        md.setData(MIME_INTERNAL, json.dumps(payload).encode())
        md.setText("\n".join(e.path for e in ents))
        return md
