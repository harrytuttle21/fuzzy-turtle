"""Comparaison côte à côte de deux fichiers texte/code."""
from __future__ import annotations

import difflib

from PySide6.QtCore import Qt
from PySide6.QtGui import QColor, QFontDatabase, QKeySequence, QShortcut, QTextCharFormat, QTextCursor, QTextFormat
from PySide6.QtWidgets import (QCheckBox, QDialog, QHBoxLayout, QLabel, QPlainTextEdit, QPushButton, QSplitter,
                               QTextEdit, QVBoxLayout)

from ..i18n import tr
from .viewer import detect_encoding


def _read(path):
    with open(path, "rb") as f:
        raw = f.read(16 * 1024 * 1024)
    return raw.decode(detect_encoding(raw), errors="replace")


class DiffDialog(QDialog):
    def __init__(self, left_path, right_path, left_name, right_name, parent=None):
        super().__init__(parent)
        self.setWindowFlags(self.windowFlags() | Qt.WindowMinMaxButtonsHint)
        self.setAttribute(Qt.WA_DeleteOnClose)
        self.setWindowTitle(tr("Compare: {a} ↔ {b}", a=left_name, b=right_name))
        self.resize(1200, 760)
        self.lt, self.rt = _read(left_path), _read(right_path)
        font = QFontDatabase.systemFont(QFontDatabase.FixedFont)
        self.left = QPlainTextEdit()
        self.right = QPlainTextEdit()
        for e in (self.left, self.right):
            e.setReadOnly(True)
            e.setFont(font)
            e.setLineWrapMode(QPlainTextEdit.NoWrap)
        self.left.verticalScrollBar().valueChanged.connect(self.right.verticalScrollBar().setValue)
        self.right.verticalScrollBar().valueChanged.connect(self.left.verticalScrollBar().setValue)
        self.left.horizontalScrollBar().valueChanged.connect(self.right.horizontalScrollBar().setValue)
        sp = QSplitter()
        sp.addWidget(self.left)
        sp.addWidget(self.right)
        top = QHBoxLayout()
        top.addWidget(QLabel(f"<b>{left_name}</b>"), 1)
        top.addWidget(QLabel(f"<b>{right_name}</b>"), 1)
        bar = QHBoxLayout()
        prev = QPushButton(tr("◀ Previous difference"))
        nxt = QPushButton(tr("Next difference ▶"))
        prev.clicked.connect(lambda: self.goto(-1))
        nxt.clicked.connect(lambda: self.goto(1))
        self.ignore_ws = QCheckBox(tr("Ignore whitespace"))
        self.ignore_case = QCheckBox(tr("Ignore case"))
        self.ignore_ws.toggled.connect(self.compute)
        self.ignore_case.toggled.connect(self.compute)
        self.summary = QLabel()
        for w in (prev, nxt, self.ignore_ws, self.ignore_case):
            bar.addWidget(w)
        bar.addStretch(1)
        bar.addWidget(self.summary)
        lay = QVBoxLayout(self)
        lay.addLayout(bar)
        lay.addLayout(top)
        lay.addWidget(sp, 1)
        QShortcut(QKeySequence(Qt.Key_F7), self, lambda: self.goto(1))
        QShortcut(QKeySequence("Shift+F7"), self, lambda: self.goto(-1))
        QShortcut(QKeySequence(Qt.Key_Escape), self, self.close)
        self.cur = -1
        self.compute()

    def compute(self):
        a, b = self.lt.splitlines(), self.rt.splitlines()

        def norm(s):
            if self.ignore_ws.isChecked():
                s = " ".join(s.split())
            if self.ignore_case.isChecked():
                s = s.lower()
            return s
        sm = difflib.SequenceMatcher(None, [norm(x) for x in a], [norm(x) for x in b], autojunk=False)
        lo, ro, kinds = [], [], []
        self.blocks = []
        for tag, i1, i2, j1, j2 in sm.get_opcodes():
            if tag == "equal":
                for k in range(i2 - i1):
                    lo.append(a[i1 + k])
                    ro.append(b[j1 + k])
                    kinds.append("eq")
                continue
            self.blocks.append(len(lo))
            n = max(i2 - i1, j2 - j1)
            for k in range(n):
                la = a[i1 + k] if i1 + k < i2 else None
                rb = b[j1 + k] if j1 + k < j2 else None
                lo.append(la if la is not None else "")
                ro.append(rb if rb is not None else "")
                kinds.append("chg" if (la is not None and rb is not None) else ("del" if la is not None else "add"))
        self.left.setPlainText("\n".join(f"{x}" for x in lo))
        self.right.setPlainText("\n".join(f"{x}" for x in ro))
        self.kinds = kinds
        self._highlight()
        self.summary.setText(tr("{n} difference(s)", n=len(self.blocks)) if self.blocks else tr("Files are identical"))
        self.cur = -1

    def _highlight(self):
        colors = {"chg": QColor(242, 201, 76, 90), "del": QColor(229, 72, 77, 90), "add": QColor(46, 158, 106, 90),
                  "pad": QColor(128, 128, 128, 40)}
        for ed, side in ((self.left, "L"), (self.right, "R")):
            sels = []
            doc = ed.document()
            for i, k in enumerate(self.kinds):
                if k == "eq":
                    continue
                kk = k
                if (side == "L" and k == "add") or (side == "R" and k == "del"):
                    kk = "pad"
                s = QTextEdit.ExtraSelection()
                fmt = QTextCharFormat()
                fmt.setBackground(colors[kk])
                fmt.setProperty(QTextFormat.FullWidthSelection, True)
                s.format = fmt
                c = QTextCursor(doc.findBlockByNumber(i))
                s.cursor = c
                sels.append(s)
            ed.setExtraSelections(sels)

    def goto(self, d):
        if not self.blocks:
            return
        self.cur = (self.cur + d) % len(self.blocks)
        line = self.blocks[self.cur]
        for ed in (self.left, self.right):
            c = QTextCursor(ed.document().findBlockByNumber(line))
            ed.setTextCursor(c)
            ed.centerCursor()
        self.summary.setText(tr("Difference {i} / {n}", i=self.cur + 1, n=len(self.blocks)))
