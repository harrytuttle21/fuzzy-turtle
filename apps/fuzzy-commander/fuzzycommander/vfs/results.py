"""Provider virtuel « résultats de recherche » : les résultats s'affichent dans un panneau et toutes les
opérations (copier, supprimer, voir…) sont déléguées au provider d'origine de chaque fichier."""
from __future__ import annotations

import itertools

from .base import FileEntry, FileSystemProvider, VfsError

_n = itertools.count(1)


class ResultsProvider(FileSystemProvider):
    scheme = "results"
    writable = False

    def __init__(self, hits):
        self.id = next(_n)
        self.hits = hits
        self._by_path = {}
        self._entries = []
        names = {}
        for h in hits:
            e = h.entry
            disp = f"{e.name}"
            names[disp] = names.get(disp, 0) + 1
        for h in hits:
            e = h.entry
            key = f"{h.provider.key()}|{e.path}"
            name = e.name if names[e.name] == 1 else f"{e.name}  ⟨{h.location}⟩"
            fe = FileEntry(name, key, e.is_dir, e.size, e.mtime, e.mode, e.is_link, e.hidden,
                           {"real": e, "provider": h.provider, "location": h.location})
            self._by_path[key] = (h.provider, e.path)
            self._entries.append(fe)

    def key(self):
        return f"results:{self.id}"

    def display_name(self):
        from ..i18n import tr
        return tr("Search results")

    def url(self, path):
        return f"results://{self.id}"

    def is_root(self, path):
        return path == "/"

    def parent(self, path):
        return "/"

    def basename(self, path):
        t = self._by_path.get(path)
        return t[0].basename(t[1]) if t else "/"

    def real(self, path):
        """-> (provider, chemin réel)"""
        t = self._by_path.get(path)
        if t is None:
            raise VfsError("Résultat introuvable")
        return t

    def list_dir(self, path):
        return list(self._entries)

    def stat(self, path):
        if path == "/":
            return FileEntry("/", "/", True)
        try:
            p, rp = self.real(path)
        except VfsError:
            return None
        return p.stat(rp)

    def open_read(self, path, offset: int = 0):
        p, rp = self.real(path)
        f = p.open_read(rp)
        if offset:
            f.seek(offset)
        return f

    def remove(self, path, to_trash=False):
        p, rp = self.real(path)
        p.remove(rp, to_trash)
        self._entries = [e for e in self._entries if e.path != path]

    def local_path(self, path):
        p, rp = self.real(path)
        return p.local_path(rp)
