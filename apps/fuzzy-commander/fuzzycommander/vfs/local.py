"""Disques locaux et partages réseau montés (SMB/NFS/AFP… via le système)."""
from __future__ import annotations

import os
import shutil
import stat as st
import sys

from .base import FileEntry, FileSystemProvider, TrashError, VfsError


def _mode_str(mode: int) -> str:
    try:
        return st.filemode(mode)
    except Exception:
        return ""


def _is_hidden(name: str, s: os.stat_result) -> bool:
    if name.startswith("."):
        return True
    if os.name == "nt":
        attrs = getattr(s, "st_file_attributes", 0)
        return bool(attrs & 2)  # FILE_ATTRIBUTE_HIDDEN
    flags = getattr(s, "st_flags", 0)
    return bool(flags & getattr(st, "UF_HIDDEN", 0x8000)) if sys.platform == "darwin" else False


class LocalProvider(FileSystemProvider):
    scheme = "file"
    is_local = True
    can_trash = True

    def display_name(self):
        return "Local"

    def url(self, path):
        return path

    def key(self):
        return "file"

    # chemins natifs
    def join(self, directory, name):
        return os.path.join(directory, name)

    def parent(self, path):
        p = os.path.dirname(path.rstrip("\\/") or path)
        return p or path

    def basename(self, path):
        return os.path.basename(path.rstrip("\\/")) or path

    def normpath(self, path):
        return os.path.abspath(os.path.expanduser(path or self.home()))

    def is_root(self, path):
        p = os.path.abspath(path)
        return os.path.dirname(p) == p

    def home(self):
        return os.path.expanduser("~")

    def sep(self):
        return os.sep

    def _entry(self, path: str, name: str | None = None) -> FileEntry:
        name = name or self.basename(path)
        ls = os.lstat(path)
        is_link = st.S_ISLNK(ls.st_mode)
        s = ls
        if is_link:
            try:
                s = os.stat(path)
            except OSError:
                pass
        is_dir = st.S_ISDIR(s.st_mode)
        return FileEntry(
            name=name, path=path, is_dir=is_dir,
            size=0 if is_dir else s.st_size, mtime=s.st_mtime,
            mode=_mode_str(ls.st_mode), is_link=is_link, hidden=_is_hidden(name, ls),
        )

    def list_dir(self, path):
        out = []
        try:
            with os.scandir(path) as it:
                for de in it:
                    try:
                        out.append(self._entry(de.path, de.name))
                    except OSError:
                        out.append(FileEntry(de.name, de.path, False, hidden=de.name.startswith(".")))
        except PermissionError as e:
            raise VfsError(f"Accès refusé : {path}") from e
        except FileNotFoundError as e:
            raise VfsError(f"Introuvable : {path}") from e
        except OSError as e:
            raise VfsError(str(e)) from e
        return out

    def stat(self, path):
        try:
            return self._entry(path)
        except OSError:
            return None

    def exists(self, path):
        return os.path.lexists(path)

    def mkdir(self, path):
        os.mkdir(path)

    def makedirs(self, path):
        os.makedirs(path, exist_ok=True)

    def remove(self, path, to_trash=False):
        if to_trash:
            from PySide6.QtCore import QFile
            res = QFile.moveToTrash(path)
            ok = res[0] if isinstance(res, tuple) else bool(res)
            if ok:
                return
            # pas de corbeille (ex. partage réseau) : on signale
            raise TrashError(path)
        if os.path.islink(path) or not os.path.isdir(path):
            os.remove(path)
        else:
            shutil.rmtree(path)

    def rename(self, src, dst):
        os.rename(src, dst)

    def open_read(self, path):
        return open(path, "rb")

    def open_write(self, path, append=False):
        return open(path, "ab" if append else "wb")

    def set_mtime(self, path, mtime):
        try:
            os.utime(path, (mtime, mtime))
        except OSError:
            pass

    def local_path(self, path):
        return path

    def tree_size(self, path, cancel=None):
        total = count = 0
        for root, dirs, files in os.walk(path):
            if cancel and cancel():
                break
            for f in files:
                try:
                    total += os.lstat(os.path.join(root, f)).st_size
                    count += 1
                except OSError:
                    pass
        return total, count


LOCAL = LocalProvider()
