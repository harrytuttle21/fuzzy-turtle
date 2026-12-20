"""Compression / décompression / test d'intégrité (fichiers locaux).

Écriture : .zip, .7z, .tar.gz, .tar.xz, .tar.bz2, .tar
Lecture  : .zip, .7z, .tar*, .rar (si le module `rarfile` + l'outil unrar/unar sont installés)
"""
from __future__ import annotations

import os
import tarfile
import zipfile

WRITE_FORMATS = ["zip", "7z", "tar.gz", "tar.xz", "tar.bz2", "tar"]


def _iter_files(paths):
    """-> (chemin absolu, nom dans l'archive) ; dossiers inclus."""
    for p in paths:
        p = os.path.abspath(p)
        base = os.path.dirname(p)
        if os.path.isdir(p) and not os.path.islink(p):
            yield p, os.path.relpath(p, base), True
            for root, dirs, files in os.walk(p):
                dirs.sort()
                for d in dirs:
                    full = os.path.join(root, d)
                    yield full, os.path.relpath(full, base), True
                for f in sorted(files):
                    full = os.path.join(root, f)
                    yield full, os.path.relpath(full, base), False
        else:
            yield p, os.path.basename(p), False


def total_size(paths) -> int:
    t = 0
    for full, _, is_dir in _iter_files(paths):
        if not is_dir:
            try:
                t += os.path.getsize(full)
            except OSError:
                pass
    return t


def compress(paths: list[str], dest: str, fmt: str, level: int = 6, job=None, password: str | None = None):
    total = total_size(paths)
    done = 0
    if job:
        job.report(0, total)
    if fmt == "zip":
        with zipfile.ZipFile(dest, "w", compression=zipfile.ZIP_DEFLATED if level > 0 else zipfile.ZIP_STORED,
                             compresslevel=max(0, min(9, level)) if level > 0 else None) as z:
            for full, arc, is_dir in _iter_files(paths):
                if is_dir:
                    z.write(full, arc + "/")
                    continue
                z.write(full, arc)
                done += os.path.getsize(full)
                if job:
                    job.report(done, current=arc)
    elif fmt == "7z":
        import py7zr
        filters = [{"id": py7zr.FILTER_LZMA2, "preset": max(0, min(9, level))}]
        with py7zr.SevenZipFile(dest, "w", filters=filters, password=password or None) as z:
            for full, arc, is_dir in _iter_files(paths):
                z.write(full, arc)
                if is_dir:
                    continue
                done += os.path.getsize(full)
                if job:
                    job.report(done, current=arc)
    elif fmt.startswith("tar"):
        mode = {"tar": "w", "tar.gz": "w:gz", "tar.xz": "w:xz", "tar.bz2": "w:bz2"}[fmt]
        kw = {}
        if mode in ("w:gz", "w:bz2"):
            kw["compresslevel"] = max(1, min(9, level or 1))
        elif mode == "w:xz":
            kw["preset"] = max(0, min(9, level))
        with tarfile.open(dest, mode, **kw) as t:
            for full, arc, is_dir in _iter_files(paths):
                t.add(full, arc, recursive=False)
                if not is_dir:
                    done += os.path.getsize(full)
                    if job:
                        job.report(done, current=arc)
    else:
        raise ValueError(f"Format non pris en charge : {fmt}")
    if job:
        job.report(total, total)


def _kind(path: str) -> str | None:
    n = path.lower()
    if n.endswith((".zip", ".jar", ".cbz")):
        return "zip"
    if n.endswith(".7z"):
        return "7z"
    if n.endswith((".tar", ".tar.gz", ".tgz", ".tar.bz2", ".tbz2", ".tar.xz", ".txz")):
        return "tar"
    if n.endswith((".rar", ".cbr")):
        return "rar"
    return None


def can_extract(path: str) -> bool:
    return _kind(path) is not None


def _safe_target(dest: str, name: str) -> str:
    target = os.path.abspath(os.path.join(dest, name))
    if not target.startswith(os.path.abspath(dest) + os.sep) and target != os.path.abspath(dest):
        raise ValueError(f"Chemin dangereux dans l'archive : {name}")
    return target


def extract(archive: str, dest: str, job=None, password: str | None = None):
    os.makedirs(dest, exist_ok=True)
    k = _kind(archive)
    if k == "zip":
        with zipfile.ZipFile(archive) as z:
            infos = z.infolist()
            total = sum(i.file_size for i in infos)
            done = 0
            if job:
                job.report(0, total)
            for i in infos:
                _safe_target(dest, i.filename)
                z.extract(i, dest, pwd=password.encode() if password else None)
                done += i.file_size
                if job:
                    job.report(done, current=i.filename)
    elif k == "7z":
        import py7zr
        with py7zr.SevenZipFile(archive, "r", password=password or None) as z:
            names = z.getnames()
            for n in names:
                _safe_target(dest, n)
            if job:
                job.report(0, os.path.getsize(archive), current=os.path.basename(archive))
            z.extractall(path=dest)
            if job:
                job.report(os.path.getsize(archive))
    elif k == "tar":
        with tarfile.open(archive) as t:
            members = t.getmembers()
            total = sum(m.size for m in members)
            done = 0
            if job:
                job.report(0, total)
            for m in members:
                _safe_target(dest, m.name)
                if m.issym() or m.islnk():
                    _safe_target(dest, os.path.join(os.path.dirname(m.name), m.linkname))
                try:
                    t.extract(m, dest, filter="data")
                except TypeError:
                    t.extract(m, dest)
                done += m.size
                if job:
                    job.report(done, current=m.name)
    elif k == "rar":
        try:
            import rarfile  # type: ignore
        except ImportError as e:
            raise RuntimeError("Extraction RAR : installez le module « rarfile » et l'outil unrar ou unar.") from e
        with rarfile.RarFile(archive) as r:
            for n in r.namelist():
                _safe_target(dest, n)
            r.extractall(dest, pwd=password)
    else:
        raise ValueError("Format d'archive non reconnu")


def test_archive(archive: str, password: str | None = None) -> tuple[bool, str]:
    k = _kind(archive)
    try:
        if k == "zip":
            with zipfile.ZipFile(archive) as z:
                if password:
                    z.setpassword(password.encode())
                bad = z.testzip()
                return (bad is None, "OK" if bad is None else f"Fichier corrompu : {bad}")
        if k == "7z":
            import py7zr
            with py7zr.SevenZipFile(archive, "r", password=password or None) as z:
                ok = z.testzip()
                return (ok is None, "OK" if ok is None else f"Fichier corrompu : {ok}")
        if k == "tar":
            with tarfile.open(archive) as t:
                for m in t.getmembers():
                    if m.isfile():
                        f = t.extractfile(m)
                        while f and f.read(1 << 20):
                            pass
            return True, "OK"
        if k == "rar":
            import rarfile  # type: ignore
            with rarfile.RarFile(archive) as r:
                r.testrar()
            return True, "OK"
    except Exception as e:
        return False, str(e)
    return False, "Format non reconnu"


def default_extract_dir(archive: str) -> str:
    base = os.path.basename(archive)
    for ext in (".tar.gz", ".tar.xz", ".tar.bz2", ".tgz", ".txz", ".tbz2", ".zip", ".7z", ".tar", ".rar"):
        if base.lower().endswith(ext):
            return base[: -len(ext)]
    return base + "_extrait"
