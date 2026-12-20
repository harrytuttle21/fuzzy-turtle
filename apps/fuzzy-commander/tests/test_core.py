import os, sys, time, tempfile, shutil
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
from PySide6.QtCore import QCoreApplication
app = QCoreApplication.instance() or QCoreApplication([])
from fuzzycommander.vfs.local import LOCAL
from fuzzycommander.core import transfers as T, batch_rename as BR, archives as A, sync as S, search as SE
from fuzzycommander.vfs.archive import ArchiveProvider
from fuzzycommander.vfs.base import FileEntry

def mk(root):
    os.makedirs(os.path.join(root, "a/b"), exist_ok=True)
    for i, p in enumerate(["a/x.txt", "a/b/y.log", "z.bin"]):
        with open(os.path.join(root, p), "wb") as f: f.write(os.urandom(200000 + i) if p.endswith("bin") else b"hello world\n" * (i+1))

def wait(job, t=10):
    end = time.time()+t
    while job.state not in (T.DONE, T.FAILED, T.CANCELLED) and time.time()<end:
        app.processEvents(); time.sleep(0.02)
    return job.state

tmp = tempfile.mkdtemp()
src, dst = os.path.join(tmp, "src"), os.path.join(tmp, "dst")
os.makedirs(dst); mk(src)
m = T.TransferManager()
j = m.add(T.Job("copy", [(LOCAL, os.path.join(src, "a")), (LOCAL, os.path.join(src, "z.bin"))], LOCAL, dst))
print("copy", wait(j), j.files_done, j.files_total, j.bytes_done, j.bytes_total)
assert open(os.path.join(dst, "a/b/y.log")).read() == "hello world\n"*2
# conflict -> answer skip with apply all
m.conflict.connect(lambda job, s, d: job.answer((T.SKIP, True)))
j2 = m.add(T.Job("copy", [(LOCAL, os.path.join(src, "a"))], LOCAL, dst))
print("conflict", wait(j2), j2.conflict_policy)
# move with rename policy
j3 = T.Job("move", [(LOCAL, os.path.join(src, "z.bin"))], LOCAL, dst); j3.conflict_policy = T.RENAME
m.add(j3); print("move", wait(j3), os.listdir(dst), os.path.exists(os.path.join(src,"z.bin")))
# speed limit + pause
big = os.path.join(src, "big.bin"); open(big,"wb").write(os.urandom(3_000_000))
j4 = T.Job("copy", [(LOCAL, big)], LOCAL, dst, speed_limit=2_000_000); m.add(j4)
time.sleep(0.3); j4.pause(); b=j4.bytes_done; time.sleep(0.5); assert j4.bytes_done - b <= T.CHUNK, "pause failed"; j4.resume()
t0=time.time(); print("limited", wait(j4), round(time.time()-t0,2), "s")
# rename
ents = LOCAL.list_dir(os.path.join(dst, "a"))
r = BR.RenameRules(name_mask="img_[C]", case="upper"); pv = BR.preview([e for e in ents if not e.is_dir], r)
print("rename preview", [(p.old, p.new, p.error) for p in pv])
r2 = BR.RenameRules(find=r"(\w)\.txt", replace=r"\1_new.txt", use_regex=True, apply_to_ext=True)
print([p.new for p in BR.preview(ents, r2)])
# collision
fake=[FileEntry("a.txt","/a.txt",False),FileEntry("b.txt","/b.txt",False)]
print([p.error for p in BR.preview(fake, BR.RenameRules(name_mask="same"))])
# swap via execute
d=os.path.join(tmp,"sw"); os.makedirs(d); open(os.path.join(d,"1"),"w").write("one"); open(os.path.join(d,"2"),"w").write("two")
es=sorted(LOCAL.list_dir(d), key=lambda e:e.name)
pv=[BR.RenamePreview("1","2",path=es[0].path),BR.RenamePreview("2","1",path=es[1].path)]
print("swap errs", BR.execute(LOCAL,d,pv), open(os.path.join(d,"1")).read())
# archives
for fmt in A.WRITE_FORMATS:
    out = os.path.join(tmp, "arc."+fmt); A.compress([os.path.join(src,"a"), big], out, fmt, 5)
    ok,msg = A.test_archive(out); ap = ArchiveProvider(out)
    names = [e.name for e in ap.list_dir("/")]
    inner = ap.open_read("/a/x.txt").read()
    ex = os.path.join(tmp, "ex_"+fmt.replace(".","_")); A.extract(out, ex)
    print(fmt, ok, names, inner[:5], os.path.exists(os.path.join(ex,"a/b/y.log")))
# sync
L, R = os.path.join(tmp,"L"), os.path.join(tmp,"R"); shutil.copytree(src, L); shutil.copytree(src, R)
open(os.path.join(L,"a/new.txt"),"w").write("n"); os.remove(os.path.join(R,"a/x.txt"))
time.sleep(0.01); open(os.path.join(R,"z.bin"),"wb").write(b"changed"); os.utime(os.path.join(R,"z.bin"), (time.time()+100,)*2)
rows = S.compare(LOCAL,L,LOCAL,R, by_content="crc32")
print("sync", [(r.rel,r.status) for r in rows if r.status!=S.EQUAL])
S.assign_actions(rows, S.MODE_BIDIR); print("errs", S.execute(rows, LOCAL,L,LOCAL,R))
rows2 = S.compare(LOCAL,L,LOCAL,R, by_content="sha256"); print("after", [(r.rel,r.status) for r in rows2 if r.status!=S.EQUAL])
# search
hits=[]; SE.search(LOCAL, tmp, SE.SearchCriteria(pattern="*.log", content="world", in_archives=True), hits.append)
print("search", [(h.entry.name, h.url[:60], h.line) for h in hits])
# delete job to real deletion
j5 = m.add(T.Job("delete", [(LOCAL, L)])); print("delete", wait(j5), os.path.exists(L))
shutil.rmtree(tmp); print("ALL OK")
