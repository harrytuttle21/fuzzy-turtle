"""Thèmes d'apparence : Système (suit l'OS), Sombre, Clair."""
from __future__ import annotations

from PySide6.QtCore import Qt
from PySide6.QtGui import QColor, QPalette, QGuiApplication
from PySide6.QtWidgets import QApplication, QStyleFactory

ACCENT = QColor("#2E9E6A")   # vert « tortue » Fuzzy Turtle

_native_style = None


def _palette(dark: bool) -> QPalette:
    p = QPalette()
    if dark:
        base, alt, window, text = "#1E1F22", "#26282C", "#2B2D31", "#E6E6E6"
        button, disabled, tip_bg = "#33363B", "#7A7D83", "#3A3D42"
    else:
        base, alt, window, text = "#FFFFFF", "#F3F5F7", "#ECEEF1", "#1B1C1E"
        button, disabled, tip_bg = "#E3E6EA", "#9A9DA3", "#FFFBE6"
    c = QColor
    for group in (QPalette.Active, QPalette.Inactive):
        p.setColor(group, QPalette.Window, c(window))
        p.setColor(group, QPalette.WindowText, c(text))
        p.setColor(group, QPalette.Base, c(base))
        p.setColor(group, QPalette.AlternateBase, c(alt))
        p.setColor(group, QPalette.Text, c(text))
        p.setColor(group, QPalette.Button, c(button))
        p.setColor(group, QPalette.ButtonText, c(text))
        p.setColor(group, QPalette.ToolTipBase, c(tip_bg))
        p.setColor(group, QPalette.ToolTipText, c(text))
        p.setColor(group, QPalette.PlaceholderText, c(disabled))
        p.setColor(group, QPalette.BrightText, c("#FF5555"))
        p.setColor(group, QPalette.Link, c("#4EA1FF" if dark else "#1565C0"))
    # surlignage toujours contrasté (texte blanc sur accent)
    p.setColor(QPalette.Active, QPalette.Highlight, ACCENT)
    p.setColor(QPalette.Active, QPalette.HighlightedText, c("#FFFFFF"))
    p.setColor(QPalette.Inactive, QPalette.Highlight, c("#3D5A4C" if dark else "#BFE3D1"))
    p.setColor(QPalette.Inactive, QPalette.HighlightedText, c("#FFFFFF" if dark else "#1B1C1E"))
    for role in (QPalette.WindowText, QPalette.Text, QPalette.ButtonText):
        p.setColor(QPalette.Disabled, role, c(disabled))
    p.setColor(QPalette.Disabled, QPalette.Base, c(window))
    p.setColor(QPalette.Disabled, QPalette.Window, c(window))
    p.setColor(QPalette.Disabled, QPalette.Button, c(button))
    return p


def system_is_dark() -> bool:
    try:
        return QGuiApplication.styleHints().colorScheme() == Qt.ColorScheme.Dark
    except Exception:
        pal = QApplication.palette()
        return pal.color(QPalette.Window).lightness() < 128


def is_dark(theme: str) -> bool:
    if theme == "dark":
        return True
    if theme == "light":
        return False
    return system_is_dark()


def apply_theme(app: QApplication, theme: str):
    global _native_style
    if _native_style is None:
        _native_style = app.style().name()
    hints = QGuiApplication.styleHints()
    if theme == "system":
        try:
            hints.unsetColorScheme()
        except Exception:
            pass
        app.setStyle(QStyleFactory.create(_native_style) or _native_style)
        dark = system_is_dark()
        # Le style natif macOS suit le système ; ailleurs on force une palette cohérente.
        if _native_style.lower() == "macos":
            app.setPalette(app.style().standardPalette())
        else:
            app.setStyle("Fusion")
            app.setPalette(_palette(dark))
    else:
        dark = theme == "dark"
        try:
            hints.setColorScheme(Qt.ColorScheme.Dark if dark else Qt.ColorScheme.Light)
        except Exception:
            pass
        app.setStyle("Fusion")
        app.setPalette(_palette(dark))
    app.setProperty("fc_dark", is_dark(theme))
