"""Gestionnaire de sites : SFTP / FTP / FTPS / WebDAV (kDrive, Nextcloud…)."""
from __future__ import annotations

import copy
import uuid

from PySide6.QtCore import Qt
from PySide6.QtWidgets import (QCheckBox, QComboBox, QDialog, QFileDialog, QFormLayout, QHBoxLayout, QLabel,
                               QLineEdit, QListWidget, QListWidgetItem, QMessageBox, QPushButton, QSpinBox,
                               QSplitter, QVBoxLayout, QWidget)

from .. import secrets
from ..i18n import tr
from . import icons

PROTOCOLS = [("sftp", "SFTP (SSH)", 22), ("ftp", "FTP", 21), ("ftps", "FTPS (FTP over TLS)", 21),
             ("webdav", "WebDAV / kDrive / Nextcloud", 443)]
PROTO_COLORS = {"sftp": "#2E9E6A", "ftp": "#D4A72C", "ftps": "#B7791F", "webdav": "#2F80ED"}


def new_site():
    return {"id": uuid.uuid4().hex[:12], "name": tr("New site"), "protocol": "sftp", "host": "", "port": 22,
            "user": "", "key_file": "", "initial_path": "", "passive": True, "encoding": "utf-8",
            "save_password": True}


class SiteManager(QDialog):
    def __init__(self, sites: list[dict], parent=None):
        super().__init__(parent)
        self.setWindowTitle(tr("Site manager"))
        self.resize(860, 520)
        self.sites = copy.deepcopy(sites)
        self.pending_pw: dict[str, str | None] = {}
        self.pending_pp: dict[str, str | None] = {}
        self.deleted = []
        self.connect_site = None
        self._loading = False

        self.list = QListWidget()
        self.list.currentRowChanged.connect(self._load)
        lbtn = QHBoxLayout()
        for label, fn in ((tr("New"), self._new), (tr("Duplicate"), self._dup), (tr("Delete"), self._del)):
            b = QPushButton(label)
            b.clicked.connect(fn)
            lbtn.addWidget(b)
        left = QWidget()
        ll = QVBoxLayout(left)
        ll.setContentsMargins(0, 0, 0, 0)
        ll.addWidget(self.list)
        ll.addLayout(lbtn)

        form_w = QWidget()
        f = QFormLayout(form_w)
        self.name = QLineEdit()
        self.proto = QComboBox()
        for code, label, port in PROTOCOLS:
            self.proto.addItem(label, code)
        self.proto.currentIndexChanged.connect(self._proto_changed)
        self.host = QLineEdit()
        self.host.setPlaceholderText(tr("server.example.com  (WebDAV: full https:// URL)"))
        self.port = QSpinBox()
        self.port.setRange(1, 65535)
        self.user = QLineEdit()
        self.password = QLineEdit()
        self.password.setEchoMode(QLineEdit.Password)
        self.save_pw = QCheckBox(tr("Remember password"))
        self.key_file = QLineEdit()
        kb = QPushButton("…")
        kb.setMaximumWidth(32)
        kb.clicked.connect(self._browse_key)
        krow = QHBoxLayout()
        krow.addWidget(self.key_file, 1)
        krow.addWidget(kb)
        self.passphrase = QLineEdit()
        self.passphrase.setEchoMode(QLineEdit.Password)
        self.initial = QLineEdit()
        self.initial.setPlaceholderText(tr("e.g. /var/www (empty = home folder)"))
        self.passive = QCheckBox(tr("Passive mode (FTP)"))
        self.encoding = QComboBox()
        self.encoding.addItems(["utf-8", "latin-1", "cp1252"])
        f.addRow(tr("Name:"), self.name)
        f.addRow(tr("Protocol:"), self.proto)
        f.addRow(tr("Host:"), self.host)
        f.addRow(tr("Port:"), self.port)
        f.addRow(tr("User:"), self.user)
        f.addRow(tr("Password:"), self.password)
        f.addRow("", self.save_pw)
        self.key_lab = QLabel(tr("SSH private key:"))
        f.addRow(self.key_lab, krow)
        self.pp_lab = QLabel(tr("Key passphrase:"))
        f.addRow(self.pp_lab, self.passphrase)
        f.addRow(tr("Initial folder:"), self.initial)
        f.addRow("", self.passive)
        self.enc_lab = QLabel(tr("Encoding (FTP):"))
        f.addRow(self.enc_lab, self.encoding)
        note = QLabel(tr("Host keys are checked against known_hosts; an unknown key is shown for confirmation. "
                         "Saved passwords are kept in the encrypted vault (or the system keychain, see Preferences)."))
        note.setWordWrap(True)
        note.setStyleSheet("color: gray; font-size: 11px")
        f.addRow(note)
        for w in (self.name, self.host, self.user, self.key_file, self.initial):
            w.textEdited.connect(self._save_current)
        self.password.textEdited.connect(self._pw_edited)
        self.passphrase.textEdited.connect(self._pp_edited)
        self.port.valueChanged.connect(self._save_current)
        for w in (self.save_pw, self.passive):
            w.toggled.connect(self._save_current)
        self.encoding.currentIndexChanged.connect(self._save_current)

        sp = QSplitter()
        sp.addWidget(left)
        sp.addWidget(form_w)
        sp.setSizes([260, 600])

        bottom = QHBoxLayout()
        bottom.addStretch(1)
        connect = QPushButton(tr("Connect"))
        connect.setDefault(True)
        connect.clicked.connect(self._connect)
        save = QPushButton(tr("Save"))
        save.clicked.connect(self.accept)
        cancel = QPushButton(tr("Cancel"))
        cancel.clicked.connect(self.reject)
        for b in (connect, save, cancel):
            bottom.addWidget(b)
        lay = QVBoxLayout(self)
        lay.addWidget(sp, 1)
        lay.addLayout(bottom)

        for s in self.sites:
            self._add_item(s)
        if self.sites:
            self.list.setCurrentRow(0)
        else:
            self._new()

    def _add_item(self, s):
        it = QListWidgetItem(self._label(s))
        it.setData(Qt.UserRole, s["id"])
        it.setIcon(self._dot(s.get("protocol")))
        self.list.addItem(it)
        return it

    def _label(self, s):
        return f"{s.get('name')}  ·  {s.get('protocol', '').upper()}"

    def _cur(self):
        it = self.list.currentItem()
        if not it:
            return None
        sid = it.data(Qt.UserRole)
        return next((s for s in self.sites if s["id"] == sid), None)

    def _load(self, _row):
        s = self._cur()
        if not s:
            return
        self._loading = True
        self.name.setText(s.get("name", ""))
        self.proto.setCurrentIndex(max(0, self.proto.findData(s.get("protocol", "sftp"))))
        self.host.setText(s.get("host", ""))
        self.port.setValue(int(s.get("port") or 22))
        self.user.setText(s.get("user", ""))
        self.save_pw.setChecked(s.get("save_password", True))
        pw = self.pending_pw.get(s["id"]) if s["id"] in self.pending_pw else secrets.get_password(s)
        self.password.setText(pw or "")
        self.key_file.setText(s.get("key_file", ""))
        pp = self.pending_pp.get(s["id"]) if s["id"] in self.pending_pp else secrets.get_passphrase(s)
        self.passphrase.setText(pp or "")
        self.initial.setText(s.get("initial_path", ""))
        self.passive.setChecked(s.get("passive", True))
        self.encoding.setCurrentText(s.get("encoding", "utf-8"))
        self._loading = False
        self._proto_changed(keep_port=True)

    def _proto_changed(self, *_, keep_port=False):
        code = self.proto.currentData()
        sftp = code == "sftp"
        ftp = code in ("ftp", "ftps")
        for w in (self.key_lab, self.key_file, self.pp_lab, self.passphrase):
            w.setVisible(sftp)
        self.passive.setVisible(ftp)
        self.enc_lab.setVisible(ftp)
        self.encoding.setVisible(ftp)
        if not keep_port and not self._loading:
            self.port.setValue(next(p for c, _, p in PROTOCOLS if c == code))
        self._save_current()

    def _save_current(self, *_):
        if self._loading:
            return
        s = self._cur()
        if not s:
            return
        s.update(name=self.name.text() or self.host.text() or tr("New site"), protocol=self.proto.currentData(),
                 host=self.host.text().strip(), port=self.port.value(), user=self.user.text().strip(),
                 key_file=self.key_file.text().strip(), initial_path=self.initial.text().strip(),
                 passive=self.passive.isChecked(), encoding=self.encoding.currentText(),
                 save_password=self.save_pw.isChecked())
        self.list.currentItem().setText(self._label(s))
        self.list.currentItem().setIcon(self._dot(s["protocol"]))

    def _dot(self, proto):
        from PySide6.QtGui import QColor, QPainter, QPixmap, QIcon
        pm = QPixmap(12, 12)
        pm.fill(Qt.transparent)
        p = QPainter(pm)
        p.setRenderHint(QPainter.Antialiasing)
        p.setBrush(QColor(PROTO_COLORS.get(proto, "#888")))
        p.setPen(Qt.NoPen)
        p.drawEllipse(1, 1, 10, 10)
        p.end()
        return QIcon(pm)

    def _pw_edited(self, t):
        s = self._cur()
        if s:
            self.pending_pw[s["id"]] = t

    def _pp_edited(self, t):
        s = self._cur()
        if s:
            self.pending_pp[s["id"]] = t

    def _browse_key(self):
        import os
        p, _ = QFileDialog.getOpenFileName(self, tr("SSH private key"), os.path.expanduser("~/.ssh"))
        if p:
            self.key_file.setText(p)
            self._save_current()

    def _new(self):
        s = new_site()
        self.sites.append(s)
        it = self._add_item(s)
        self.list.setCurrentItem(it)
        self.host.setFocus()

    def _dup(self):
        s = self._cur()
        if not s:
            return
        d = copy.deepcopy(s)
        d["id"] = uuid.uuid4().hex[:12]
        d["name"] = s["name"] + " " + tr("(copy)")
        self.sites.append(d)
        pw = self.pending_pw.get(s["id"]) if s["id"] in self.pending_pw else secrets.get_password(s)
        if pw:
            self.pending_pw[d["id"]] = pw
        self.list.setCurrentItem(self._add_item(d))

    def _del(self):
        s = self._cur()
        if not s:
            return
        if QMessageBox.question(self, tr("Delete"), tr("Delete the site « {n} »?", n=s["name"])) != QMessageBox.Yes:
            return
        self.sites.remove(s)
        self.deleted.append(s)
        self.list.takeItem(self.list.currentRow())

    def _connect(self):
        s = self._cur()
        if not s or not s.get("host"):
            QMessageBox.warning(self, tr("Site manager"), tr("Please enter a host."))
            return
        self.connect_site = s
        self.accept()

    def commit_secrets(self):
        """Écrit les mots de passe modifiés (appelé après acceptation)."""
        for s in self.deleted:
            secrets.delete_site(s)
        for s in self.sites:
            if not s.get("save_password", True):
                secrets.delete_site(s)
                continue
            if s["id"] in self.pending_pw:
                secrets.set_password(s, self.pending_pw[s["id"]] or None)
            if s["id"] in self.pending_pp:
                secrets.set_passphrase(s, self.pending_pp[s["id"]] or None)

    def session_password(self, s):
        """Mot de passe saisi mais non mémorisé (pour la connexion immédiate)."""
        return self.pending_pw.get(s["id"])
