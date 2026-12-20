"""Palette de commandes (Ctrl/Cmd+Shift+P) : recherche floue sur toutes les actions, favoris, sites et réglages."""
from __future__ import annotations

from PySide6.QtCore import Qt, QEvent
from PySide6.QtWidgets import QDialog, QLabel, QLineEdit, QListWidget, QListWidgetItem, QVBoxLayout

from ..i18n import tr


def fuzzy_score(query: str, text: str) -> int:
    """Score > 0 si toutes les lettres de query apparaissent dans l'ordre (bonus mots / contiguïté)."""
    q, t = query.lower(), text.lower()
    if not q:
        return 1
    if q in t:
        return 1000 - t.index(q) * 2 + (200 if t.startswith(q) else 0)
    score, ti, prev = 0, 0, -2
    for ch in q:
        ti = t.find(ch, ti)
        if ti < 0:
            return 0
        score += 10 if ti == prev + 1 else 1
        if ti == 0 or t[ti - 1] in " /-_.:":
            score += 8
        prev = ti
        ti += 1
    return score if score >= len(q) * 6 else 0


class CommandPalette(QDialog):
    def __init__(self, items, parent=None):
        """items : [(libellé, catégorie, raccourci, callable, icône|None)]"""
        super().__init__(parent, Qt.Popup | Qt.FramelessWindowHint)
        self.items = items
        self.setMinimumWidth(620)
        self.edit = QLineEdit()
        self.edit.setPlaceholderText(tr("Type a command, a setting, a favorite or a site…"))
        self.edit.textChanged.connect(self._filter)
        self.edit.installEventFilter(self)
        self.list = QListWidget()
        self.list.itemActivated.connect(self._run)
        self.list.setMinimumHeight(360)
        hint = QLabel(tr("↑↓ to navigate · Enter to run · Esc to close"))
        hint.setStyleSheet("color: gray; font-size: 11px")
        lay = QVBoxLayout(self)
        lay.addWidget(self.edit)
        lay.addWidget(self.list)
        lay.addWidget(hint)
        self._filter("")
        if parent:
            g = parent.geometry()
            self.move(g.x() + (g.width() - 620) // 2, g.y() + 80)

    def _filter(self, text):
        self.list.clear()
        scored = []
        for it in self.items:
            label, cat = it[0], it[1]
            s = fuzzy_score(text, label)
            if s > 0:
                scored.append((s, it))
        scored.sort(key=lambda x: -x[0])
        for s, (label, cat, sc, fn, icon) in scored[:200]:
            li = QListWidgetItem(f"{label}" + (f"    —  {cat}" if cat else "") + (f"    [{sc}]" if sc else ""))
            if icon is not None:
                li.setIcon(icon)
            li.setData(Qt.UserRole, fn)
            self.list.addItem(li)
        if self.list.count():
            self.list.setCurrentRow(0)

    def eventFilter(self, obj, ev):
        if obj is self.edit and ev.type() == QEvent.KeyPress:
            k = ev.key()
            if k in (Qt.Key_Down, Qt.Key_Up, Qt.Key_PageDown, Qt.Key_PageUp):
                r = self.list.currentRow() + (1 if k == Qt.Key_Down else -1 if k == Qt.Key_Up else
                                              10 if k == Qt.Key_PageDown else -10)
                self.list.setCurrentRow(max(0, min(self.list.count() - 1, r)))
                return True
            if k in (Qt.Key_Return, Qt.Key_Enter):
                it = self.list.currentItem()
                if it:
                    self._run(it)
                return True
            if k == Qt.Key_Escape:
                self.reject()
                return True
        return super().eventFilter(obj, ev)

    def _run(self, item):
        fn = item.data(Qt.UserRole)
        self.accept()
        if fn:
            fn()

    def showEvent(self, e):
        super().showEvent(e)
        self.edit.setFocus()
