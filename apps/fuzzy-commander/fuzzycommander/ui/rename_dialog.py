"""Renommage par lot avec aperçu en temps réel (avant / après) et détection des collisions."""
from __future__ import annotations

from PySide6.QtCore import QTimer, Qt
from PySide6.QtGui import QColor
from PySide6.QtWidgets import (QAbstractItemView, QCheckBox, QComboBox, QDialog, QDialogButtonBox, QFormLayout,
                               QGridLayout, QGroupBox, QHBoxLayout, QHeaderView, QLabel, QLineEdit, QMessageBox,
                               QPushButton, QSpinBox, QTableWidget, QTableWidgetItem, QVBoxLayout)

from ..core import batch_rename as BR
from ..i18n import tr


class BatchRenameDialog(QDialog):
    def __init__(self, parent, provider, directory, entries, existing_names):
        super().__init__(parent)
        self.provider, self.directory, self.entries = provider, directory, entries
        self.existing = set(existing_names)
        self.setWindowTitle(tr("Batch rename ({n} items)", n=len(entries)))
        self.resize(980, 640)
        self._timer = QTimer(self)
        self._timer.setSingleShot(True)
        self._timer.setInterval(120)
        self._timer.timeout.connect(self.update_preview)

        # masques
        g1 = QGroupBox(tr("Name mask"))
        f1 = QFormLayout(g1)
        self.name_mask = QLineEdit("[N]")
        self.ext_mask = QLineEdit("[E]")
        f1.addRow(tr("Name:"), self.name_mask)
        f1.addRow(tr("Extension:"), self.ext_mask)
        tokens = QHBoxLayout()
        for tok, tip in (("[N]", tr("Original name")), ("[N1-3]", tr("Characters 1 to 3 of the name")),
                         ("[E]", tr("Extension")), ("[C]", tr("Counter")), ("[D]", tr("Date (YYYYMMDD)"))):
            b = QPushButton(tok)
            b.setToolTip(tip)
            b.setMaximumWidth(64)
            b.clicked.connect(lambda _=False, t=tok: self.name_mask.insert(t))
            tokens.addWidget(b)
        tokens.addStretch(1)
        f1.addRow("", tokens)

        g2 = QGroupBox(tr("Search and replace"))
        f2 = QFormLayout(g2)
        self.find = QLineEdit()
        self.replace = QLineEdit()
        self.regex = QCheckBox(tr("Regular expression"))
        self.case_sens = QCheckBox(tr("Case sensitive"))
        self.whole = QCheckBox(tr("Include extension"))
        f2.addRow(tr("Find:"), self.find)
        f2.addRow(tr("Replace with:"), self.replace)
        opts = QHBoxLayout()
        for w in (self.regex, self.case_sens, self.whole):
            opts.addWidget(w)
        f2.addRow("", opts)

        g3 = QGroupBox(tr("Prefix, suffix, counter, case"))
        f3 = QGridLayout(g3)
        self.prefix = QLineEdit()
        self.suffix = QLineEdit()
        self.c_start = QSpinBox()
        self.c_start.setRange(0, 10_000_000)
        self.c_start.setValue(1)
        self.c_step = QSpinBox()
        self.c_step.setRange(1, 1000)
        self.c_digits = QSpinBox()
        self.c_digits.setRange(1, 10)
        self.c_digits.setValue(3)
        self.case = QComboBox()
        for label, val in ((tr("Unchanged"), "keep"), (tr("lowercase"), "lower"), (tr("UPPERCASE"), "upper"),
                           (tr("Title Case"), "title"), (tr("First letter uppercase"), "first")):
            self.case.addItem(label, val)
        self.rm_from = QSpinBox()
        self.rm_from.setRange(0, 255)
        self.rm_from.setSpecialValueText(tr("off"))
        self.rm_count = QSpinBox()
        self.rm_count.setRange(0, 255)
        f3.addWidget(QLabel(tr("Prefix:")), 0, 0)
        f3.addWidget(self.prefix, 0, 1)
        f3.addWidget(QLabel(tr("Suffix:")), 0, 2)
        f3.addWidget(self.suffix, 0, 3)
        f3.addWidget(QLabel(tr("Counter start:")), 1, 0)
        f3.addWidget(self.c_start, 1, 1)
        f3.addWidget(QLabel(tr("Step:")), 1, 2)
        f3.addWidget(self.c_step, 1, 3)
        f3.addWidget(QLabel(tr("Digits:")), 1, 4)
        f3.addWidget(self.c_digits, 1, 5)
        f3.addWidget(QLabel(tr("Case:")), 2, 0)
        f3.addWidget(self.case, 2, 1)
        f3.addWidget(QLabel(tr("Remove characters from position:")), 2, 2)
        f3.addWidget(self.rm_from, 2, 3)
        f3.addWidget(QLabel(tr("count:")), 2, 4)
        f3.addWidget(self.rm_count, 2, 5)

        self.table = QTableWidget(0, 3)
        self.table.setHorizontalHeaderLabels([tr("Before"), tr("After"), tr("Status")])
        h = self.table.horizontalHeader()
        h.setSectionResizeMode(0, QHeaderView.Stretch)
        h.setSectionResizeMode(1, QHeaderView.Stretch)
        h.resizeSection(2, 170)
        self.table.verticalHeader().hide()
        self.table.setEditTriggers(QAbstractItemView.NoEditTriggers)
        self.summary = QLabel()

        bb = QDialogButtonBox(QDialogButtonBox.Ok | QDialogButtonBox.Cancel)
        self.ok = bb.button(QDialogButtonBox.Ok)
        self.ok.setText(tr("Rename"))
        bb.accepted.connect(self._apply)
        bb.rejected.connect(self.reject)

        top = QHBoxLayout()
        left = QVBoxLayout()
        left.addWidget(g1)
        left.addWidget(g2)
        top.addLayout(left, 1)
        lay = QVBoxLayout(self)
        lay.addLayout(top)
        lay.addWidget(g3)
        lay.addWidget(self.table, 1)
        lay.addWidget(self.summary)
        lay.addWidget(bb)

        for w in (self.name_mask, self.ext_mask, self.find, self.replace, self.prefix, self.suffix):
            w.textChanged.connect(self._timer.start)
        for w in (self.regex, self.case_sens, self.whole):
            w.toggled.connect(self._timer.start)
        for w in (self.c_start, self.c_step, self.c_digits, self.rm_from, self.rm_count):
            w.valueChanged.connect(self._timer.start)
        self.case.currentIndexChanged.connect(self._timer.start)
        self.update_preview()

    def rules(self) -> BR.RenameRules:
        return BR.RenameRules(
            name_mask=self.name_mask.text(), ext_mask=self.ext_mask.text(), find=self.find.text(),
            replace=self.replace.text(), use_regex=self.regex.isChecked(), case_sensitive=self.case_sens.isChecked(),
            prefix=self.prefix.text(), suffix=self.suffix.text(), counter_start=self.c_start.value(),
            counter_step=self.c_step.value(), counter_digits=self.c_digits.value(), case=self.case.currentData(),
            remove_from=self.rm_from.value(), remove_count=self.rm_count.value(), apply_to_ext=self.whole.isChecked())

    def update_preview(self):
        self.previews = BR.preview(self.entries, self.rules(), self.existing)
        self.table.setRowCount(len(self.previews))
        errs = changed = 0
        red, green = QColor("#E5484D"), QColor("#2E9E6A")
        for r, p in enumerate(self.previews):
            self.table.setItem(r, 0, QTableWidgetItem(p.old))
            it = QTableWidgetItem(p.new)
            st = QTableWidgetItem(tr(p.error) if p.error else (tr("unchanged") if p.new == p.old else "✓"))
            if p.error:
                errs += 1
                it.setForeground(red)
                st.setForeground(red)
            elif p.new != p.old:
                changed += 1
                st.setForeground(green)
            self.table.setItem(r, 1, it)
            self.table.setItem(r, 2, st)
        self.summary.setText(tr("{c} to rename, {e} conflict(s)", c=changed, e=errs))
        self.ok.setEnabled(errs == 0 and changed > 0)

    def _apply(self):
        errors = BR.execute(self.provider, self.directory, self.previews)
        if errors:
            QMessageBox.warning(self, tr("Batch rename"),
                                "\n".join(f"{n} : {m}" for n, m in errors[:30]))
        self.accept()
