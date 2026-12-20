"""Tests des connecteurs distants contre des serveurs locaux : FTP (pyftpdlib), WebDAV (wsgidav), SFTP (paramiko)."""
import os
import shutil
import socket
import sys
import tempfile
import threading
import time

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
os.environ["HOME"] = tempfile.mkdtemp()
from PySide6.QtCore import QCoreApplication

app = QCoreApplication.instance() or QCoreApplication([])

import paramiko
from paramiko import SFTPAttributes, SFTPHandle, SFTPServer, SFTPServerInterface, SFTP_OK, ServerInterface, AUTH_SUCCESSFUL, AUTH_FAILED, OPEN_SUCCEEDED

from fuzzycommander.core import transfers as T
from fuzzycommander.vfs import remote
from fuzzycommander.vfs.local import LOCAL


def free_port():
    s = socket.socket()
    s.bind(("127.0.0.1", 0))
    p = s.getsockname()[1]
    s.close()
    return p


# ---------------------------------------------------------------- SFTP stub
class StubServer(ServerInterface):
    def check_auth_password(self, username, password):
        return AUTH_SUCCESSFUL if (username, password) == ("bob", "secret") else AUTH_FAILED

    def get_allowed_auths(self, username):
        return "password"

    def check_channel_request(self, kind, chanid):
        return OPEN_SUCCEEDED


class StubHandle(SFTPHandle):
    def stat(self):
        try:
            return SFTPAttributes.from_stat(os.fstat(self.readfile.fileno()))
        except OSError as e:
            return SFTPServer.convert_errno(e.errno)


class StubSFTP(SFTPServerInterface):
    ROOT = None

    def _p(self, path):
        return self.ROOT + self.canonicalize(path)

    def canonicalize(self, path):
        return os.path.normpath("/" + path).replace("//", "/")

    def list_folder(self, path):
        out = []
        for n in os.listdir(self._p(path)):
            a = SFTPAttributes.from_stat(os.lstat(os.path.join(self._p(path), n)))
            a.filename = n
            out.append(a)
        return out

    def stat(self, path):
        try:
            return SFTPAttributes.from_stat(os.stat(self._p(path)))
        except OSError as e:
            return SFTPServer.convert_errno(e.errno)

    lstat = stat

    def open(self, path, flags, attr):
        p = self._p(path)
        try:
            fd = os.open(p, flags, 0o644)
        except OSError as e:
            return SFTPServer.convert_errno(e.errno)
        mode = "ab" if flags & os.O_APPEND else ("r+b" if flags & os.O_RDWR else ("wb" if flags & os.O_WRONLY else "rb"))
        f = os.fdopen(fd, mode)
        h = StubHandle(flags)
        h.filename = p
        h.readfile = f
        h.writefile = f
        return h

    def remove(self, path):
        try:
            os.remove(self._p(path))
        except OSError as e:
            return SFTPServer.convert_errno(e.errno)
        return SFTP_OK

    def rename(self, a, b):
        try:
            os.rename(self._p(a), self._p(b))
        except OSError as e:
            return SFTPServer.convert_errno(e.errno)
        return SFTP_OK

    posix_rename = rename

    def mkdir(self, path, attr):
        try:
            os.mkdir(self._p(path))
        except OSError as e:
            return SFTPServer.convert_errno(e.errno)
        return SFTP_OK

    def rmdir(self, path):
        try:
            os.rmdir(self._p(path))
        except OSError as e:
            return SFTPServer.convert_errno(e.errno)
        return SFTP_OK

    def chattr(self, path, attr):
        if attr.st_mtime is not None:
            os.utime(self._p(path), (attr.st_atime, attr.st_mtime))
        return SFTP_OK


def start_sftp(root):
    StubSFTP.ROOT = root
    key = paramiko.RSAKey.generate(2048)
    sock = socket.socket()
    sock.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    sock.bind(("127.0.0.1", 0))
    sock.listen(10)
    port = sock.getsockname()[1]

    def serve():
        while True:
            c, _ = sock.accept()
            t = paramiko.Transport(c)
            t.add_server_key(key)
            t.set_subsystem_handler("sftp", SFTPServer, StubSFTP)
            t.start_server(server=StubServer())
    threading.Thread(target=serve, daemon=True).start()
    return port


def start_ftp(root):
    from pyftpdlib.authorizers import DummyAuthorizer
    from pyftpdlib.handlers import FTPHandler
    from pyftpdlib.servers import ThreadedFTPServer
    import logging
    logging.getLogger("pyftpdlib").setLevel(logging.ERROR)
    a = DummyAuthorizer()
    a.add_user("bob", "secret", root, perm="elradfmwMT")
    h = FTPHandler
    h.authorizer = a
    port = free_port()
    srv = ThreadedFTPServer(("127.0.0.1", port), h)
    threading.Thread(target=srv.serve_forever, daemon=True).start()
    return port


def start_webdav(root):
    from cheroot import wsgi
    from wsgidav.wsgidav_app import WsgiDAVApp
    import logging
    logging.getLogger("wsgidav").setLevel(logging.ERROR)
    port = free_port()
    cfg = {"host": "127.0.0.1", "port": port, "provider_mapping": {"/": root},
           "simple_dc": {"user_mapping": {"*": {"bob": {"password": "secret"}}}},
           "http_authenticator": {"accept_basic": True, "accept_digest": False, "default_to_digest": False},
           "verbose": 0, "logging": {"enable": False}}
    srv = wsgi.Server(("127.0.0.1", port), WsgiDAVApp(cfg))
    threading.Thread(target=srv.start, daemon=True).start()
    time.sleep(0.8)
    return port


def wait(job, t=30):
    end = time.time() + t
    while job.state not in (T.DONE, T.FAILED, T.CANCELLED) and time.time() < end:
        app.processEvents()
        time.sleep(0.02)
    return job.state


def exercise(name, prov, srv_root, local_tmp):
    print(f"--- {name}")
    home = prov.home()
    print("home", home, [e.name for e in prov.list_dir(home)])
    d = prov.join(home, "dossier é")
    prov.mkdir(d)
    m = T.TransferManager()
    src = os.path.join(local_tmp, "up")
    os.makedirs(os.path.join(src, "sub"), exist_ok=True)
    payload = os.urandom(1_500_000)
    open(os.path.join(src, "big.bin"), "wb").write(payload)
    open(os.path.join(src, "sub", "petit fichier.txt"), "w").write("bonjour")
    j = m.add(T.Job("copy", [(LOCAL, src)], prov, d))
    print("upload", wait(j), j.files_done, j.errors)
    ents = {e.name: e for e in prov.list_dir(prov.join(d, "up"))}
    print("remote listing", sorted(ents), ents["big.bin"].size)
    assert ents["big.bin"].size == len(payload)
    # download
    dl = os.path.join(local_tmp, "down")
    os.makedirs(dl)
    j = m.add(T.Job("copy", [(prov, prov.join(d, "up"))], LOCAL, dl))
    print("download", wait(j), j.errors)
    assert open(os.path.join(dl, "up", "big.bin"), "rb").read() == payload
    assert open(os.path.join(dl, "up", "sub", "petit fichier.txt")).read() == "bonjour"
    # rename + stat + resume
    prov.rename(prov.join(prov.join(d, "up"), "big.bin"), prov.join(prov.join(d, "up"), "big2.bin"))
    print("stat", prov.stat(prov.join(prov.join(d, "up"), "big2.bin")).size)
    # remote -> remote move within same provider
    j = m.add(T.Job("move", [(prov, prov.join(prov.join(d, "up"), "sub"))], prov, d))
    print("move remote", wait(j), sorted(e.name for e in prov.list_dir(d)))
    # delete
    j = m.add(T.Job("delete", [(prov, d)]))
    print("delete", wait(j), j.errors, prov.exists(d))
    prov.close()


if __name__ == "__main__":
    root = tempfile.mkdtemp()
    loc = tempfile.mkdtemp()
    remote.host_key_prompt = lambda *a: True
    for name, starter, proto in (("SFTP", start_sftp, "sftp"), ("FTP", start_ftp, "ftp"), ("WebDAV", start_webdav, "webdav")):
        sroot = os.path.join(root, name)
        os.makedirs(sroot)
        port = starter(sroot)
        host = "127.0.0.1" if proto != "webdav" else f"http://127.0.0.1:{port}"
        site = {"id": name.lower(), "protocol": proto, "host": host, "port": port, "user": "bob", "save_password": False}
        lt = os.path.join(loc, name)
        os.makedirs(lt)
        try:
            remote.make_remote(dict(site), 5, "wrong")
            print("!! bad password accepted")
        except Exception as e:
            print("bad password ->", type(e).__name__, e)
        prov = remote.make_remote(site, 10, "secret")
        exercise(name, prov, sroot, lt)
    shutil.rmtree(root)
    shutil.rmtree(loc)
    print("REMOTE OK")
