"""Comparaison et synchronisation de dossiers (gauche/droite), tous providers confondus."""
from __future__ import annotations

import hashlib
import zlib
from dataclasses import dataclass

ONLY_LEFT, ONLY_RIGHT, LEFT_NEWER, RIGHT_NEWER, DIFFERENT, EQUAL = (
    "only_left", "only_right", "left_newer", "right_newer", "different", "equal")
# actions
A_NONE, A_TO_RIGHT, A_TO_LEFT, A_DEL_RIGHT, A_DEL_LEFT = "none", "to_right", "to_left", "del_right", "del_left"

MODE_BIDIR, MODE_MIRROR_LR, MODE_MIRROR_RL = "bidir", "mirror_lr", "mirror_rl"


@dataclass
class SyncRow:
    rel: str
    left: object
    right: object
    status: str
    action: str = A_NONE
    is_dir: bool = False


def _hash(provider, path, algo: str, cancel=None) -> str:
    h = hashlib.sha256() if algo == "sha256" else None
    crc = 0
    with provider.open_read(path) as f:
        while True:
            if cancel and cancel():
                raise InterruptedError()
            b = f.read(1 << 20)
            if not b:
                break
            if h:
                h.update(b)
            else:
                crc = zlib.crc32(b, crc)
    return h.hexdigest() if h else f"{crc:08x}"


def compare(lp, lpath, rp, rpath, by_date=True, by_size=True, by_content: str | None = None,
            recursive=True, tolerance=2.0, include_hidden=False, cancel=None, progress=None) -> list[SyncRow]:
    rows: list[SyncRow] = []

    def walk(lsub, rsub, rel):
        if cancel and cancel():
            raise InterruptedError()
        if progress:
            progress(rel or "/")
        le = {e.name: e for e in (lp.list_dir(lsub) if lsub is not None else [])
              if include_hidden or not e.hidden}
        re_ = {e.name: e for e in (rp.list_dir(rsub) if rsub is not None else [])
               if include_hidden or not e.hidden}
        for name in sorted(set(le) | set(re_), key=str.lower):
            l, r = le.get(name), re_.get(name)
            r_rel = f"{rel}/{name}" if rel else name
            is_dir = (l or r).is_dir
            if l and r and l.is_dir != r.is_dir:
                rows.append(SyncRow(r_rel, l, r, DIFFERENT, A_NONE, False))
                continue
            if is_dir:
                if l and not r:
                    rows.append(SyncRow(r_rel, l, None, ONLY_LEFT, A_NONE, True))
                elif r and not l:
                    rows.append(SyncRow(r_rel, None, r, ONLY_RIGHT, A_NONE, True))
                if recursive:
                    walk(l.path if l else None, r.path if r else None, r_rel)
                continue
            if l and not r:
                rows.append(SyncRow(r_rel, l, None, ONLY_LEFT))
            elif r and not l:
                rows.append(SyncRow(r_rel, None, r, ONLY_RIGHT))
            else:
                status = EQUAL
                if by_size and l.size != r.size:
                    status = DIFFERENT
                if by_date and abs(l.mtime - r.mtime) > tolerance:
                    status = LEFT_NEWER if l.mtime > r.mtime else RIGHT_NEWER
                if status == EQUAL and by_content:
                    if l.size != r.size or _hash(lp, l.path, by_content, cancel) != _hash(rp, r.path, by_content, cancel):
                        status = DIFFERENT
                elif status == DIFFERENT and by_date and abs(l.mtime - r.mtime) > tolerance:
                    status = LEFT_NEWER if l.mtime > r.mtime else RIGHT_NEWER
                rows.append(SyncRow(r_rel, l, r, status))

    walk(lpath, rpath, "")
    return rows


def assign_actions(rows: list[SyncRow], mode: str):
    for r in rows:
        r.action = A_NONE
        if mode == MODE_BIDIR:
            if r.status in (ONLY_LEFT, LEFT_NEWER):
                r.action = A_TO_RIGHT
            elif r.status in (ONLY_RIGHT, RIGHT_NEWER):
                r.action = A_TO_LEFT
        elif mode == MODE_MIRROR_LR:
            if r.status in (ONLY_LEFT, LEFT_NEWER, RIGHT_NEWER, DIFFERENT):
                r.action = A_TO_RIGHT
            elif r.status == ONLY_RIGHT:
                r.action = A_DEL_RIGHT
        elif mode == MODE_MIRROR_RL:
            if r.status in (ONLY_RIGHT, LEFT_NEWER, RIGHT_NEWER, DIFFERENT):
                r.action = A_TO_LEFT
            elif r.status == ONLY_LEFT:
                r.action = A_DEL_LEFT
        if r.is_dir and r.action in (A_TO_RIGHT, A_TO_LEFT) and r.status not in (ONLY_LEFT, ONLY_RIGHT):
            r.action = A_NONE


def _copy(sp, spath, dp, dpath, mtime, job):
    with sp.open_read(spath) as fin:
        fout = dp.open_write(dpath)
        try:
            while True:
                if job:
                    job.checkpoint()
                b = fin.read(1 << 19)
                if not b:
                    break
                fout.write(b)
                if job:
                    job.report(job.bytes_done + len(b), current=spath)
        finally:
            fout.close()
    dp.set_mtime(dpath, mtime)


def execute(rows: list[SyncRow], lp, lroot, rp, rroot, job=None):
    def lj(rel):
        p = lroot
        for part in rel.split("/"):
            p = lp.join(p, part)
        return p

    def rj(rel):
        p = rroot
        for part in rel.split("/"):
            p = rp.join(p, part)
        return p

    todo = [r for r in rows if r.action != A_NONE]
    total = sum(((r.left or r.right).size if (r.left or r.right) else 0)
                for r in todo if r.action in (A_TO_RIGHT, A_TO_LEFT))
    if job:
        job.report(0, total)
    errors = []
    # dossiers d'abord (création), suppressions en dernier (les plus profondes d'abord)
    todo.sort(key=lambda r: (r.action in (A_DEL_LEFT, A_DEL_RIGHT), -r.rel.count("/") if r.action.startswith("del") else r.rel.count("/")))
    for r in todo:
        try:
            if r.action == A_TO_RIGHT:
                target = rj(r.rel)
                if r.left.is_dir:
                    rp.makedirs(target)
                else:
                    par = rp.parent(target)
                    if not rp.exists(par):
                        rp.makedirs(par)
                    _copy(lp, r.left.path, rp, target, r.left.mtime, job)
            elif r.action == A_TO_LEFT:
                target = lj(r.rel)
                if r.right.is_dir:
                    lp.makedirs(target)
                else:
                    par = lp.parent(target)
                    if not lp.exists(par):
                        lp.makedirs(par)
                    _copy(rp, r.right.path, lp, target, r.right.mtime, job)
            elif r.action == A_DEL_RIGHT:
                if rp.exists(r.right.path):
                    rp.remove(r.right.path)
            elif r.action == A_DEL_LEFT:
                if lp.exists(r.left.path):
                    lp.remove(r.left.path)
        except Exception as e:
            if job and getattr(job, "_cancel", False):
                raise
            errors.append((r.rel, str(e)))
            if job and job._manager:
                job._manager._log_error(job, r.rel, str(e))
    return errors
