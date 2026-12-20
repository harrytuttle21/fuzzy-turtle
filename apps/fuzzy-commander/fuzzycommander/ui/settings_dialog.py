"""Préférences : général, apparence, transferts, outils externes, touches F1–F10, barre d'outils."""
from __future__ import annotations

import copy

from PySide6.QtCore import Qt
from PySide6.QtWidgets import (QAbstractItemView, QCheckBox, QComboBox, QDialog, QDialogButtonBox, QFormLayout,
                               QHBoxLayout, QHeaderView, QLabel, QLineEdit, QListWidget, QListWidgetItem,
                               QPushButton, QSpinBox, QTabWidget, QTableWidget, QTableWidgetItem, QVBoxLayout,
                               QWidget)

from ..i18n import LANGUAGE_NAMES, tr
from ..settings import DEFAULT_FKEYS, DEFAULT_TOOLBAR
from . import icons


class SettingsDialog(QDialog):
    def __init__(self, s, commands: dict[str, str], parent=None, start_tab=0):
        super().__init__(parent)
        self.s = s
        self.commands = commands
        self.setWindowTitle(tr("Preferences"))
        self.resize(760, 560)
        tabs = QTabWidget()

        # --- général
        g = QWidget()
        f = QFormLayout(g)
        self.lang = QComboBox()
        for code, name in LANGUAGE_NAMES.items():
            self.lang.addItem(tr(name) if code == "auto" else name, code)
        self.lang.setCurrentIndex(max(0, self.lang.findData(s["language"])))
        self.theme = QComboBox()
        for code, name in (("system", tr("System (follows the OS)")), ("dark", tr("Dark")), ("light", tr("Light"))):
            self.theme.addItem(name, code)
        self.theme.setCurrentIndex(max(0, self.theme.findData(s["theme"])))
        f.addRow(tr("Language:"), self.lang)
        f.addRow(tr("Theme:"), self.theme)
        from .. import secrets
        self.pw_store = QComboBox()
        self.pw_store.addItem(tr("Local encrypted vault (master password)"), "vault")
        self.pw_store.addItem(tr("System keychain"), "keyring")
        if not secrets.has_keyring():
            self.pw_store.model().item(1).setEnabled(False)
        self.pw_store.setCurrentIndex(max(0, self.pw_store.findData(s.get("password_storage", "vault"))))
        mp = QPushButton(tr("Change master password…"))
        mp.clicked.connect(self._change_master)
        prow = QHBoxLayout()
        prow.addWidget(self.pw_store, 1)
        prow.addWidget(mp)
        f.addRow(tr("Saved passwords:"), prow)
        self.compress_dest = QComboBox()
        self.extract_dest = QComboBox()
        for combo, key in ((self.compress_dest, "compress_dest"), (self.extract_dest, "extract_dest")):
            combo.addItem(tr("Opposite panel"), "opposite")
            combo.addItem(tr("Current folder"), "current")
            combo.setCurrentIndex(max(0, combo.findData(s.get(key, "opposite"))))
        f.addRow(tr("Compress to:"), self.compress_dest)
        f.addRow(tr("Extract to:"), self.extract_dest)
        self.checks = {}
        for key, label in (("show_hidden", tr("Show hidden files")),
                           ("dirs_first", tr("Group folders first")),
                           ("delete_to_trash", tr("Delete to the trash (otherwise permanent deletion)")),
                           ("confirm_delete", tr("Confirm deletions")),
                           ("confirm_copy", tr("Confirm copy / move (dialog with options)")),
                           ("space_moves_down", tr("Space bar: move to the next file after selecting")),
                           ("space_calc_dir_size", tr("Space bar: compute folder size")),
                           ("right_click_selects", tr("Right click selects (context menu: Shift+F10 / menu key)")),
                           ("auto_refresh", tr("Refresh automatically when a local folder changes")),
                           ("text_wrap", tr("Viewer: word wrap by default"))):
            cb = QCheckBox(label)
            cb.setChecked(bool(s[key]))
            self.checks[key] = cb
            f.addRow("", cb)
        tabs.addTab(g, tr("General"))

        # --- transferts / réseau
        t = QWidget()
        ft = QFormLayout(t)
        self.timeout = QSpinBox()
        self.timeout.setRange(3, 300)
        self.timeout.setSuffix(" s")
        self.timeout.setValue(int(s["network_timeout"]))
        self.limit = QSpinBox()
        self.limit.setRange(0, 10_000_000)
        self.limit.setSuffix(" " + tr("KB/s"))
        self.limit.setSpecialValueText(tr("Unlimited"))
        self.limit.setValue(int(s["speed_limit_kbps"]))
        self.concurrent = QSpinBox()
        self.concurrent.setRange(1, 8)
        self.concurrent.setValue(int(s.get("max_concurrent", 2) or 2))
        ft.addRow(tr("Network timeout:"), self.timeout)
        ft.addRow(tr("Global speed limit:"), self.limit)
        ft.addRow(tr("Simultaneous transfers:"), self.concurrent)
        tabs.addTab(t, tr("Transfers"))

        # --- outils externes
        e = QWidget()
        fe = QFormLayout(e)
        self.editor = QLineEdit(s["external_editor"])
        self.editor.setPlaceholderText(tr("empty = default application  (e.g. /Applications/TextEdit.app %F)"))
        self.terminal = QLineEdit(s["external_terminal"])
        self.terminal.setPlaceholderText(tr("empty = system terminal  (e.g. /Applications/iTerm.app %P)"))
        fe.addRow(tr("Editor (F4):"), self.editor)
        fe.addRow(tr("Terminal (F9):"), self.terminal)
        help_ = QLabel(tr("Variables: %P = active folder, %O = opposite folder, %F = selected file(s)"))
        help_.setStyleSheet("color: gray")
        fe.addRow(help_)
        tabs.addTab(e, tr("External tools"))

        # --- touches de fonction
        k = QWidget()
        kl = QVBoxLayout(k)
        self.fk = QTableWidget(10, 3)
        self.fk.setHorizontalHeaderLabels([tr("Key"), tr("Type"), tr("Command")])
        self.fk.verticalHeader().hide()
        self.fk.horizontalHeader().setSectionResizeMode(2, QHeaderView.Stretch)
        fkeys = copy.deepcopy(s["fkeys"])
        self.fk_widgets = []
        for i in range(10):
            key = f"F{i + 1}"
            conf = fkeys.get(key, DEFAULT_FKEYS[key])
            it = QTableWidgetItem(key)
            it.setFlags(Qt.ItemIsEnabled)
            self.fk.setItem(i, 0, it)
            typ = QComboBox()
            typ.addItem(tr("Internal command"), "internal")
            typ.addItem(tr("External program / script"), "external")
            typ.setCurrentIndex(0 if conf.get("type") == "internal" else 1)
            cmd_combo = QComboBox()
            for cid, label in sorted(commands.items(), key=lambda x: x[1].lower()):
                cmd_combo.addItem(label, cid)
            cmd_edit = QLineEdit()
            cmd_edit.setPlaceholderText(tr("e.g. code %F   or   open -a Preview %F"))
            if conf.get("type") == "internal":
                cmd_combo.setCurrentIndex(max(0, cmd_combo.findData(conf.get("command"))))
            else:
                cmd_edit.setText(conf.get("command", ""))
            stack = QWidget()
            sl = QHBoxLayout(stack)
            sl.setContentsMargins(0, 0, 0, 0)
            sl.addWidget(cmd_combo)
            sl.addWidget(cmd_edit)
            label_edit = QLineEdit(conf.get("label", ""))
            label_edit.setPlaceholderText(tr("label"))
            label_edit.setMaximumWidth(150)
            sl.addWidget(label_edit)

            def upd(_=None, typ=typ, cmd_combo=cmd_combo, cmd_edit=cmd_edit):
                ext = typ.currentData() == "external"
                cmd_combo.setVisible(not ext)
                cmd_edit.setVisible(ext)
            typ.currentIndexChanged.connect(upd)
            upd()
            self.fk.setCellWidget(i, 1, typ)
            self.fk.setCellWidget(i, 2, stack)
            self.fk_widgets.append((key, typ, cmd_combo, cmd_edit, label_edit))
        self.fk.resizeRowsToContents()
        self.fk.horizontalHeader().resizeSection(1, 200)
        kl.addWidget(self.fk)
        reset = QPushButton(tr("Restore defaults"))
        reset.clicked.connect(self._reset_fkeys)
        row = QHBoxLayout()
        row.addWidget(QLabel(tr("Variables: %P = active folder, %O = opposite folder, %F = selected file(s)")))
        row.addStretch(1)
        row.addWidget(reset)
        kl.addLayout(row)
        tabs.addTab(k, tr("Function keys F1–F10"))

        # --- barre d'outils
        b = QWidget()
        bl = QHBoxLayout(b)
        self.avail = QListWidget()
        self.current = QListWidget()
        self.current.setDragDropMode(QAbstractItemView.InternalMove)
        for cid, label in sorted(commands.items(), key=lambda x: x[1].lower()):
            it = QListWidgetItem(icons.glyph_icon(cid), label)
            it.setData(Qt.UserRole, cid)
            self.avail.addItem(it)
        for cid in s["toolbar"]:
            self._add_current(cid)
        mid = QVBoxLayout()
        for label, fn in (("→", self._tb_add), ("←", self._tb_remove), (tr("Separator"), lambda: self._add_current("|")),
                          ("↑", lambda: self._tb_move(-1)), ("↓", lambda: self._tb_move(1)),
                          (tr("Defaults"), self._tb_reset)):
            btn = QPushButton(label)
            btn.clicked.connect(fn)
            mid.addWidget(btn)
        mid.addStretch(1)
        lv = QVBoxLayout()
        lv.addWidget(QLabel(tr("Available commands")))
        lv.addWidget(self.avail)
        rv = QVBoxLayout()
        rv.addWidget(QLabel(tr("Toolbar (drag to reorder)")))
        rv.addWidget(self.current)
        bl.addLayout(lv)
        bl.addLayout(mid)
        bl.addLayout(rv)
        tabs.addTab(b, tr("Toolbar"))

        tabs.setCurrentIndex(start_tab)
        bb = QDialogButtonBox(QDialogButtonBox.Ok | QDialogButtonBox.Cancel)
        bb.accepted.connect(self._save)
        bb.rejected.connect(self.reject)
        lay = QVBoxLayout(self)
        lay.addWidget(tabs)
        lay.addWidget(bb)

    def _change_master(self):
        from PySide6.QtWidgets import QInputDialog, QLineEdit, QMessageBox
        from .. import secrets
        if not secrets.vault_exists():
            QMessageBox.information(self, tr("Password vault"), tr("The vault will be created the first time a password is saved."))
            return
        secrets.reset_refusal()
        if not secrets.is_unlocked() and not secrets._unlock():
            return
        a, ok = QInputDialog.getText(self, tr("Password vault"), tr("New master password:"), QLineEdit.Password)
        if not ok or not a:
            return
        b, ok = QInputDialog.getText(self, tr("Password vault"), tr("Confirm the master password:"), QLineEdit.Password)
        if not ok:
            return
        if a != b:
            QMessageBox.warning(self, tr("Password vault"), tr("The passwords do not match."))
            return
        secrets.change_master_password(a)
        QMessageBox.information(self, tr("Password vault"), tr("Master password changed."))

    def _add_current(self, cid):
        if cid == "|":
            it = QListWidgetItem("──────── " + tr("separator"))
        else:
            it = QListWidgetItem(icons.glyph_icon(cid), self.commands.get(cid, cid))
        it.setData(Qt.UserRole, cid)
        self.current.addItem(it)

    def _tb_add(self):
        for it in self.avail.selectedItems():
            self._add_current(it.data(Qt.UserRole))

    def _tb_remove(self):
        for it in self.current.selectedItems():
            self.current.takeItem(self.current.row(it))

    def _tb_move(self, d):
        r = self.current.currentRow()
        k = r + d
        if r < 0 or not (0 <= k < self.current.count()):
            return
        it = self.current.takeItem(r)
        self.current.insertItem(k, it)
        self.current.setCurrentRow(k)

    def _tb_reset(self):
        self.current.clear()
        for cid in DEFAULT_TOOLBAR:
            self._add_current(cid)

    def _reset_fkeys(self):
        for key, typ, combo, edit, label in self.fk_widgets:
            d = DEFAULT_FKEYS[key]
            typ.setCurrentIndex(0)
            combo.setCurrentIndex(max(0, combo.findData(d["command"])))
            edit.clear()
            label.clear()

    def _save(self):
        s = self.s
        s["language"] = self.lang.currentData()
        s["theme"] = self.theme.currentData()
        s["password_storage"] = self.pw_store.currentData()
        s["compress_dest"] = self.compress_dest.currentData()
        s["extract_dest"] = self.extract_dest.currentData()
        for k, cb in self.checks.items():
            s[k] = cb.isChecked()
        s["network_timeout"] = self.timeout.value()
        s["speed_limit_kbps"] = self.limit.value()
        s["max_concurrent"] = self.concurrent.value()
        s["external_editor"] = self.editor.text().strip()
        s["external_terminal"] = self.terminal.text().strip()
        fk = {}
        for key, typ, combo, edit, label in self.fk_widgets:
            if typ.currentData() == "internal":
                fk[key] = {"type": "internal", "command": combo.currentData()}
            else:
                fk[key] = {"type": "external", "command": edit.text().strip()}
            if label.text().strip():
                fk[key]["label"] = label.text().strip()
        s["fkeys"] = fk
        s["toolbar"] = [self.current.item(i).data(Qt.UserRole) for i in range(self.current.count())]
        s.save()
        self.accept()
