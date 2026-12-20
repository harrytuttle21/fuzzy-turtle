"""Recherche avancée multi-critères (nom/motif/regex, dates, tailles, contenu, intérieur des archives)."""
from __future__ import annotations

import fnmatch
import re
from dataclasses import dataclass

from ..vfs.archive import ArchiveProvider, is_archive


@dataclass
class SearchCriteria:
    pattern: str = "*"
    regex: bool = False
    case_sensitive: bool = False
    content: str = ""
    content_regex: bool = False
    min_size: int | None = None
    max_size: int | None = None
    after: float | None = None
    before: float | None = None
    include_dirs: bool = True
    include_hidden: bool = False
    in_archives: bool = False
    max_depth: int = 64


@dataclass
class SearchHit:
    provider: object
    entry: object
    location: str      # dossier parent (affichage)
    url: str           # URL du dossier parent (pour y aller)
    line: str = ""


def _name_matcher(c: SearchCriteria):
    flags = 0 if c.case_sensitive else re.IGNORECASE
    if c.regex:
        rx = re.compile(c.pattern or ".*", flags)
        return lambda n: rx.search(n) is not None
    pats = [p.strip() for p in (c.pattern or "*").split(";") if p.strip()] or ["*"]
    rxs = [re.compile(fnmatch.translate(p if any(ch in p for ch in "*?[") else f"*{p}*"), flags) for p in pats]
    return lambda n: any(r.match(n) for r in rxs)


def _content_matcher(c: SearchCriteria):
    if not c.content:
        return None
    flags = 0 if c.case_sensitive else re.IGNORECASE
    rx = re.compile(c.content if c.content_regex else re.escape(c.content), flags)
    return rx


def _grep(provider, path, rx, cancel) -> str | None:
    try:
        with provider.open_read(path) as f:
            tail = ""
            read = 0
            while True:
                if cancel and cancel():
                    return None
                b = f.read(1 << 20)
                if not b:
                    return None
                read += len(b)
                if b"\x00" in b[:4096] and read <= (1 << 20):
                    # binaire : on tente quand même en latin-1 mais sans afficher la ligne
                    text = b.decode("latin-1", "ignore")
                    if rx.search(text):
                        return "(binaire)"
                    continue
                text = tail + b.decode("utf-8", "ignore")
                m = rx.search(text)
                if m:
                    s = text.rfind("\n", 0, m.start()) + 1
                    e = text.find("\n", m.end())
                    return text[s: e if e >= 0 else None].strip()[:200]
                tail = text[-1000:]
                if read > 200 * (1 << 20):
                    return None
    except Exception:
        return None


def search(provider, root: str, c: SearchCriteria, on_hit, cancel=None, on_dir=None):
    name_ok = _name_matcher(c)
    content_rx = _content_matcher(c)

    def matches(e) -> tuple[bool, str]:
        if not c.include_hidden and e.hidden:
            return False, ""
        if e.is_dir and (not c.include_dirs or content_rx):
            return (name_ok(e.name) and not content_rx), ""
        if not name_ok(e.name):
            return False, ""
        if not e.is_dir:
            if c.min_size is not None and e.size < c.min_size:
                return False, ""
            if c.max_size is not None and e.size > c.max_size:
                return False, ""
        if c.after is not None and e.mtime < c.after:
            return False, ""
        if c.before is not None and e.mtime > c.before:
            return False, ""
        return True, ""

    def walk(p, path, depth, url_fn):
        if cancel and cancel():
            return
        if on_dir:
            on_dir(path)
        try:
            entries = p.list_dir(path)
        except Exception:
            return
        for e in entries:
            if cancel and cancel():
                return
            ok, _ = matches(e)
            if ok:
                line = ""
                if content_rx and not e.is_dir:
                    line = _grep(p, e.path, content_rx, cancel)
                    ok = line is not None
                if ok:
                    on_hit(SearchHit(p, e, path, url_fn(path), line or ""))
            if e.is_dir and not e.is_link and depth < c.max_depth:
                if c.include_hidden or not e.hidden:
                    walk(p, e.path, depth + 1, url_fn)
            elif c.in_archives and not e.is_dir and is_archive(e.name) and p.is_local:
                try:
                    ap = ArchiveProvider(e.path)
                except Exception:
                    continue
                walk(ap, "/", depth + 1, ap.url)

    walk(provider, root, 0, provider.url)
