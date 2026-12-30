#!/usr/bin/env python3
"""RC3c : range dans une appli Fuzzy (DAW Pulses, Hub, Quick Audio Editor) tout ce dont elle a besoin (Qt, libusb, hidapi...), pour l'utiliser
sur un Mac ou rien n'est installe. Lance par .github/workflows/mac-app.yml, apres la compilation.

    package_mac.py APP --plugins DOSSIER_PLUGINS_QT [--lib DOSSIER]...

- les bibliotheques vont dans Contents/Frameworks, les plugins de Qt dans Contents/PlugIns ;
- chaque programme les cherche par « @executable_path/../Frameworks » (vrai pour MacOS/ et pour Helpers/) ;
- tout est verifie (plus aucun chemin vers Homebrew), puis signe (signature locale, sans compte Apple).
Licence : GPLv3."""
import argparse
import os
import plistlib
import shutil
import subprocess
import sys
from pathlib import Path

OTOOL = os.environ.get('OTOOL', 'otool')
INSTALL_NAME_TOOL = os.environ.get('INSTALL_NAME_TOOL', 'install_name_tool')
CODESIGN = os.environ.get('CODESIGN', 'codesign')
PLUGIN_KINDS = ('platforms', 'styles', 'imageformats', 'iconengines')
INSIDE = '@executable_path/../Frameworks/'


def run(*args):
    r = subprocess.run([str(a) for a in args], capture_output=True, text=True)
    if r.returncode:
        sys.exit(f'ERROR: {" ".join(str(a) for a in args)}\n{r.stdout}{r.stderr}')
    return r.stdout


def own_id(file):
    """Nom d'une bibliotheque pour les autres (vide pour un programme ou un plugin sans nom)"""
    lines = run(OTOOL, '-D', file).splitlines()[1:]
    return lines[0].strip() if lines else ''


def needs(file):
    """Bibliotheques demandees par ce fichier (sans lui-meme ni celles du systeme)"""
    me = own_id(file)
    out = []
    for line in run(OTOOL, '-L', file).splitlines()[1:]:
        name = line.strip().split(' (')[0]
        if name and name != me and not name.startswith(('/usr/lib/', '/System/')) and name not in out:
            out.append(name)
    return out


def rpaths(file):
    out, inside = [], False
    for line in run(OTOOL, '-l', file).splitlines():
        line = line.strip()
        if line.startswith('cmd '):
            inside = line == 'cmd LC_RPATH'
        elif inside and line.startswith('path '):
            out.append(line[5:].split(' (offset')[0])
    return out


def make_writable(folder):
    """Homebrew et CMake livrent des fichiers en lecture seule (dont Info.plist) : il faut pouvoir les changer et les signer"""
    for p in [folder, *folder.rglob('*')]:
        if not p.is_symlink():
            p.chmod(p.stat().st_mode | 0o200)


class Packer:
    def __init__(self, app, libs):
        self.app = app
        self.frameworks = app / 'Contents' / 'Frameworks'
        self.libs = libs
        self.done = {}                    # fichier d'origine -> chemin dans l'appli (« @executable_path/... »)
        self.todo = []                    # (copie dans l'appli, fichier d'origine)
        self.copied = []                  # ce qu'il faudra signer, dans l'ordre

    def find(self, name, origin):
        """Le vrai fichier derriere un nom (@rpath, @loader_path ou chemin complet)"""
        here = origin.parent
        tries = []
        if name.startswith('@rpath/'):
            rest = name[7:]
            for r in rpaths(origin):
                tries.append(Path(r.replace('@loader_path', str(here)).replace('@executable_path', str(here))) / rest)
            tries += [d / rest for d in self.libs]
        elif name.startswith('@loader_path/'):
            tries.append(here / name[13:])
        elif name.startswith('@executable_path/'):
            tries.append(here / name[17:])
        else:
            tries.append(Path(name))
        tries += [d / Path(name).name for d in self.libs]
        for t in tries:
            if t.exists():
                return t.resolve()
        sys.exit(f'ERROR: {name} (needed by {origin}) not found, tried:\n  ' + '\n  '.join(map(str, tries)))

    def add(self, source, name):
        """Copie une bibliotheque (une seule fois) et rend son chemin dans l'appli"""
        if source in self.done:
            return self.done[source]
        framework = next((p for p in source.parents if p.suffix == '.framework'), None)
        if framework is not None:
            inner = source.relative_to(framework)                 # Versions/A/QtCore
            target = self.frameworks / framework.name / inner
            target.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(source, target)
            resources = source.parent / 'Resources'
            if resources.is_dir():
                shutil.copytree(resources, target.parent / 'Resources', dirs_exist_ok=True)
            top = self.frameworks / framework.name
            if inner.parts[0] == 'Versions':                      # les raccourcis habituels d'un framework
                for link, to in ((top / 'Versions' / 'Current', inner.parts[1]),
                                 (top / source.name, f'Versions/Current/{source.name}'),
                                 (top / 'Resources', 'Versions/Current/Resources')):
                    if not link.is_symlink():
                        link.symlink_to(to)
            path = f'{INSIDE}{framework.name}/{inner.as_posix()}'
            sign = top
        else:
            target = self.frameworks / Path(name).name
            self.frameworks.mkdir(parents=True, exist_ok=True)
            if target.exists():
                sys.exit(f'ERROR: two different libraries are called {target.name}')
            shutil.copy2(source, target)
            path = INSIDE + target.name
            sign = target
        target.chmod(0o755)
        self.done[source] = path
        self.copied.append(sign)
        run(INSTALL_NAME_TOOL, '-id', path, target)
        self.todo.append((target, source))
        return path

    def fix(self, file, origin):
        changes = []
        for name in needs(file):
            path = self.add(self.find(name, origin), name)
            if path != name:
                changes += ['-change', name, path]
        if changes:
            run(INSTALL_NAME_TOOL, *changes, file)

    def pack(self, plugins):
        contents = self.app / 'Contents'
        make_writable(self.app)
        programs = [p for d in ('MacOS', 'Helpers') if (contents / d).is_dir() for p in sorted((contents / d).iterdir()) if p.is_file()]
        for kind in PLUGIN_KINDS:
            for plugin in sorted((plugins / kind).glob('*.dylib')) if (plugins / kind).is_dir() else []:
                target = contents / 'PlugIns' / kind / plugin.name
                target.parent.mkdir(parents=True, exist_ok=True)
                shutil.copy2(plugin.resolve(), target)
                target.chmod(0o755)
                self.copied.append(target)
                self.todo.append((target, plugin.resolve()))
        if not (contents / 'PlugIns' / 'platforms' / 'libqcocoa.dylib').exists():
            sys.exit(f'ERROR: the Qt plugin libqcocoa.dylib is not in {plugins}')
        self.todo += [(p, p) for p in programs]
        while self.todo:
            self.fix(*self.todo.pop())
        (contents / 'Resources').mkdir(exist_ok=True)
        (contents / 'Resources' / 'qt.conf').write_text('[Paths]\nPlugins = PlugIns\n')
        plist = contents / 'Info.plist'
        info = plistlib.loads(plist.read_bytes())
        if (contents / 'Helpers').is_dir():                      # DAW Pulses et son moteur ; le Hub n'ecoute rien
            info.setdefault('NSMicrophoneUsageDescription', 'Fuzzy DAW Pulses records the audio input you choose in Settings > Audio.')
        if os.environ.get('MACOSX_DEPLOYMENT_TARGET'):
            info['LSMinimumSystemVersion'] = os.environ['MACOSX_DEPLOYMENT_TARGET']
        info['NSHighResolutionCapable'] = True
        plist.write_bytes(plistlib.dumps(info))
        make_writable(self.app)                                   # ce qui vient d'etre copie aussi
        return programs

    def check(self, programs):
        """Plus rien ne doit venir d'ailleurs que de l'appli ou du systeme"""
        files = programs + [p for d in ('Frameworks', 'PlugIns') for p in (self.app / 'Contents' / d).rglob('*')
                            if p.is_file() and not p.is_symlink() and (p.suffix == '.dylib' or p.parent.parent.name == 'Versions')]
        bad = []
        for f in files:
            for name in needs(f):
                inside = name.startswith(INSIDE) and (self.app / 'Contents' / 'Frameworks' / name[len(INSIDE):]).is_file()
                if not inside:
                    bad.append(f'{f.relative_to(self.app)} -> {name}')
        if bad:
            sys.exit('ERROR: the app still needs files from outside:\n  ' + '\n  '.join(bad))
        return len(files)

    def sign(self):
        main = plistlib.loads((self.app / 'Contents' / 'Info.plist').read_bytes())['CFBundleExecutable']
        extra = [p for p in sorted((self.app / 'Contents' / 'MacOS').iterdir()) if p.name != main]
        helpers = self.app / 'Contents' / 'Helpers'
        extra += sorted(helpers.iterdir()) if helpers.is_dir() else []
        for item in self.copied + extra + [self.app]:             # l'appli en dernier : elle scelle le tout
            run(CODESIGN, '--force', '--sign', '-', item)
        run(CODESIGN, '--verify', '--deep', '--strict', self.app)


def main():
    a = argparse.ArgumentParser()
    a.add_argument('app', type=Path)
    a.add_argument('--plugins', type=Path, required=True)
    a.add_argument('--lib', type=Path, action='append', default=[])
    o = a.parse_args()
    p = Packer(o.app.resolve(), o.lib)
    programs = p.pack(o.plugins)
    n = p.check(programs)
    p.sign()
    print(f'OK: {len(p.done)} libraries packed, {n} files checked, app signed')


if __name__ == '__main__':
    main()
