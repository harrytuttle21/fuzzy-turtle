"""Registre des connexions ouvertes et résolution des URL d'emplacement.

Formats d'URL :
  /chemin/local  ou  C:\\chemin          -> disque local
  sftp://<id-site>/chemin                -> site SFTP (idem ftp://, ftps://, webdav://)
  arc://<chemin-archive>::/chemin/interne -> intérieur d'une archive
"""
from __future__ import annotations

from .base import FileSystemProvider, VfsError
from .local import LOCAL

_open: dict[str, FileSystemProvider] = {"file": LOCAL}

REMOTE_SCHEMES = ("sftp", "ftp", "ftps", "webdav")


def register(p: FileSystemProvider):
    _open[p.key()] = p
    return p


def get(key: str) -> FileSystemProvider | None:
    return _open.get(key)


def unregister(p: FileSystemProvider):
    if _open.get(p.key()) is p and p is not LOCAL:
        del _open[p.key()]
        p.close()


def all_open():
    return list(_open.values())


def parse_url(url: str) -> tuple[str, str, str]:
    """-> (scheme, ident, path)"""
    if url.startswith("arc://"):
        rest = url[6:]
        arc, _, inner = rest.partition("::")
        return "arc", arc, inner or "/"
    for sch in REMOTE_SCHEMES:
        pre = sch + "://"
        if url.startswith(pre):
            rest = url[len(pre):]
            ident, slash, path = rest.partition("/")
            return sch, ident, "/" + path
    return "file", "", url


def resolve(url: str, site_lookup=None, connect=None) -> tuple[FileSystemProvider, str]:
    """Retourne (provider, chemin). `connect(site)` crée une connexion si besoin."""
    scheme, ident, path = parse_url(url)
    if scheme == "file":
        return LOCAL, LOCAL.normpath(path)
    if scheme == "arc":
        p = _open.get(f"arc:{ident}")
        if p is None:
            from .archive import ArchiveProvider
            p = register(ArchiveProvider(ident))
        return p, path
    key = f"{scheme}:{ident}"
    p = _open.get(key)
    if p is None:
        site = site_lookup(ident) if site_lookup else None
        if site is None:
            raise VfsError("Site introuvable dans le gestionnaire de sites")
        if connect is None:
            raise VfsError("Non connecté")
        p = connect(site)
        if p is None:
            raise VfsError("Connexion annulée")
        register(p)
    return p, path
