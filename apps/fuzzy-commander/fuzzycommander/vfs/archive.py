"""Navigation en lecture seule dans les archives (.zip, .7z, .tar, .tar.gz, .tar.bz2, .tar.xz)
sans extraction préalable."""
from __future__ import annotations

import io
import os
import posixpath
import shutil
import tarfile
import tempfile
import time
import zipfile

from .base import FileEntry, FileSystemProvider, VfsError

ARCHIVE_EXTS = (".zip", ".7z", ".tar", ".tar.gz", ".tgz", ".tar.bz2", ".tbz2", ".tar.xz", ".txz", ".jar", ".cbz")


def is_archive(name: str) -> bool:
    n = name.lower()
    return n.endswith(ARCHIVE_EXTS)


def archive_kind(name: str) -> str | None:
    n = name.lower()
    if n.endswith((".zip", ".jar", ".cbz")):
        return "zip"
    if n.endswith(".7z"):
        return "7z"
    if n.endswith((".tar", ".tar.gz", ".tgz", ".tar.bz2", ".tbz2", ".tar.xz", ".txz")):
        return "tar"
    return None


class ArchiveProvider(FileSystemProvider):
    scheme = "arc"
    writable = False

    def __init__(self, archive_path: str, password: str | None = None):
        self.archive_path = archive_path
        self.kind = archive_kind(archive_path)
        self.password = password
        self._entries: dict[str, FileEntry] = {}
        self._children: dict[str, list[str]] = {"/": []}
        self._tmp = None
        self._index()

    def key(self):
        return f"arc:{self.archive_path}"

    def display_name(self):
        return os.path.basename(self.archive_path)

    def url(self, path):
        return f"arc://{self.archive_path}::{path}"

    def _add(self, inner: str, is_dir: bool, size: int, mtime: float):
        inner = "/" + inner.strip("/")
        if inner == "/":
            return
        # créer les dossiers parents implicites
        parts = inner.strip("/").split("/")
        cur = ""
        for i, part in enumerate(parts):
            parent = cur or "/"
            cur = cur + "/" + part
            last = i == len(parts) - 1
            if cur not in self._entries:
                d = (not last) or is_dir
                self._entries[cur] = FileEntry(part, cur, d, 0 if d else size, mtime, "", False, part.startswith("."))
                self._children.setdefault(parent, []).append(cur)
                if d:
                    self._children.setdefault(cur, [])
            elif last:
                e = self._entries[cur]
                e.size, e.mtime = (0 if is_dir else size), mtime or e.mtime

    def _index(self):
        p = self.archive_path
        try:
            if self.kind == "zip":
                with zipfile.ZipFile(p) as z:
                    for i in z.infolist():
                        mt = time.mktime(i.date_time + (0, 0, -1)) if i.date_time[0] >= 1980 else 0
                        self._add(i.filename, i.is_dir(), i.file_size, mt)
            elif self.kind == "7z":
                import py7zr
                with py7zr.SevenZipFile(p, "r", password=self.password) as z:
                    for i in z.list():
                        mt = i.creationtime.timestamp() if getattr(i, "creationtime", None) else 0
                        self._add(i.filename, i.is_directory, i.uncompressed or 0, mt)
            elif self.kind == "tar":
                with tarfile.open(p) as t:
                    for m in t.getmembers():
                        self._add(m.name, m.isdir(), m.size, m.mtime)
            else:
                raise VfsError("Format d'archive non pris en charge")
        except VfsError:
            raise
        except Exception as e:
            raise VfsError(f"Archive illisible : {e}") from e

    def list_dir(self, path):
        path = "/" + path.strip("/")
        if path != "/" and path not in self._children:
            raise VfsError(f"Introuvable : {path}")
        return [self._entries[c] for c in self._children.get(path, [])]

    def stat(self, path):
        path = "/" + path.strip("/")
        if path == "/":
            return FileEntry(self.display_name(), "/", True)
        return self._entries.get(path)

    def _extract_7z(self, inner: str) -> str:
        import py7zr
        if self._tmp is None:
            self._tmp = tempfile.mkdtemp(prefix="fc7z_")
        target = os.path.join(self._tmp, inner.strip("/"))
        if not os.path.exists(target):
            with py7zr.SevenZipFile(self.archive_path, "r", password=self.password) as z:
                z.extract(path=self._tmp, targets=[inner.strip("/")])
        return target

    def open_read(self, path, offset: int = 0):
        inner = path.strip("/")
        if self.kind == "zip":
            z = zipfile.ZipFile(self.archive_path)
            data = z.read(inner, pwd=self.password.encode() if self.password else None)
            z.close()
            f = io.BytesIO(data)
        elif self.kind == "tar":
            t = tarfile.open(self.archive_path)
            m = t.extractfile(inner)
            if m is None:
                raise VfsError("Pas un fichier")
            f = io.BytesIO(m.read())
            t.close()
        else:
            f = open(self._extract_7z(inner), "rb")
        if offset:
            f.seek(offset)
        return f

    def close(self):
        if self._tmp:
            shutil.rmtree(self._tmp, ignore_errors=True)
            self._tmp = None
