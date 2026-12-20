"""Gestionnaire de transferts : sous-système autonome et non bloquant.

- file d'attente avec priorités (haute/normale/basse) et réordonnancement ;
- exécution en arrière-plan (threads), N transferts simultanés ;
- pause / reprise / annulation, limitation de débit en direct ;
- résolution des conflits (écraser, ignorer, renommer, écraser si plus récent, appliquer à tous) ;
- journal d'erreurs (réessayer, ignorer, ignorer tout) avec reprise des fichiers partiels.
"""
from __future__ import annotations

import itertools
import threading
import time
import traceback
from dataclasses import dataclass, field

from PySide6.QtCore import QObject, Signal

from ..vfs.base import FileEntry, FileSystemProvider, TrashError, VfsError

CHUNK = 1024 * 512

PRIO_HIGH, PRIO_NORMAL, PRIO_LOW = 0, 1, 2

# états
QUEUED, PREPARING, RUNNING, PAUSED, DONE, FAILED, CANCELLED = (
    "queued", "preparing", "running", "paused", "done", "failed", "cancelled")

# réponses aux conflits
OVERWRITE, SKIP, RENAME, OVERWRITE_OLDER, CANCEL = "overwrite", "skip", "rename", "overwrite_older", "cancel"
# réponses aux erreurs
RETRY, IGNORE, IGNORE_ALL = "retry", "ignore", "ignore_all"

_ids = itertools.count(1)


class JobCancelled(Exception):
    pass


@dataclass
class TransferItem:
    src: str
    dst: str
    size: int
    is_dir: bool
    mtime: float = 0.0
    rel: str = ""


@dataclass
class ErrorRecord:
    when: float
    job_id: int
    path: str
    message: str

    def line(self):
        return f"{time.strftime('%Y-%m-%d %H:%M:%S', time.localtime(self.when))}\t#{self.job_id}\t{self.path}\t{self.message}"


@dataclass
class Job:
    op: str                                   # copy | move | delete | task
    sources: list = field(default_factory=list)  # [(provider, path)]
    dst_provider: FileSystemProvider | None = None
    dst_dir: str = ""
    dst_names: dict = field(default_factory=dict)  # src_path -> nom cible (renommage à la copie)
    priority: int = PRIO_NORMAL
    title: str = ""
    to_trash: bool = False
    task_fn: object = None                     # pour op="task" : fn(job) ; utiliser job.report()
    conflict_policy: str | None = None
    preserve_mtime: bool = True
    speed_limit: int = 0                       # octets/s, 0 = illimité

    id: int = field(default_factory=lambda: next(_ids))
    order: int = 0
    state: str = QUEUED
    bytes_total: int = 0
    bytes_done: int = 0
    files_total: int = 0
    files_done: int = 0
    current: str = ""
    current_size: int = 0
    current_done: int = 0
    speed: float = 0.0
    started: float = 0.0
    finished: float = 0.0
    errors: list = field(default_factory=list)
    error_policy: str | None = None
    message: str = ""

    def __post_init__(self):
        self._run = threading.Event()
        self._run.set()
        self._cancel = False
        self._answer = None
        self._answer_ev = threading.Event()
        self._speed_samples = []
        self._manager = None
        self._not_moved = set()   # sources ignorées/échouées : à ne pas supprimer (déplacement)

    # --- contrôle -------------------------------------------------------------
    @property
    def paused(self):
        return not self._run.is_set()

    def pause(self):
        self._run.clear()
        if self.state == RUNNING:
            self.state = PAUSED
        self._notify()

    def resume(self):
        self._run.set()
        if self.state == PAUSED:
            self.state = RUNNING
        self._notify()

    def cancel(self):
        self._cancel = True
        self._run.set()
        self.answer(CANCEL)
        if self.state in (QUEUED,):
            self.state = CANCELLED
        self._notify()

    def answer(self, value):
        self._answer = value
        self._answer_ev.set()

    def checkpoint(self):
        self._run.wait()
        if self._cancel:
            raise JobCancelled()

    @property
    def eta(self) -> float | None:
        if self.speed <= 0 or self.bytes_total <= 0:
            return None
        return max(0.0, (self.bytes_total - self.bytes_done) / self.speed)

    @property
    def percent(self) -> float:
        if self.bytes_total > 0:
            return min(100.0, 100.0 * self.bytes_done / self.bytes_total)
        if self.files_total > 0:
            return 100.0 * self.files_done / self.files_total
        return 100.0 if self.state == DONE else 0.0

    # pour les tâches génériques (compression…)
    def report(self, done=None, total=None, current=None):
        if total is not None:
            self.bytes_total = total
        if done is not None:
            self._account(done - self.bytes_done)
        if current is not None:
            self.current = current
        self._notify(throttle=True)
        self.checkpoint()

    def _account(self, n):
        self.bytes_done += n
        now = time.monotonic()
        self._speed_samples.append((now, self.bytes_done))
        while self._speed_samples and now - self._speed_samples[0][0] > 3:
            self._speed_samples.pop(0)
        if len(self._speed_samples) >= 2:
            t0, b0 = self._speed_samples[0]
            dt = now - t0
            if dt > 0.2:
                self.speed = (self.bytes_done - b0) / dt

    def _notify(self, throttle=False):
        if self._manager:
            self._manager._emit_update(self, throttle)


class TransferManager(QObject):
    job_added = Signal(object)
    job_updated = Signal(object)
    job_finished = Signal(object)
    conflict = Signal(object, object, object)   # job, src FileEntry, dst FileEntry
    error = Signal(object, str, str)            # job, chemin, message
    log_changed = Signal()

    def __init__(self, max_concurrent: int = 2):
        super().__init__()
        self.jobs: list[Job] = []
        self.max_concurrent = max_concurrent
        self.global_limit = 0       # octets/s
        self.error_log: list[ErrorRecord] = []
        self._lock = threading.RLock()
        self._order = itertools.count()
        self._last_emit: dict[int, float] = {}

    # --- file d'attente ---------------------------------------------------------
    def add(self, job: Job) -> Job:
        job._manager = self
        job.order = next(self._order)
        with self._lock:
            self.jobs.append(job)
        self.job_added.emit(job)
        self._schedule()
        return job

    def queued(self):
        return sorted([j for j in self.jobs if j.state == QUEUED], key=lambda j: (j.priority, j.order))

    def active(self):
        return [j for j in self.jobs if j.state in (PREPARING, RUNNING, PAUSED)]

    def set_priority(self, job: Job, prio: int):
        job.priority = prio
        self._emit_update(job)
        self._schedule()

    def move_in_queue(self, job: Job, delta: int):
        q = self.queued()
        if job not in q:
            return
        i = q.index(job)
        k = max(0, min(len(q) - 1, i + delta))
        if k == i:
            return
        other = q[k]
        job.order, other.order = other.order, job.order
        if job.priority != other.priority:
            job.priority = other.priority
        self._emit_update(job)
        self._emit_update(other)

    def clear_finished(self):
        with self._lock:
            self.jobs = [j for j in self.jobs if j.state not in (DONE, FAILED, CANCELLED)]
        self.job_updated.emit(None)

    def _schedule(self):
        with self._lock:
            running = len(self.active())
            for job in self.queued():
                if running >= self.max_concurrent:
                    break
                job.state = PREPARING
                running += 1
                threading.Thread(target=self._run_job, args=(job,), daemon=True).start()

    def _emit_update(self, job, throttle=False):
        if throttle:
            now = time.monotonic()
            if now - self._last_emit.get(job.id, 0) < 0.1:
                return
            self._last_emit[job.id] = now
        self.job_updated.emit(job)

    def _log_error(self, job, path, msg):
        rec = ErrorRecord(time.time(), job.id, path, msg)
        job.errors.append(rec)
        self.error_log.append(rec)
        self.log_changed.emit()

    def export_log(self, path: str):
        with open(path, "w", encoding="utf-8") as f:
            for r in self.error_log:
                f.write(r.line() + "\n")

    # --- dialogues bloquants (thread de travail) ----------------------------------
    def _ask_conflict(self, job, src: FileEntry, dst: FileEntry) -> str:
        job._answer_ev.clear()
        job._answer = None
        self.conflict.emit(job, src, dst)
        job._answer_ev.wait()
        return job._answer or CANCEL

    def _ask_error(self, job, path, msg) -> str:
        if job.error_policy == IGNORE_ALL:
            return IGNORE
        job._answer_ev.clear()
        job._answer = None
        self.error.emit(job, path, msg)
        job._answer_ev.wait()
        ans = job._answer or CANCEL
        if ans == IGNORE_ALL:
            job.error_policy = IGNORE_ALL
            return IGNORE
        return ans

    # --- exécution ------------------------------------------------------------------
    def _run_job(self, job: Job):
        job.started = time.time()
        clones = {}

        def conn(p):
            if p is None or p.is_local or p.scheme in ("arc", "webdav"):
                return p
            if id(p) not in clones:
                clones[id(p)] = p.clone()
            return clones[id(p)]

        try:
            if job.op == "task":
                job.state = RUNNING
                self._emit_update(job)
                job.task_fn(job)
            elif job.op == "delete":
                self._run_delete(job, conn)
            else:
                self._run_copy(job, conn)
            job.state = DONE if not job._cancel else CANCELLED
        except JobCancelled:
            job.state = CANCELLED
        except Exception as e:
            job.state = FAILED
            job.message = str(e)
            self._log_error(job, job.current, f"{e}")
            traceback.print_exc()
        finally:
            for c in clones.values():
                try:
                    c.close()
                except Exception:
                    pass
            job.finished = time.time()
            job.speed = 0
            self._emit_update(job)
            self.job_finished.emit(job)
            self._schedule()

    # préparation : liste plate des éléments
    def _plan(self, job, src_p, dst_p) -> list[TransferItem]:
        items = []
        for sp, spath in job.sources:
            job.checkpoint()
            st = sp.stat(spath)
            if st is None:
                self._log_error(job, spath, "Introuvable")
                continue
            name = job.dst_names.get(spath) or sp.basename(spath)
            dpath = job.dst_provider.join(job.dst_dir, name)
            if st.is_dir and not st.is_link:
                items.append(TransferItem(spath, dpath, 0, True, st.mtime, name))
                self._plan_dir(job, src_p, spath, dpath, name, items)
            else:
                items.append(TransferItem(spath, dpath, st.size, False, st.mtime, name))
            job.files_total = sum(1 for i in items if not i.is_dir)
            job.bytes_total = sum(i.size for i in items)
            job.current = spath
            self._emit_update(job, throttle=True)
        return items

    def _plan_dir(self, job, sp, spath, dpath, rel, items):
        try:
            entries = sp.list_dir(spath)
        except Exception as e:
            self._log_error(job, spath, str(e))
            return
        for e in entries:
            job.checkpoint()
            d = job.dst_provider.join(dpath, e.name)
            r = rel + "/" + e.name
            if e.is_dir and not e.is_link:
                items.append(TransferItem(e.path, d, 0, True, e.mtime, r))
                self._plan_dir(job, sp, e.path, d, r, items)
            else:
                items.append(TransferItem(e.path, d, e.size, False, e.mtime, r))

    def _unique_name(self, prov, path):
        base = prov.basename(path)
        par = prov.parent(path)
        stem, dot, ext = base.rpartition(".")
        if not dot or not stem:
            stem, ext = base, ""
        for i in itertools.count(1):
            cand = f"{stem} ({i})" + (f".{ext}" if ext else "")
            p = prov.join(par, cand)
            if not prov.exists(p):
                return p

    def _run_copy(self, job: Job, conn):
        job.state = PREPARING
        self._emit_update(job)
        src_p = conn(job.sources[0][0]) if job.sources else None
        dst_p = conn(job.dst_provider)
        orig_src = job.sources[0][0] if job.sources else None
        # remplacer les providers par leurs connexions dédiées
        job_sources_conn = [(conn(p), path) for p, path in job.sources]
        saved_dst = job.dst_provider
        job.dst_provider = dst_p
        saved_sources = job.sources
        job.sources = job_sources_conn
        try:
            # déplacement rapide sur le même provider : renommage
            if job.op == "move" and orig_src is saved_dst:
                fast_ok = True
                job.state = RUNNING
                job.files_total = len(job.sources)
                for sp, spath in job.sources:
                    job.checkpoint()
                    name = job.dst_names.get(spath) or sp.basename(spath)
                    dpath = dst_p.join(job.dst_dir, name)
                    if dpath == spath:
                        continue
                    if dst_p.exists(dpath):
                        fast_ok = False
                        break
                    try:
                        sp.rename(spath, dpath)
                        job.files_done += 1
                        self._emit_update(job)
                    except Exception:
                        fast_ok = False
                        break
                if fast_ok:
                    return
                # sinon on reprend avec les éléments restants
                job.sources = [(p, s) for p, s in job.sources if p.exists(s)]
                job.files_done = 0
            items = self._plan(job, src_p, dst_p)
            job.state = RUNNING if not job.paused else PAUSED
            self._emit_update(job)
            created_dirs = []
            done_sources = []
            for it in items:
                job.checkpoint()
                job.current = it.src
                if it.is_dir:
                    while True:
                        try:
                            if not dst_p.exists(it.dst):
                                dst_p.makedirs(it.dst)
                            created_dirs.append(it)
                            break
                        except Exception as e:
                            a = self._ask_error(job, it.dst, str(e))
                            if a == RETRY:
                                continue
                            if a == CANCEL:
                                raise JobCancelled()
                            self._log_error(job, it.src, str(e))
                            job._not_moved.add(it.src)
                            break
                    continue
                self._copy_one(job, src_p, dst_p, it)
                done_sources.append(it)
            if job.preserve_mtime:
                for d in reversed(created_dirs):
                    dst_p.set_mtime(d.dst, d.mtime)
            # déplacement : supprimer les sources copiées avec succès
            if job.op == "move":
                failed = {e.path for e in job.errors} | job._not_moved
                for sp, spath in job.sources:
                    job.checkpoint()
                    if any(f == spath or f.startswith(spath.rstrip("/\\") + sp.sep()) for f in failed):
                        continue  # ne pas supprimer une source partiellement copiée
                    try:
                        sp.remove(spath)
                    except Exception as e:
                        self._log_error(job, spath, f"Suppression de la source : {e}")
        finally:
            job.dst_provider = saved_dst
            job.sources = saved_sources

    def _copy_one(self, job, sp, dp, it: TransferItem):
        dst = it.dst
        resume_from = 0
        existing = dp.stat(dst)
        if existing is not None:
            pol = job.conflict_policy
            if pol is None:
                src_e = FileEntry(sp.basename(it.src), it.src, False, it.size, it.mtime)
                ans = self._ask_conflict(job, src_e, existing)
                if isinstance(ans, tuple):  # (réponse, appliquer_à_tous)
                    ans, apply_all = ans
                    if apply_all:
                        job.conflict_policy = ans
                pol = ans
            if pol == CANCEL:
                raise JobCancelled()
            if pol == SKIP:
                job._not_moved.add(it.src)
                job._account(it.size)
                job.files_done += 1
                return
            if pol == OVERWRITE_OLDER and existing.mtime >= it.mtime - 1:
                job._not_moved.add(it.src)
                job._account(it.size)
                job.files_done += 1
                return
            if pol == RENAME:
                dst = self._unique_name(dp, dst)
        attempt_start = job.bytes_done
        while True:
            try:
                self._stream(job, sp, dp, it.src, dst, it.size, resume_from)
                if job.preserve_mtime:
                    dp.set_mtime(dst, it.mtime)
                job.files_done += 1
                self._emit_update(job)
                return
            except JobCancelled:
                # ne pas laisser un fichier partiel
                try:
                    if dp.exists(dst):
                        dp.remove(dst)
                except Exception:
                    pass
                raise
            except Exception as e:
                a = self._ask_error(job, it.src, str(e))
                if a == RETRY:
                    # reprise : repartir de la taille déjà écrite si possible
                    st = dp.stat(dst)
                    resume_from = st.size if (st and 0 < st.size < it.size) else 0
                    job.bytes_done = attempt_start + resume_from
                    continue
                self._log_error(job, it.src, str(e))
                job._not_moved.add(it.src)
                if a == CANCEL:
                    raise JobCancelled()
                job._account(max(0, it.size - (job.bytes_done - attempt_start)))
                return

    def _stream(self, job, sp, dp, src, dst, size, offset=0):
        job.current_size = size
        job.current_done = offset
        if offset:
            try:
                fin = sp.open_read(src, offset) if _accepts_offset(sp) else sp.open_read(src)
                if not _accepts_offset(sp):
                    fin.seek(offset)
            except Exception:
                offset = 0
                fin = sp.open_read(src)
        else:
            fin = sp.open_read(src)
        try:
            fout = dp.open_write(dst, append=bool(offset))
        except Exception:
            fin.close()
            raise
        t_start = time.monotonic()
        sent = 0
        try:
            while True:
                t_cp = time.monotonic()
                job.checkpoint()
                if time.monotonic() - t_cp > 0.05:   # reprise après pause : nouvelle fenêtre de débit
                    t_start, sent = time.monotonic(), 0
                buf = fin.read(CHUNK)
                if not buf:
                    break
                fout.write(buf)
                n = len(buf)
                sent += n
                job.current_done += n
                job._account(n)
                limit = job.speed_limit or self.global_limit
                if limit > 0:
                    expected = sent / limit
                    elapsed = time.monotonic() - t_start
                    if expected > elapsed:
                        time.sleep(min(expected - elapsed, 2.0))
                self._emit_update(job, throttle=True)
        finally:
            try:
                fin.close()
            finally:
                fout.close()

    def _run_delete(self, job: Job, conn):
        job.state = RUNNING
        job.files_total = len(job.sources)
        self._emit_update(job)
        for p, path in job.sources:
            job.checkpoint()
            job.current = path
            self._emit_update(job, throttle=True)
            permanent = False
            while True:
                try:
                    p.remove(path, to_trash=job.to_trash and p.can_trash and not permanent)
                    break
                except TrashError:
                    from ..i18n import tr
                    a = self._ask_error(job, path, tr("Cannot move to the trash (unsupported volume). "
                                                      "Choose « Retry » to delete it permanently."))
                    if a == RETRY:
                        permanent = True
                        continue
                    self._log_error(job, path, tr("Not moved to the trash"))
                    if a == CANCEL:
                        raise JobCancelled()
                    break
                except Exception as e:
                    a = self._ask_error(job, path, str(e))
                    if a == RETRY:
                        continue
                    self._log_error(job, path, str(e))
                    if a == CANCEL:
                        raise JobCancelled()
                    break
            job.files_done += 1
        self._emit_update(job)


def _accepts_offset(p) -> bool:
    import inspect
    try:
        return "offset" in inspect.signature(p.open_read).parameters
    except (TypeError, ValueError):
        return False
