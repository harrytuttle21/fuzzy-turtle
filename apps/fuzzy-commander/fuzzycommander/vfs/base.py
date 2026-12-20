"""Abstraction unifiée FileSystemProvider.

Tous les emplacements (disque local, réseau monté, SFTP, FTP, archives…) exposent la même
interface ; panneaux, favoris, recherche, synchro et gestionnaire de transferts ne
manipulent que cette interface.
"""
from __future__ import annotations

import posixpath
from dataclasses import dataclass, field
from typing import BinaryIO, Iterator


class VfsError(Exception):
    pass


class AuthError(VfsError):
    pass


class TrashError(VfsError):
    pass


@dataclass
class FileEntry:
    name: str
    path: str
    is_dir: bool
    size: int = 0
    mtime: float = 0.0
    mode: str = ""
    is_link: bool = False
    hidden: bool = False
    extra: dict = field(default_factory=dict)

    @property
    def ext(self) -> str:
        if self.is_dir:
            return ""
        n = self.name
        i = n.rfind(".")
        return n[i + 1:].lower() if i > 0 else ""

    @property
    def stem(self) -> str:
        if self.is_dir:
            return self.name
        i = self.name.rfind(".")
        return self.name[:i] if i > 0 else self.name


class FileSystemProvider:
    scheme = "base"
    is_local = False
    writable = True
    can_trash = False

    # --- identité -------------------------------------------------------
    def display_name(self) -> str:
        return self.scheme

    def url(self, path: str) -> str:
        return f"{self.scheme}://{path}"

    def key(self) -> str:
        """Identifiant unique de la connexion (pour le registre)."""
        return self.scheme

    # --- chemins (POSIX par défaut) ----------------------------------------
    def join(self, directory: str, name: str) -> str:
        return posixpath.join(directory, name)

    def parent(self, path: str) -> str:
        p = posixpath.dirname(path.rstrip("/")) or "/"
        return p

    def basename(self, path: str) -> str:
        return posixpath.basename(path.rstrip("/"))

    def normpath(self, path: str) -> str:
        p = posixpath.normpath(path or "/")
        return p if p.startswith("/") else "/" + p

    def is_root(self, path: str) -> bool:
        return self.normpath(path) == "/"

    def home(self) -> str:
        return "/"

    def sep(self) -> str:
        return "/"

    # --- opérations ----------------------------------------------------------
    def list_dir(self, path: str) -> list[FileEntry]:
        raise NotImplementedError

    def stat(self, path: str) -> FileEntry | None:
        raise NotImplementedError

    def exists(self, path: str) -> bool:
        return self.stat(path) is not None

    def mkdir(self, path: str):
        raise VfsError("Lecture seule")

    def makedirs(self, path: str):
        path = self.normpath(path) if not self.is_local else path
        if self.exists(path):
            return
        par = self.parent(path)
        if par and par != path and not self.exists(par):
            self.makedirs(par)
        self.mkdir(path)

    def remove(self, path: str, to_trash: bool = False):
        raise VfsError("Lecture seule")

    def rename(self, src: str, dst: str):
        raise VfsError("Lecture seule")

    def open_read(self, path: str) -> BinaryIO:
        raise NotImplementedError

    def open_write(self, path: str, append: bool = False) -> BinaryIO:
        raise VfsError("Lecture seule")

    def set_mtime(self, path: str, mtime: float):
        pass

    def local_path(self, path: str) -> str | None:
        return None

    def clone(self) -> "FileSystemProvider":
        """Connexion dédiée (pour les transferts en arrière-plan)."""
        return self

    def close(self):
        pass

    # --- utilitaires génériques -----------------------------------------------
    def walk(self, path: str) -> Iterator[tuple[str, list[FileEntry], list[FileEntry]]]:
        try:
            entries = self.list_dir(path)
        except Exception:
            return
        dirs = [e for e in entries if e.is_dir and not e.is_link]
        files = [e for e in entries if not e.is_dir or e.is_link]
        yield path, dirs, files
        for d in dirs:
            yield from self.walk(d.path)

    def tree_size(self, path: str, cancel=None) -> tuple[int, int]:
        """(taille totale, nb fichiers)"""
        total = count = 0
        for _, _, files in self.walk(path):
            if cancel and cancel():
                break
            for f in files:
                total += f.size
                count += 1
        return total, count

    def remove_tree(self, path: str):
        """Suppression récursive générique pour les providers sans rmtree natif."""
        st = self.stat(path)
        if st is None:
            return
        if st.is_dir and not st.is_link:
            for e in self.list_dir(path):
                self.remove_tree(e.path)
            self._rmdir(path)
        else:
            self._unlink(path)

    def _rmdir(self, path: str):
        raise NotImplementedError

    def _unlink(self, path: str):
        raise NotImplementedError


def human_size(n: int) -> str:
    if n is None:
        return ""
    from ..i18n import current_language, tr
    f = float(n)
    units = (tr("B"), tr("KB"), tr("MB"), tr("GB"), tr("TB"))
    for i, unit in enumerate(units):
        if f < 1024 or i == len(units) - 1:
            txt = f"{int(f)} {unit}" if i == 0 else f"{f:.1f} {unit}"
            return txt.replace(".", ",") if current_language() == "fr" else txt
        f /= 1024
    return str(n)
