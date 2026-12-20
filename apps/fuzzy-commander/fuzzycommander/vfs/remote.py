"""Connecteurs distants : SFTP (paramiko), FTP et FTPS (ftplib)."""
from __future__ import annotations

import ftplib
import io
import posixpath
import socket
import ssl
import stat as st
import threading
import time
from datetime import datetime, timezone

from .base import AuthError, FileEntry, FileSystemProvider, VfsError
from .. import secrets

# Rappel UI pour les clés d'hôte inconnues : fn(host, key_type, fingerprint, changed) -> bool
host_key_prompt = None


def _site_label(site):
    return site.get("name") or f"{site.get('user', '')}@{site.get('host', '')}"


# =============================================================================
# SFTP
# =============================================================================
class SftpProvider(FileSystemProvider):
    scheme = "sftp"

    def __init__(self, site: dict, timeout: int = 15, password: str | None = None):
        self.site = dict(site)
        self.timeout = timeout
        self._password = password
        self._lock = threading.RLock()
        self.client = None
        self.sftp = None
        self._home = "/"
        self.connect()

    def key(self):
        return f"sftp:{self.site.get('id')}"

    def display_name(self):
        return _site_label(self.site)

    def url(self, path):
        return f"sftp://{self.site.get('id')}{path}"

    def connect(self):
        import paramiko
        from ..settings import config_dir

        s = self.site
        client = paramiko.SSHClient()
        try:
            client.load_system_host_keys()
        except Exception:
            pass
        kh = config_dir() / "known_hosts"
        kh.touch(exist_ok=True)
        try:
            client.load_host_keys(str(kh))
        except Exception:
            pass

        class AskPolicy(paramiko.MissingHostKeyPolicy):
            def missing_host_key(self, cl, hostname, key):
                fp = ":".join(f"{b:02x}" for b in key.get_fingerprint())
                ok = host_key_prompt(hostname, key.get_name(), fp, False) if host_key_prompt else False
                if not ok:
                    raise VfsError("Clé d'hôte refusée par l'utilisateur")
                cl.get_host_keys().add(hostname, key.get_name(), key)
                try:
                    cl.save_host_keys(str(kh))
                except Exception:
                    pass

        client.set_missing_host_key_policy(AskPolicy())
        pwd = self._password if self._password is not None else secrets.get_password(s)
        kwargs = dict(hostname=s["host"], port=int(s.get("port") or 22),
                      username=s.get("user") or None, timeout=self.timeout,
                      banner_timeout=self.timeout, auth_timeout=self.timeout,
                      allow_agent=True, look_for_keys=not s.get("key_file"))
        if s.get("key_file"):
            kwargs["key_filename"] = s["key_file"]
            kwargs["passphrase"] = secrets.get_passphrase(s) or None
        if pwd:
            kwargs["password"] = pwd
        try:
            client.connect(**kwargs)
        except paramiko.BadHostKeyException as e:
            raise VfsError(f"ATTENTION : la clé d'hôte de {s['host']} a changé ! Connexion refusée.") from e
        except (paramiko.AuthenticationException, paramiko.PasswordRequiredException) as e:
            raise AuthError("Authentification refusée") from e
        except (socket.error, paramiko.SSHException) as e:
            if "authentication" in str(e).lower():
                raise AuthError(f"Authentification requise : {e}") from e
            raise VfsError(f"Connexion impossible : {e}") from e
        tr = client.get_transport()
        tr.set_keepalive(30)
        self.client = client
        self.sftp = client.open_sftp()
        self.sftp.get_channel().settimeout(max(self.timeout, 30))
        try:
            self._home = self.sftp.normalize(".")
        except Exception:
            self._home = "/"

    def _ensure(self):
        tr = self.client.get_transport() if self.client else None
        if tr is None or not tr.is_active():
            self.close()
            self.connect()

    def _call(self, fn, *a):
        with self._lock:
            try:
                self._ensure()
                return fn(*a)
            except (EOFError, socket.error, OSError) as e:
                if isinstance(e, (FileNotFoundError, PermissionError)) or getattr(e, "errno", None) in (2, 13):
                    raise
                # coupure : une reconnexion puis nouvel essai
                self.close()
                self.connect()
                return fn(*a)

    def home(self):
        return self._home

    def _entry(self, path, attr, name=None):
        mode = attr.st_mode or 0
        is_link = st.S_ISLNK(mode)
        is_dir = st.S_ISDIR(mode)
        if is_link:
            try:
                is_dir = st.S_ISDIR(self.sftp.stat(path).st_mode)
            except Exception:
                pass
        name = name or posixpath.basename(path)
        return FileEntry(name=name, path=path, is_dir=is_dir,
                         size=0 if is_dir else (attr.st_size or 0), mtime=float(attr.st_mtime or 0),
                         mode=st.filemode(mode) if mode else "", is_link=is_link,
                         hidden=name.startswith("."))

    def list_dir(self, path):
        try:
            attrs = self._call(self.sftp.listdir_attr, path)
        except FileNotFoundError as e:
            raise VfsError(f"Introuvable : {path}") from e
        except PermissionError as e:
            raise VfsError(f"Accès refusé : {path}") from e
        except IOError as e:
            raise VfsError(str(e)) from e
        with self._lock:
            return [self._entry(posixpath.join(path, a.filename), a, a.filename) for a in attrs]

    def stat(self, path):
        try:
            a = self._call(self.sftp.lstat, path)
            with self._lock:
                return self._entry(path, a)
        except IOError:
            return None

    def mkdir(self, path):
        self._call(self.sftp.mkdir, path)

    def _rmdir(self, path):
        self._call(self.sftp.rmdir, path)

    def _unlink(self, path):
        self._call(self.sftp.remove, path)

    def remove(self, path, to_trash=False):
        self.remove_tree(path)

    def rename(self, src, dst):
        try:
            self._call(self.sftp.posix_rename, src, dst)
        except Exception:
            self._call(self.sftp.rename, src, dst)

    def open_read(self, path):
        f = self._call(self.sftp.open, path, "rb")
        f.prefetch() if hasattr(f, "prefetch") else None
        return f

    def open_write(self, path, append=False):
        f = self._call(self.sftp.open, path, "ab" if append else "wb")
        f.set_pipelined(True)
        return f

    def set_mtime(self, path, mtime):
        try:
            self._call(self.sftp.utime, path, (mtime, mtime))
        except Exception:
            pass

    def clone(self):
        return SftpProvider(self.site, self.timeout, self._password)

    def close(self):
        for o in (self.sftp, self.client):
            try:
                if o:
                    o.close()
            except Exception:
                pass
        self.sftp = self.client = None


# =============================================================================
# FTP / FTPS
# =============================================================================
class _FtpReader(io.RawIOBase):
    def __init__(self, ftp, conn, on_close):
        self._ftp, self._conn, self._on_close = ftp, conn, on_close
        self._fp = conn.makefile("rb")

    def readable(self):
        return True

    def readinto(self, b):
        data = self._fp.read(len(b))
        n = len(data)
        b[:n] = data
        return n

    def read(self, n=-1):
        return self._fp.read(n)

    def close(self):
        if self.closed:
            return
        try:
            self._fp.close()
            if isinstance(self._conn, ssl.SSLSocket):
                try:
                    self._conn.unwrap()
                except Exception:
                    pass
            self._conn.close()
            try:
                self._ftp.voidresp()
            except ftplib.error_temp:
                pass  # 426 si fermé avant la fin
        finally:
            self._on_close()
            super().close()


class _FtpWriter(io.RawIOBase):
    def __init__(self, ftp, conn, on_close):
        self._ftp, self._conn, self._on_close = ftp, conn, on_close

    def writable(self):
        return True

    def write(self, b):
        self._conn.sendall(b)
        return len(b)

    def close(self):
        if self.closed:
            return
        try:
            if isinstance(self._conn, ssl.SSLSocket):
                try:
                    self._conn.unwrap()
                except Exception:
                    pass
            self._conn.close()
            self._ftp.voidresp()
        finally:
            self._on_close()
            super().close()


def _parse_list_line(line: str):
    """Analyse une ligne LIST au format Unix (fallback quand MLSD n'existe pas)."""
    parts = line.split(None, 8)
    if len(parts) < 9 or not parts[0] or parts[0][0] not in "dl-":
        # format DOS/Windows : 01-31-24  10:20AM  <DIR>  name
        p = line.split(None, 3)
        if len(p) == 4:
            try:
                dt = datetime.strptime(p[0] + " " + p[1], "%m-%d-%y %I:%M%p")
                is_dir = p[2].upper() == "<DIR>"
                size = 0 if is_dir else int(p[2])
                return p[3], is_dir, size, dt.timestamp(), "", False
            except ValueError:
                return None
        return None
    perms, size, name = parts[0], parts[4], parts[8]
    is_link = perms[0] == "l"
    if is_link and " -> " in name:
        name = name.split(" -> ")[0]
    mtime = 0.0
    date = " ".join(parts[5:8])
    now = datetime.now()
    for fmt in ("%b %d %H:%M", "%b %d %Y"):
        try:
            dt = datetime.strptime(date, fmt)
            if fmt == "%b %d %H:%M":
                dt = dt.replace(year=now.year)
                if dt > now:
                    dt = dt.replace(year=now.year - 1)
            mtime = dt.timestamp()
            break
        except ValueError:
            pass
    try:
        size_i = int(size)
    except ValueError:
        size_i = 0
    return name, perms[0] == "d", size_i, mtime, perms, is_link


class FtpProvider(FileSystemProvider):
    def __init__(self, site: dict, timeout: int = 15, password: str | None = None):
        self.site = dict(site)
        self.scheme = "ftps" if site.get("protocol") == "ftps" else "ftp"
        self.timeout = timeout
        self._password = password
        self._lock = threading.RLock()
        self._busy = False
        self.ftp = None
        self._mlsd = True
        self._home = "/"
        self.connect()

    def key(self):
        return f"{self.scheme}:{self.site.get('id')}"

    def display_name(self):
        return _site_label(self.site)

    def url(self, path):
        return f"{self.scheme}://{self.site.get('id')}{path}"

    def connect(self):
        s = self.site
        try:
            ftp = ftplib.FTP_TLS(timeout=self.timeout) if self.scheme == "ftps" else ftplib.FTP(timeout=self.timeout)
            ftp.encoding = s.get("encoding") or "utf-8"
            ftp.connect(s["host"], int(s.get("port") or 21))
            pwd = self._password if self._password is not None else secrets.get_password(s)
            ftp.login(s.get("user") or "anonymous", pwd or "")
            if self.scheme == "ftps":
                ftp.prot_p()
            ftp.set_pasv(s.get("passive", True))
            try:
                ftp.sendcmd("OPTS UTF8 ON")
            except ftplib.Error:
                pass
            try:
                ftp.voidcmd("TYPE I")
            except ftplib.Error:
                pass
            self._home = ftp.pwd() or "/"
        except ftplib.error_perm as e:
            raise AuthError(f"Authentification refusée : {e}") from e
        except (OSError, ftplib.Error) as e:
            raise VfsError(f"Connexion impossible : {e}") from e
        self.ftp = ftp

    def _ensure(self):
        try:
            if self.ftp is None:
                raise OSError
            self.ftp.voidcmd("NOOP")
        except Exception:
            self.close()
            self.connect()

    def home(self):
        return self._home

    def list_dir(self, path):
        with self._lock:
            self._ensure()
            out = []
            if self._mlsd:
                try:
                    for name, facts in self.ftp.mlsd(path, facts=["type", "size", "modify", "unix.mode", "perm"]):
                        t = facts.get("type", "file")
                        if t in ("cdir", "pdir") or name in (".", ".."):
                            continue
                        is_dir = t == "dir"
                        mt = 0.0
                        if facts.get("modify"):
                            try:
                                mt = datetime.strptime(facts["modify"][:14], "%Y%m%d%H%M%S").replace(
                                    tzinfo=timezone.utc).timestamp()
                            except ValueError:
                                pass
                        mode = ""
                        if facts.get("unix.mode"):
                            try:
                                m = int(facts["unix.mode"], 8)
                                mode = st.filemode((st.S_IFDIR if is_dir else st.S_IFREG) | m)
                            except ValueError:
                                pass
                        out.append(FileEntry(name, posixpath.join(path, name), is_dir,
                                             0 if is_dir else int(facts.get("size", 0) or 0), mt, mode,
                                             False, name.startswith(".")))
                    return out
                except ftplib.error_perm as e:
                    if str(e).startswith("550"):
                        raise VfsError(f"Accès refusé ou introuvable : {path}") from e
                    self._mlsd = False
                except (OSError, ftplib.Error):
                    self._mlsd = False
            lines = []
            try:
                cur = self.ftp.pwd()
                self.ftp.cwd(path)
                self.ftp.retrlines("LIST -a", lines.append)
                self.ftp.cwd(cur)
            except ftplib.error_perm as e:
                raise VfsError(f"Accès refusé ou introuvable : {path}") from e
            for line in lines:
                r = _parse_list_line(line)
                if not r:
                    continue
                name, is_dir, size, mt, perms, is_link = r
                if name in (".", ".."):
                    continue
                out.append(FileEntry(name, posixpath.join(path, name), is_dir, 0 if is_dir else size, mt,
                                     perms, is_link, name.startswith(".")))
            return out

    def stat(self, path):
        if path in ("", "/"):
            return FileEntry("/", "/", True)
        par, name = posixpath.split(path.rstrip("/"))
        try:
            for e in self.list_dir(par or "/"):
                if e.name == name:
                    return e
        except VfsError:
            return None
        return None

    def mkdir(self, path):
        with self._lock:
            self._ensure()
            self.ftp.mkd(path)

    def _rmdir(self, path):
        with self._lock:
            self.ftp.rmd(path)

    def _unlink(self, path):
        with self._lock:
            self.ftp.delete(path)

    def remove(self, path, to_trash=False):
        self.remove_tree(path)

    def rename(self, src, dst):
        with self._lock:
            self._ensure()
            self.ftp.rename(src, dst)

    def _release(self):
        self._busy = False
        self._lock.release()

    def open_read(self, path, offset: int = 0):
        self._lock.acquire()
        try:
            self._ensure()
            self.ftp.voidcmd("TYPE I")
            conn = self.ftp.transfercmd(f"RETR {path}", rest=offset or None)
        except Exception:
            self._lock.release()
            raise
        return _FtpReader(self.ftp, conn, self._release)

    def open_write(self, path, append=False):
        self._lock.acquire()
        try:
            self._ensure()
            self.ftp.voidcmd("TYPE I")
            conn = self.ftp.transfercmd(f"{'APPE' if append else 'STOR'} {path}")
        except Exception:
            self._lock.release()
            raise
        return _FtpWriter(self.ftp, conn, self._release)

    def set_mtime(self, path, mtime):
        try:
            with self._lock:
                ts = time.strftime("%Y%m%d%H%M%S", time.gmtime(mtime))
                self.ftp.sendcmd(f"MFMT {ts} {path}")
        except Exception:
            pass

    def clone(self):
        return FtpProvider(self.site, self.timeout, self._password)

    def close(self):
        try:
            if self.ftp:
                self.ftp.quit()
        except Exception:
            try:
                self.ftp.close()
            except Exception:
                pass
        self.ftp = None


def make_remote(site: dict, timeout: int = 15, password: str | None = None) -> FileSystemProvider:
    proto = site.get("protocol", "sftp")
    if proto == "sftp":
        return SftpProvider(site, timeout, password)
    if proto in ("ftp", "ftps"):
        return FtpProvider(site, timeout, password)
    if proto == "webdav":
        from .webdav import WebDavProvider
        return WebDavProvider(site, timeout, password)
    raise VfsError(f"Protocole inconnu : {proto}")
