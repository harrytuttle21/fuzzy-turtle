"""Réglages persistants (JSON dans le dossier de configuration de l'utilisateur)."""
from __future__ import annotations

import copy
import json
import os
import sys
from pathlib import Path

DEFAULT_FKEYS = {
    "F1": {"type": "internal", "command": "help"},
    "F2": {"type": "internal", "command": "rename"},
    "F3": {"type": "internal", "command": "view"},
    "F4": {"type": "internal", "command": "edit"},
    "F5": {"type": "internal", "command": "copy"},
    "F6": {"type": "internal", "command": "move"},
    "F7": {"type": "internal", "command": "mkdir"},
    "F8": {"type": "internal", "command": "delete"},
    "F9": {"type": "internal", "command": "terminal"},
    "F10": {"type": "internal", "command": "quit"},
}

DEFAULT_TOOLBAR = [
    "refresh", "|", "copy", "move", "delete", "rename", "batch_rename", "|",
    "compress", "extract", "|", "mkdir", "new_file", "|",
    "search", "sync", "diff", "|", "transfers", "sites", "favorites",
    "|", "toggle_hidden", "swap_panels", "single_panel",
]

DEFAULTS = {
    "theme": "system",            # system | dark | light
    "language": "auto",           # auto | fr | en
    "show_hidden": False,
    "dirs_first": True,
    "delete_to_trash": True,
    "confirm_delete": True,
    "confirm_copy": True,
    "space_moves_down": True,
    "space_calc_dir_size": True,
    "right_click_selects": False,
    "auto_refresh": True,
    "network_timeout": 15,
    "text_wrap": True,
    "external_editor": "",
    "external_terminal": "",
    "speed_limit_kbps": 0,
    "fkeys": DEFAULT_FKEYS,
    "toolbar": DEFAULT_TOOLBAR,
    "favorites": [],              # [{"name":..., "url":...}]
    "sites": [],                  # gestionnaire de sites SFTP/FTP
    "session": {},                # onglets + chemins + vues
    "window": {},
    "single_panel": False,
    "password_storage": "vault",  # vault (coffre local chiffré) | keyring (trousseau système)
    "max_concurrent": 2,
    "compress_dest": "opposite",  # destination par défaut de la compression : current | opposite
    "extract_dest": "opposite",   # destination par défaut de la décompression : current | opposite
}


def config_dir() -> Path:
    if sys.platform == "darwin":
        base = Path.home() / "Library" / "Application Support"
    elif os.name == "nt":
        base = Path(os.environ.get("APPDATA", Path.home() / "AppData" / "Roaming"))
    else:
        base = Path(os.environ.get("XDG_CONFIG_HOME", Path.home() / ".config"))
    d = base / "FuzzyCommander"
    d.mkdir(parents=True, exist_ok=True)
    return d


class Settings:
    def __init__(self, path: Path | None = None):
        self.path = path or (config_dir() / "settings.json")
        self.data = copy.deepcopy(DEFAULTS)
        self.load()

    def load(self):
        try:
            with open(self.path, "r", encoding="utf-8") as f:
                stored = json.load(f)
            for k, v in stored.items():
                self.data[k] = v
            # compléter les F-keys manquantes
            fk = copy.deepcopy(DEFAULT_FKEYS)
            fk.update(self.data.get("fkeys") or {})
            self.data["fkeys"] = fk
        except FileNotFoundError:
            pass
        except Exception as e:  # fichier corrompu : on garde les défauts
            print("Réglages illisibles, valeurs par défaut utilisées :", e)

    def save(self):
        tmp = self.path.with_suffix(".tmp")
        with open(tmp, "w", encoding="utf-8") as f:
            json.dump(self.data, f, indent=2, ensure_ascii=False)
        os.replace(tmp, self.path)

    def get(self, key, default=None):
        return self.data.get(key, DEFAULTS.get(key, default))

    def set(self, key, value):
        self.data[key] = value

    def __getitem__(self, key):
        return self.get(key)

    def __setitem__(self, key, value):
        self.set(key, value)


_settings: Settings | None = None


def settings() -> Settings:
    global _settings
    if _settings is None:
        _settings = Settings()
    return _settings
