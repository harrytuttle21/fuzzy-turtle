"""Stockage des mots de passe des sites.

Deux modes (Préférences > Général) :
- « vault » (par défaut) : coffre local propre à l'application, chiffré (Fernet/AES + scrypt) et protégé par
  un mot de passe maître demandé une fois par session ;
- « keyring » : trousseau du système (Trousseau macOS, Gestionnaire d'identifiants Windows, Secret Service Linux).
Si « Mémoriser le mot de passe » est décoché pour un site, rien n'est stocké : il est demandé à la connexion.
"""
from __future__ import annotations

import base64
import json
import os
import threading

SERVICE = "FuzzyCommander"

try:
    import keyring  # type: ignore
    _HAS_KEYRING = True
except Exception:
    keyring = None
    _HAS_KEYRING = False

# Rappel UI : fn(create: bool, retry: bool) -> mot de passe maître ou None
master_prompt = None

_lock = threading.RLock()
_vault_data: dict | None = None
_vault_key: bytes | None = None
_vault_salt: bytes | None = None
_vault_refused = False


def _vault_file():
    from .settings import config_dir
    return config_dir() / "secrets.vault"


def _mode() -> str:
    from .settings import settings
    m = settings().get("password_storage", "vault")
    if m == "keyring" and not _HAS_KEYRING:
        return "vault"
    return m


def _derive(password: str, salt: bytes) -> bytes:
    from cryptography.hazmat.primitives.kdf.scrypt import Scrypt
    kdf = Scrypt(salt=salt, length=32, n=2 ** 15, r=8, p=1)
    return base64.urlsafe_b64encode(kdf.derive(password.encode()))


def is_unlocked() -> bool:
    return _vault_data is not None


def vault_exists() -> bool:
    return _vault_file().exists()


def _unlock() -> bool:
    """Ouvre le coffre (demande le mot de passe maître si besoin)."""
    global _vault_data, _vault_key, _vault_salt, _vault_refused
    with _lock:
        if _vault_data is not None:
            return True
        if _vault_refused or master_prompt is None:
            return False
        from cryptography.fernet import Fernet, InvalidToken
        f = _vault_file()
        if not f.exists():
            pw = master_prompt(True, False)
            if not pw:
                _vault_refused = True
                return False
            _vault_salt = os.urandom(16)
            _vault_key = _derive(pw, _vault_salt)
            _vault_data = {}
            _save_vault()
            return True
        blob = json.loads(f.read_text(encoding="utf-8"))
        salt = base64.b64decode(blob["salt"])
        for attempt in range(3):
            pw = master_prompt(False, attempt > 0)
            if not pw:
                _vault_refused = True
                return False
            key = _derive(pw, salt)
            try:
                data = json.loads(Fernet(key).decrypt(blob["data"].encode()))
            except InvalidToken:
                continue
            _vault_data, _vault_key, _vault_salt = data, key, salt
            return True
        _vault_refused = True
        return False


def _save_vault():
    from cryptography.fernet import Fernet
    token = Fernet(_vault_key).encrypt(json.dumps(_vault_data).encode()).decode()
    p = _vault_file()
    tmp = p.with_suffix(".tmp")
    tmp.write_text(json.dumps({"v": 1, "kdf": "scrypt", "salt": base64.b64encode(_vault_salt).decode(),
                               "data": token}), encoding="utf-8")
    os.replace(tmp, p)
    try:
        os.chmod(p, 0o600)
    except OSError:
        pass


def change_master_password(new_password: str) -> bool:
    global _vault_key, _vault_salt
    with _lock:
        if not _unlock():
            return False
        _vault_salt = os.urandom(16)
        _vault_key = _derive(new_password, _vault_salt)
        _save_vault()
        return True


def lock():
    global _vault_data, _vault_key, _vault_refused
    with _lock:
        _vault_data = None
        _vault_key = None
        _vault_refused = False


def reset_refusal():
    global _vault_refused
    _vault_refused = False


def _set(key: str, value: str | None):
    if _mode() == "keyring":
        try:
            if value:
                keyring.set_password(SERVICE, key, value)
            else:
                try:
                    keyring.delete_password(SERVICE, key)
                except Exception:
                    pass
            return
        except Exception:
            pass
    with _lock:
        if not value and not vault_exists():
            return
        reset_refusal()
        if not _unlock():
            return
        if value:
            _vault_data[key] = value
        else:
            _vault_data.pop(key, None)
        _save_vault()


def _get(key: str) -> str | None:
    if _mode() == "keyring":
        try:
            return keyring.get_password(SERVICE, key)
        except Exception:
            return None
    with _lock:
        if not vault_exists():
            return None
        if not _unlock():
            return None
        return _vault_data.get(key)


def has_keyring() -> bool:
    return _HAS_KEYRING


def backend_name() -> str:
    return _mode()


def get_password(site: dict) -> str | None:
    if not site.get("save_password", True):
        return None
    return _get(f"site:{site.get('id')}:password")


def set_password(site: dict, pwd: str | None):
    _set(f"site:{site.get('id')}:password", pwd)


def get_passphrase(site: dict) -> str | None:
    if not site.get("save_password", True):
        return None
    return _get(f"site:{site.get('id')}:passphrase")


def set_passphrase(site: dict, value: str | None):
    _set(f"site:{site.get('id')}:passphrase", value)


def delete_site(site: dict):
    set_password(site, None)
    set_passphrase(site, None)
