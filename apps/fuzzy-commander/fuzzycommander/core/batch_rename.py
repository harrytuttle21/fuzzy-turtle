"""Renommage par lot : règles combinables + détection des collisions."""
from __future__ import annotations

import re
from dataclasses import dataclass, field


@dataclass
class RenameRules:
    # masque de nom façon Total Commander : [N] nom, [E] extension, [C] compteur, [D] date (AAAAMMJJ)
    name_mask: str = "[N]"
    ext_mask: str = "[E]"
    find: str = ""
    replace: str = ""
    use_regex: bool = False
    case_sensitive: bool = False
    prefix: str = ""
    suffix: str = ""
    counter_start: int = 1
    counter_step: int = 1
    counter_digits: int = 3
    case: str = "keep"        # keep | lower | upper | title | first
    remove_from: int = 0      # suppression d'une plage de caractères (1-indexé, 0 = désactivé)
    remove_count: int = 0
    apply_to_ext: bool = False


@dataclass
class RenamePreview:
    old: str
    new: str
    error: str = ""
    path: str = ""
    entry: object = field(default=None, repr=False)


def _apply_case(s: str, mode: str) -> str:
    if mode == "lower":
        return s.lower()
    if mode == "upper":
        return s.upper()
    if mode == "title":
        return s.title()
    if mode == "first":
        return s[:1].upper() + s[1:].lower()
    return s


def compute_new_name(entry, index: int, r: RenameRules) -> str:
    import time
    if entry.is_dir:
        stem, ext = entry.name, ""
    else:
        stem, dot, ext = entry.name.rpartition(".")
        if not dot or not stem:
            stem, ext = entry.name, ""
    counter = str(r.counter_start + index * r.counter_step).zfill(max(1, r.counter_digits))
    date = time.strftime("%Y%m%d", time.localtime(entry.mtime or time.time()))

    def expand(mask: str) -> str:
        out = mask.replace("[N]", stem).replace("[E]", ext).replace("[C]", counter).replace("[D]", date)
        # [N2-5] : sous-chaîne du nom
        def sub(m):
            a = int(m.group(1)) - 1
            b = int(m.group(2)) if m.group(2) else len(stem)
            return stem[a:b]
        return re.sub(r"\[N(\d+)(?:-(\d+))?\]", sub, out)

    new_stem = expand(r.name_mask or "[N]")
    new_ext = expand(r.ext_mask) if not entry.is_dir else ""

    target = new_stem + ("." + new_ext if new_ext else "") if r.apply_to_ext else new_stem
    if r.find:
        if r.use_regex:
            flags = 0 if r.case_sensitive else re.IGNORECASE
            target = re.sub(r.find, r.replace, target, flags=flags)
        elif r.case_sensitive:
            target = target.replace(r.find, r.replace)
        else:
            target = re.sub(re.escape(r.find), lambda m: r.replace, target, flags=re.IGNORECASE)
    if r.remove_from > 0 and r.remove_count > 0:
        a = r.remove_from - 1
        target = target[:a] + target[a + r.remove_count:]
    target = _apply_case(target, r.case)
    target = r.prefix + target + r.suffix if not r.apply_to_ext else target
    if r.apply_to_ext:
        return target
    return target + ("." + new_ext if new_ext else "")


INVALID_CHARS = set('/\\:*?"<>|\0')


def preview(entries, rules: RenameRules, existing_names: set[str] | None = None) -> list[RenamePreview]:
    out = []
    for i, e in enumerate(entries):
        try:
            new = compute_new_name(e, i, rules)
            err = ""
        except re.error as ex:
            new, err = e.name, f"Invalid regex: {ex}"
        out.append(RenamePreview(e.name, new, err, e.path, e))
    # collisions
    renamed_old = {p.old for p in out}
    others = (existing_names or set()) - renamed_old
    seen: dict[str, int] = {}
    for p in out:
        key = p.new.lower()
        seen[key] = seen.get(key, 0) + 1
    for p in out:
        if p.error:
            continue
        if not p.new.strip():
            p.error = "Empty name"
        elif any(c in INVALID_CHARS for c in p.new):
            p.error = "Invalid character"
        elif seen[p.new.lower()] > 1:
            p.error = "Duplicate name"
        elif p.new in others:
            p.error = "Already exists"
    return out


def execute(provider, directory: str, previews: list[RenamePreview]) -> list[tuple[str, str]]:
    """Renomme en deux passes (via noms temporaires) pour gérer les permutations a<->b.
    Retourne la liste des erreurs [(nom, message)]."""
    import uuid
    errors = []
    todo = [p for p in previews if not p.error and p.new != p.old]
    temps = []
    for p in todo:
        tmp = provider.join(directory, f".fc_tmp_{uuid.uuid4().hex[:8]}_{p.old}")
        try:
            provider.rename(p.path, tmp)
            temps.append((p, tmp))
        except Exception as e:
            errors.append((p.old, str(e)))
    for p, tmp in temps:
        try:
            provider.rename(tmp, provider.join(directory, p.new))
        except Exception as e:
            errors.append((p.old, str(e)))
            try:
                provider.rename(tmp, p.path)
            except Exception:
                pass
    return errors
