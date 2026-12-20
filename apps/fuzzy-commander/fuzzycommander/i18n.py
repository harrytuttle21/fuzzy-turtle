"""Traductions. Les chaînes source sont en anglais ; chaque langue fournit un dictionnaire.

Ajouter une langue : créer un dictionnaire dans translations.py et l'ajouter à LANGUAGES.
"""
from __future__ import annotations

import locale

from .translations import LANGUAGES  # {"fr": {...}, "en": {}}

LANGUAGE_NAMES = {"auto": "Auto (système)", "fr": "Français", "en": "English"}

_current = "en"


def detect_system_language() -> str:
    try:
        from PySide6.QtCore import QLocale
        code = QLocale.system().name()[:2]
    except Exception:
        code = (locale.getlocale()[0] or "en")[:2]
    return code if code in LANGUAGES else "en"


def set_language(code: str):
    global _current
    if code == "auto" or code not in LANGUAGES:
        code = detect_system_language()
    _current = code


def current_language() -> str:
    return _current


def tr(text: str, **kwargs) -> str:
    out = LANGUAGES.get(_current, {}).get(text, text)
    if kwargs:
        try:
            out = out.format(**kwargs)
        except Exception:
            pass
    return out
