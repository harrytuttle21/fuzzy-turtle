"""Icônes : glyphes vectoriels dessinés à la volée (cohérents sur tous les OS et lisibles
dans les thèmes clair et sombre) + icônes système des fichiers."""
from __future__ import annotations

import os

from PySide6.QtCore import QFileInfo, QPointF, QRectF, QSize, Qt
from PySide6.QtGui import QColor, QFont, QIcon, QPainter, QPainterPath, QPen, QPixmap, QPalette
from PySide6.QtWidgets import QApplication, QFileIconProvider, QStyle

# couleurs d'accent par famille d'action (assez saturées pour rester lisibles en clair et en sombre)
COLORS = {
    "green": "#2E9E6A", "blue": "#2F80ED", "red": "#E5484D", "orange": "#F2994A",
    "purple": "#9B51E0", "teal": "#14A3B8", "gray": None, "yellow": "#D4A72C",
}

GLYPHS = {
    # id : (glyphe, couleur)
    "refresh": ("⟳", "teal"), "copy": ("⧉", "blue"), "move": ("➜", "orange"),
    "delete": ("✕", "red"), "rename": ("✎", "purple"), "batch_rename": ("✎✎", "purple"),
    "compress": ("▣", "yellow"), "extract": ("⇲", "yellow"), "mkdir": ("+", "green"),
    "new_file": ("✚", "green"), "search": ("⌕", "teal"), "sync": ("⇄", "blue"),
    "diff": ("≠", "purple"), "transfers": ("⇅", "blue"), "sites": ("☁", "green"),
    "favorites": ("★", "yellow"), "toggle_hidden": ("◐", "gray"), "swap_panels": ("⇆", "gray"),
    "single_panel": ("▯", "gray"), "view": ("◉", "teal"), "edit": ("✐", "purple"),
    "terminal": (">_", "gray"), "quit": ("⏻", "red"), "help": ("?", "teal"),
    "back": ("‹", "gray"), "forward": ("›", "gray"), "up": ("↑", "gray"), "home": ("⌂", "gray"),
    "palette": ("⌘", "gray"), "settings": ("⚙", "gray"), "about": ("i", "teal"),
    "pause": ("❚❚", "orange"), "resume": ("▶", "green"), "cancel": ("■", "red"),
    "prio_up": ("▲", "gray"), "prio_down": ("▼", "gray"), "log": ("≡", "gray"),
    "select_pattern": ("+*", "green"), "deselect_pattern": ("−*", "red"), "invert": ("◑", "gray"),
    "select_newer": ("⇡", "blue"), "calc_size": ("Σ", "teal"), "test_archive": ("✓", "green"),
    "new_tab": ("+", "gray"), "properties": ("ℹ", "gray"), "drive": ("⛁", "gray"),
    "disconnect": ("⏏", "orange"), "quick_connect": ("⚡", "yellow"), "copy_path": ("⎘", "gray"),
    "reveal": ("◎", "gray"), "clip_copy": ("⎘", "blue"), "clip_cut": ("✂", "orange"),
    "paste": ("⎗", "green"), "paste_move": ("⎗", "orange"), "open": ("↗", "blue"), "same_path": ("⇉", "gray"),
}

_cache: dict = {}


def _fg() -> QColor:
    pal = QApplication.palette()
    return pal.color(QPalette.WindowText)


def glyph_icon(name: str, size: int = 20) -> QIcon:
    glyph, colname = GLYPHS.get(name, ("•", "gray"))
    dark = bool(QApplication.instance() and QApplication.instance().property("fc_dark"))
    key = (name, size, dark)
    if key in _cache:
        return _cache[key]
    col = QColor(COLORS.get(colname) or _fg().name())
    icon = QIcon()
    for scale in (1, 2):
        pm = QPixmap(size * scale, size * scale)
        pm.fill(Qt.transparent)
        pm.setDevicePixelRatio(scale)
        p = QPainter(pm)
        p.setRenderHint(QPainter.Antialiasing)
        p.setRenderHint(QPainter.TextAntialiasing)
        f = QFont()
        f.setBold(True)
        n = len(glyph)
        f.setPixelSize(int(size * (0.95 if n == 1 else 0.68 if n == 2 else 0.55)))
        p.setFont(f)
        p.setPen(col)
        p.drawText(QRectF(0, 0, size, size), Qt.AlignCenter, glyph)
        p.end()
        icon.addPixmap(pm)
    _cache[key] = icon
    return icon


def clear_cache():
    _cache.clear()


# --- icônes de fichiers ---------------------------------------------------------
_provider = None
_ext_icons: dict[str, QIcon] = {}
_dir_icon = None
_file_icon = None
_link_dir_icon = None


def _prov():
    global _provider
    if _provider is None:
        _provider = QFileIconProvider()
    return _provider


def folder_icon() -> QIcon:
    global _dir_icon
    if _dir_icon is None:
        _dir_icon = _prov().icon(QFileIconProvider.Folder)
    return _dir_icon


def generic_file_icon() -> QIcon:
    global _file_icon
    if _file_icon is None:
        _file_icon = _prov().icon(QFileIconProvider.File)
    return _file_icon


def up_icon() -> QIcon:
    return QApplication.style().standardIcon(QStyle.SP_FileDialogToParent)


def entry_icon(entry, local: bool) -> QIcon:
    """Icône système, mise en cache par extension (rapide même sur de très gros dossiers)."""
    if entry.is_dir:
        if local and entry.name.lower().endswith((".app", ".bundle")):
            return _prov().icon(QFileInfo(entry.path))
        return folder_icon()
    ext = entry.ext
    if ext in ("exe", "lnk", "ico", "icns", "url") and local:
        return _prov().icon(QFileInfo(entry.path))
    ic = _ext_icons.get(ext)
    if ic is not None:
        return ic
    if local and os.path.exists(entry.path):
        ic = _prov().icon(QFileInfo(entry.path))
        if ic.isNull():
            ic = generic_file_icon()
        _ext_icons[ext] = ic
        return ic
    return generic_file_icon()


# --- icône de l'application ----------------------------------------------------------
def app_icon() -> QIcon:
    from importlib import resources
    here = os.path.join(os.path.dirname(os.path.dirname(__file__)), "assets")
    for name in ("icon.png", "icon_1024.png"):
        p = os.path.join(here, name)
        if os.path.exists(p):
            return QIcon(p)
    return QIcon(draw_app_icon(256))


def draw_app_icon(size: int = 1024) -> QPixmap:
    """Icône de remplacement « FC » (à remplacer par l'icône officielle dans assets/icon.png)."""
    pm = QPixmap(size, size)
    pm.fill(Qt.transparent)
    p = QPainter(pm)
    p.setRenderHint(QPainter.Antialiasing)
    s = size
    r = QRectF(s * 0.06, s * 0.06, s * 0.88, s * 0.88)
    path = QPainterPath()
    path.addRoundedRect(r, s * 0.2, s * 0.2)
    p.fillPath(path, QColor("#1D2B24"))
    # deux panneaux
    pw = s * 0.34
    for i, col in enumerate(("#2E9E6A", "#F2C94C")):
        x = s * 0.14 + i * (pw + s * 0.04)
        pr = QRectF(x, s * 0.2, pw, s * 0.5)
        pp = QPainterPath()
        pp.addRoundedRect(pr, s * 0.04, s * 0.04)
        p.fillPath(pp, QColor(col).darker(260))
        pen = QPen(QColor(col), s * 0.018)
        p.setPen(pen)
        p.drawPath(pp)
        for k in range(4):
            y = s * 0.28 + k * s * 0.09
            p.drawLine(QPointF(x + s * 0.04, y), QPointF(x + pw - s * (0.06 + 0.05 * (k % 2)), y))
    f = QFont()
    f.setBold(True)
    f.setPixelSize(int(s * 0.13))
    p.setFont(f)
    p.setPen(QColor("#FFFFFF"))
    p.drawText(QRectF(0, s * 0.72, s, s * 0.16), Qt.AlignCenter, "FUZZY")
    p.end()
    return pm
