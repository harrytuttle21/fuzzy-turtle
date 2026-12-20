"""WebDAV générique (kDrive Infomaniak, Nextcloud, ownCloud, Synology…).

kDrive : https://<ID-kDrive>.connect.kdrive.infomaniak.com (identifiant + mot de passe d'application).
"""
from __future__ import annotations

import base64
import posixpath
import ssl
import tempfile
import threading
import urllib.error
import urllib.parse
import urllib.request
import xml.etree.ElementTree as ET
from email.utils import parsedate_to_datetime

from .base import AuthError, FileEntry, FileSystemProvider, VfsError
from .. import secrets

NS = {"d": "DAV:"}
PROPFIND_BODY = b"""<?xml version="1.0" encoding="utf-8"?>
<d:propfind xmlns:d="DAV:"><d:prop><d:resourcetype/><d:getcontentlength/><d:getlastmodified/></d:prop></d:propfind>"""


class _PutOnClose:
    def __init__(self, provider, path):
        self.p, self.path = provider, path
        self.tmp = tempfile.TemporaryFile()

    def write(self, b):
        return self.tmp.write(b)

    def close(self):
        if self.tmp is None:
            return
        size = self.tmp.tell()
        self.tmp.seek(0)
        try:
            self.p._req("PUT", self.path, data=self.tmp, headers={"Content-Length": str(size)})
        finally:
            self.tmp.close()
            self.tmp = None

    def __enter__(self):
        return self

    def __exit__(self, *a):
        self.close()


class WebDavProvider(FileSystemProvider):
    scheme = "webdav"

    def __init__(self, site: dict, timeout: int = 15, password: str | None = None):
        self.site = dict(site)
        self.timeout = timeout
        host = site["host"].strip()
        if not host.startswith(("http://", "https://")):
            host = "https://" + host
        if site.get("port"):
            u = urllib.parse.urlsplit(host)
            if not u.port:
                host = f"{u.scheme}://{u.hostname}:{site['port']}{u.path}"
        self.base = host.rstrip("/")
        self.base_path = urllib.parse.urlsplit(self.base).path.rstrip("/")
        pwd = password if password is not None else secrets.get_password(site)
        tok = base64.b64encode(f"{site.get('user', '')}:{pwd or ''}".encode()).decode()
        self.headers = {"Authorization": f"Basic {tok}", "User-Agent": "FuzzyCommander"}
        self._ctx = ssl.create_default_context()
        self._lock = threading.RLock()
        self.list_dir("/")  # test de connexion

    def key(self):
        return f"webdav:{self.site.get('id')}"

    def display_name(self):
        return self.site.get("name") or self.base

    def url(self, path):
        return f"webdav://{self.site.get('id')}{path}"

    def _href(self, path):
        return self.base + urllib.parse.quote(path)

    def _req(self, method, path, data=None, headers=None):
        h = dict(self.headers)
        h.update(headers or {})
        req = urllib.request.Request(self._href(path), data=data, method=method, headers=h)
        try:
            return urllib.request.urlopen(req, timeout=self.timeout, context=self._ctx)
        except urllib.error.HTTPError as e:
            if e.code == 401:
                raise AuthError("Authentification refusée") from e
            if e.code == 404:
                raise FileNotFoundError(path) from e
            raise VfsError(f"WebDAV {method} {path} : HTTP {e.code}") from e
        except urllib.error.URLError as e:
            raise VfsError(f"Connexion impossible : {e.reason}") from e

    def _parse(self, xml_bytes, want_self_path=None):
        out = []
        root = ET.fromstring(xml_bytes)
        for r in root.findall("d:response", NS):
            href = urllib.parse.unquote(urllib.parse.urlsplit(r.findtext("d:href", "", NS)).path)
            rel = href[len(self.base_path):] if href.startswith(self.base_path) else href
            rel = "/" + rel.strip("/")
            prop = r.find("d:propstat/d:prop", NS)
            if prop is None:
                continue
            is_dir = prop.find("d:resourcetype/d:collection", NS) is not None
            size = int(prop.findtext("d:getcontentlength", "0", NS) or 0)
            mt = 0.0
            lm = prop.findtext("d:getlastmodified", "", NS)
            if lm:
                try:
                    mt = parsedate_to_datetime(lm).timestamp()
                except Exception:
                    pass
            name = posixpath.basename(rel) or "/"
            out.append(FileEntry(name, rel, is_dir, 0 if is_dir else size, mt, "", False, name.startswith(".")))
        return out

    def list_dir(self, path):
        path = "/" + path.strip("/")
        try:
            with self._lock:
                resp = self._req("PROPFIND", path.rstrip("/") + "/", PROPFIND_BODY,
                                 {"Depth": "1", "Content-Type": "application/xml"})
                data = resp.read()
        except FileNotFoundError as e:
            raise VfsError(f"Introuvable : {path}") from e
        entries = self._parse(data)
        return [e for e in entries if e.path.rstrip("/") != path.rstrip("/")]

    def stat(self, path):
        try:
            with self._lock:
                resp = self._req("PROPFIND", path, PROPFIND_BODY, {"Depth": "0", "Content-Type": "application/xml"})
                e = self._parse(resp.read())
            return e[0] if e else None
        except (FileNotFoundError, VfsError):
            return None

    def mkdir(self, path):
        self._req("MKCOL", path.rstrip("/") + "/")

    def remove(self, path, to_trash=False):
        st = self.stat(path)
        self._req("DELETE", path.rstrip("/") + ("/" if st and st.is_dir else ""))

    def rename(self, src, dst):
        self._req("MOVE", src, headers={"Destination": self._href(dst), "Overwrite": "F"})

    def open_read(self, path, offset: int = 0):
        h = {"Range": f"bytes={offset}-"} if offset else None
        return self._req("GET", path, headers=h)

    def open_write(self, path, append=False):
        if append:
            raise VfsError("Reprise non supportée en WebDAV")
        return _PutOnClose(self, path)

    def clone(self):
        return self
