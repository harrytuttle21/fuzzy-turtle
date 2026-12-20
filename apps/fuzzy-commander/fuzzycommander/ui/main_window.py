"""Fenêtre principale : deux panneaux, menus, barre d'outils, barre F1–F10, gestionnaire de transferts."""
from __future__ import annotations

import base64
import os
import sys
import uuid

from PySide6.QtCore import QByteArray, QFileSystemWatcher, QObject, Qt, QTimer, Signal, Slot
from PySide6.QtGui import QAction, QActionGroup, QGuiApplication, QIcon, QKeySequence
from PySide6.QtWidgets import (QApplication, QDialog, QFileDialog, QHBoxLayout, QInputDialog, QLabel, QLineEdit,
                               QMainWindow, QMenu, QMessageBox, QProgressBar, QPushButton, QSplitter, QStatusBar,
                               QTextBrowser, QToolBar, QVBoxLayout, QWidget)

from .. import APP_NAME, PUBLISHER, VERSION
from ..core import archives as AR
from ..core import transfers as T
from ..i18n import tr
from ..settings import settings
from ..theme import apply_theme
from ..vfs import registry
from ..vfs import remote as remote_mod
from ..vfs.archive import ArchiveProvider, is_archive
from ..vfs.base import FileEntry, VfsError, human_size
from ..vfs.local import LOCAL
from ..vfs.results import ResultsProvider
from . import icons
from .common import (IS_MAC, confirm, error_box, fetch_to_temp, open_terminal, open_with_system,
                     reveal_in_file_manager, run_bg, run_external, run_with_progress)
from .dialogs import (AboutDialog, CompressDialog, ConflictDialog, CopyDialog, ErrorDialog, ExtractDialog,
                      FavoritesDialog)
from .panel import VIEW_DETAILS, VIEW_MEDIUM, VIEW_SMALL, FilePanel
from .transfers_window import TransfersWindow


class _Prompter(QObject):
    """Permet à un thread de travail de poser une question bloquante sur le thread UI."""
    ask = Signal(object)

    def __init__(self, parent):
        super().__init__()
        self.parent_w = parent
        self.ask.connect(self._ask, Qt.BlockingQueuedConnection)

    @Slot(object)
    def _ask(self, box):
        box["result"] = box["fn"]()

    def run(self, fn):
        from PySide6.QtCore import QThread
        if QThread.currentThread() is QApplication.instance().thread():
            return fn()
        box = {"fn": fn}
        self.ask.emit(box)
        return box.get("result")


class MainWindow(QMainWindow):
    def __init__(self):
        super().__init__()
        self.s = settings()
        self.setWindowTitle(f"{APP_NAME} — {PUBLISHER}")
        self.setWindowIcon(icons.app_icon())
        self.resize(1360, 820)

        self.transfers = T.TransferManager(int(self.s.get("max_concurrent", 2) or 2))
        self.transfers.global_limit = int(self.s["speed_limit_kbps"]) * 1024
        self.transfers.conflict.connect(self._on_conflict)
        self.transfers.error.connect(self._on_transfer_error)
        self.transfers.job_finished.connect(self._on_job_finished)
        self.transfers.job_updated.connect(self._update_transfer_indicator)
        self.transfers_win = None
        self._edit_watch = QFileSystemWatcher(self)
        self._edit_watch.fileChanged.connect(self._on_edited_file_changed)
        self._edits = {}  # chemin local temp -> (provider, chemin distant)

        self.prompter = _Prompter(self)
        remote_mod.host_key_prompt = self._host_key_prompt
        from .. import secrets
        secrets.master_prompt = self._master_prompt

        # panneaux
        self.left = FilePanel("left", self)
        self.right = FilePanel("right", self)
        for p in (self.left, self.right):
            p.activated.connect(self.set_active_panel)
        self.splitter = QSplitter(Qt.Horizontal)
        self.splitter.addWidget(self.left)
        self.splitter.addWidget(self.right)
        self.splitter.setChildrenCollapsible(False)
        self._active = self.left

        # barre F1–F10
        self.fkey_bar = QWidget()
        fl = QHBoxLayout(self.fkey_bar)
        fl.setContentsMargins(4, 2, 4, 2)
        fl.setSpacing(3)
        self.fkey_buttons = []
        for i in range(10):
            b = QPushButton()
            b.setFocusPolicy(Qt.NoFocus)
            b.clicked.connect(lambda _=False, k=f"F{i + 1}": self.run_fkey(k))
            fl.addWidget(b)
            self.fkey_buttons.append(b)

        central = QWidget()
        cl = QVBoxLayout(central)
        cl.setContentsMargins(4, 4, 4, 0)
        cl.setSpacing(3)
        cl.addWidget(self.splitter, 1)
        cl.addWidget(self.fkey_bar)
        self.setCentralWidget(central)

        # barre d'état : indicateur de transferts
        sb = QStatusBar()
        self.setStatusBar(sb)
        self.tr_btn = QPushButton(icons.glyph_icon("transfers"), tr("No transfer"))
        self.tr_btn.setFlat(True)
        self.tr_btn.setFocusPolicy(Qt.NoFocus)
        self.tr_btn.clicked.connect(self.show_transfers)
        self.tr_btn.setStyleSheet("text-align: left; padding-left: 4px;")
        # largeur fixe calculée sur le texte le plus long possible : plus de redimensionnement pendant un transfert
        fm = self.tr_btn.fontMetrics()
        longest = max((tr("{n} transfer(s) — {p} % — {s}/s", n=99, p=100, s="999.9 MB"), tr("No transfer")), key=fm.horizontalAdvance)
        self.tr_btn.setFixedWidth(fm.horizontalAdvance(longest) + 44)
        self.tr_bar = QProgressBar()
        self.tr_bar.setFixedSize(160, 14)
        self.tr_bar.setTextVisible(False)
        sp = self.tr_bar.sizePolicy()
        sp.setRetainSizeWhenHidden(True)   # la barre garde sa place même masquée
        self.tr_bar.setSizePolicy(sp)
        self.tr_bar.hide()
        sb.addPermanentWidget(self.tr_bar)
        sb.addPermanentWidget(self.tr_btn)

        self._build_actions()
        self._build_menus()
        self.toolbar = QToolBar(tr("Toolbar"))
        self.toolbar.setObjectName("main_toolbar")
        self.toolbar.setMovable(False)
        self.toolbar.setToolButtonStyle(Qt.ToolButtonIconOnly)
        from PySide6.QtCore import QSize
        self.toolbar.setIconSize(QSize(22, 22))
        self.addToolBar(Qt.TopToolBarArea, self.toolbar)
        self._build_toolbar()
        self._update_fkey_bar()
        self.restore_session()

    # =========================================================================== commandes
    def _cmd(self, cid, label, fn, shortcut=None, checkable=False):
        a = QAction(icons.glyph_icon(cid) if cid in icons.GLYPHS else QIcon(), label, self)
        a.setData(cid)
        if shortcut:
            if isinstance(shortcut, (list, tuple)):
                a.setShortcuts([QKeySequence(s) for s in shortcut])
            else:
                a.setShortcut(QKeySequence(shortcut))
            a.setShortcutContext(Qt.WindowShortcut)
        a.setCheckable(checkable)
        a.triggered.connect(lambda checked=False: fn())
        self.addAction(a)
        self.cmds[cid] = a
        return a

    def _build_actions(self):
        self.cmds: dict[str, QAction] = {}
        c = self._cmd
        # F-keys : raccourcis attribués dynamiquement (configurables)
        c("help", tr("Help / keyboard shortcuts"), self.show_help)
        c("rename", tr("Rename"), self.rename_entry, "Shift+F6")
        c("view", tr("View"), self.view_current)
        c("edit", tr("Edit"), self.edit_current)
        c("copy", tr("Copy"), lambda: self.copy_move("copy"))
        c("move", tr("Move"), lambda: self.copy_move("move"))
        c("mkdir", tr("New folder"), self.make_dir)
        c("delete", tr("Delete"), lambda: self.delete_selected(False), ["Del", "Ctrl+Backspace"] if IS_MAC else "Del")
        c("delete_permanent", tr("Delete permanently"), lambda: self.delete_selected(True), "Shift+F8")
        c("terminal", tr("Open terminal here"), self.open_terminal_here)
        c("quit", tr("Quit"), self.close, QKeySequence.Quit if not IS_MAC else None)
        c("refresh", tr("Refresh"), lambda: self.active_tab().reload(), ["Ctrl+R"])
        c("batch_rename", tr("Batch rename…"), self.batch_rename, "Ctrl+M")
        c("compress", tr("Compress…"), self.compress, "Alt+F5")
        c("extract", tr("Extract…"), self.extract, "Alt+F9")
        c("test_archive", tr("Test archive"), self.test_archive)
        c("new_file", tr("New file"), self.new_file, "Shift+F4")
        c("search", tr("Advanced search…"), self.open_search, ["Alt+F7", "Ctrl+Shift+F"])
        c("sync", tr("Synchronize folders…"), self.open_sync, "Ctrl+Shift+Y")
        c("diff", tr("Compare files (diff)…"), self.diff_selected, "Ctrl+Shift+D")
        c("transfers", tr("Transfer manager"), self.show_transfers, "Ctrl+Shift+T")
        c("error_log", tr("Error log"), lambda: self.show_transfers(log=True))
        c("sites", tr("Site manager…"), self.open_site_manager, "Ctrl+K")
        c("quick_connect", tr("Quick connect…"), self.quick_connect, "Ctrl+Shift+K")
        c("disconnect", tr("Disconnect"), lambda: self.disconnect_panel(self.active_panel()))
        c("favorites", tr("Favorites…"), self.popup_favorites, "Ctrl+B")
        c("add_favorite", tr("Add current folder to favorites"), self.add_favorite, "Ctrl+Shift+B")
        c("manage_favorites", tr("Manage favorites…"), self.manage_favorites)
        c("toggle_hidden", tr("Show hidden files"), self.toggle_hidden, "Ctrl+Shift+.", checkable=True)
        self.cmds["toggle_hidden"].setChecked(self.s["show_hidden"])
        c("dirs_first", tr("Folders first"), self.toggle_dirs_first, checkable=True)
        self.cmds["dirs_first"].setChecked(self.s["dirs_first"])
        c("swap_panels", tr("Swap panels"), self.swap_panels, "Ctrl+U")
        c("single_panel", tr("Single panel view"), self.toggle_single_panel, "Ctrl+Shift+1", checkable=True)
        c("same_path", tr("Same folder in the other panel"), self.same_path, "Ctrl+Shift+O")
        c("select_all", tr("Select all"), lambda: self.active_tab().select_all(), "Ctrl+A")
        c("deselect_all", tr("Deselect all"), lambda: self.active_tab().deselect_all(), "Ctrl+Shift+A")
        c("invert", tr("Invert selection"), lambda: self.active_tab().invert_selection(), "Ctrl+I")
        c("select_pattern", tr("Select by pattern…"), lambda: self.select_pattern(True), ["+", "Ctrl+="])
        c("deselect_pattern", tr("Deselect by pattern…"), lambda: self.select_pattern(False), ["-", "Ctrl+-"])
        c("select_newer", tr("Select newer files than the opposite panel"), self.select_newer, "Ctrl+Shift+N")
        c("calc_size", tr("Compute folder sizes"), lambda: self.active_tab().calc_all_sizes(), "Alt+Shift+Return")
        c("view_details", tr("Detailed list"), lambda: self.set_view(VIEW_DETAILS), "Ctrl+1", checkable=True)
        c("view_small", tr("Small icons"), lambda: self.set_view(VIEW_SMALL), "Ctrl+2", checkable=True)
        c("view_medium", tr("Medium icons"), lambda: self.set_view(VIEW_MEDIUM), "Ctrl+3", checkable=True)
        grp = QActionGroup(self)
        for k in ("view_details", "view_small", "view_medium"):
            grp.addAction(self.cmds[k])
        self.cmds["view_details"].setChecked(True)
        for col, cid, label, sc in ((0, "sort_name", tr("Sort by name"), "Ctrl+F3"), (1, "sort_ext", tr("Sort by extension"), "Ctrl+F4"),
                                    (3, "sort_date", tr("Sort by date"), "Ctrl+F5"), (2, "sort_size", tr("Sort by size"), "Ctrl+F6")):
            c(cid, label, lambda col=col: self.sort_by(col), sc)
        c("new_tab", tr("New tab"), lambda: self.active_panel().duplicate_tab(), "Ctrl+T")
        c("close_tab", tr("Close tab"), self.close_current_tab, "Ctrl+W")
        c("next_tab", tr("Next tab"), lambda: self._cycle_tab(1), "Ctrl+Tab")
        c("prev_tab", tr("Previous tab"), lambda: self._cycle_tab(-1), "Ctrl+Shift+Tab")
        c("pin_tab", tr("Pin / unpin tab"), lambda: self.active_panel().toggle_pin(self.active_tab()))
        c("palette", tr("Command palette…"), self.open_palette, "Ctrl+Shift+P")
        c("settings", tr("Preferences…"), self.open_settings, QKeySequence.Preferences if IS_MAC else "Ctrl+,")
        c("customize_toolbar", tr("Customize toolbar…"), lambda: self.open_settings(4))
        c("customize_fkeys", tr("Configure F1–F10 keys…"), lambda: self.open_settings(3))
        c("about", tr("About {app}", app=APP_NAME), self.show_about)
        self.cmds["about"].setMenuRole(QAction.AboutRole)
        self.cmds["settings"].setMenuRole(QAction.PreferencesRole)
        self.cmds["quit"].setMenuRole(QAction.QuitRole)
        c("quick_filter", tr("Quick filter"), lambda: self.active_tab().start_quick("filter"), "Ctrl+F")
        c("copy_path", tr("Copy path"), self.copy_paths, "Ctrl+Shift+C")
        c("clip_copy", tr("Copy to clipboard"), lambda: self.clip_copy(False), "Ctrl+C")
        c("clip_cut", tr("Cut"), lambda: self.clip_copy(True), "Ctrl+X")
        c("paste", tr("Paste (hold Shift to move)"), lambda: self.paste(), "Ctrl+V")
        c("paste_move", tr("Paste and move"), lambda: self.paste(move=True), ["Ctrl+Shift+V", "Ctrl+Alt+V"])
        c("reveal", tr("Show in Finder") if IS_MAC else tr("Show in file explorer"), self.reveal, "Ctrl+Shift+R")
        c("open", tr("Open with default application"), self.open_system_current, "Ctrl+Return")
        c("back", tr("Back"), lambda: self.active_tab().go_back(), "Alt+Left" if not IS_MAC else "Ctrl+[")
        c("forward", tr("Forward"), lambda: self.active_tab().go_forward(), "Alt+Right" if not IS_MAC else "Ctrl+]")
        c("up", tr("Parent folder"), lambda: self.active_tab().go_up(), "Ctrl+Up" if IS_MAC else "Alt+Up")
        c("home", tr("Home folder"), lambda: self.active_tab().navigate(LOCAL, LOCAL.home()), "Ctrl+Shift+H")
        c("properties", tr("Properties / size"), self.properties, "Alt+Return")
        c("context_menu", tr("Context menu"), self.context_menu_key, "Shift+F10")
        for th, label in (("system", tr("System theme")), ("dark", tr("Dark theme")), ("light", tr("Light theme"))):
            c(f"theme_{th}", label, lambda th=th: self.set_theme(th), checkable=True)
        tg = QActionGroup(self)
        for th in ("system", "dark", "light"):
            tg.addAction(self.cmds[f"theme_{th}"])
        self.cmds[f"theme_{self.s['theme']}"].setChecked(True)

    def command_labels(self) -> dict[str, str]:
        return {cid: a.text().replace("&", "") for cid, a in self.cmds.items()
                if not cid.startswith("theme_") and cid not in ("context_menu",)}

    def _build_menus(self):
        mb = self.menuBar()
        mb.clear()
        A = self.cmds

        def menu(title, ids):
            m = mb.addMenu(title)
            for i in ids:
                if i == "|":
                    m.addSeparator()
                elif isinstance(i, tuple):
                    sub = m.addMenu(i[0])
                    for j in i[1]:
                        sub.addSeparator() if j == "|" else sub.addAction(A[j])
                else:
                    m.addAction(A[i])
            return m
        menu(tr("&File"), ["new_tab", "close_tab", "|", "mkdir", "new_file", "|", "open", "view", "edit", "|",
                           "copy", "move", "rename", "batch_rename", "delete", "delete_permanent", "|",
                           "compress", "extract", "test_archive", "|", "clip_copy", "clip_cut", "paste", "paste_move", "|",
                           "properties", "copy_path", "reveal", "|", "quit"])
        menu(tr("&Selection"), ["select_all", "deselect_all", "invert", "|", "select_pattern", "deselect_pattern",
                                "select_newer", "|", "calc_size", "quick_filter"])
        menu(tr("&View"), ["view_details", "view_small", "view_medium", "|",
                           (tr("Sort"), ["sort_name", "sort_ext", "sort_date", "sort_size", "|", "dirs_first"]),
                           "toggle_hidden", "|", "single_panel", "swap_panels", "same_path", "|",
                           (tr("Theme"), ["theme_system", "theme_dark", "theme_light"]),
                           "|", "back", "forward", "up", "home", "refresh", "|", "next_tab", "prev_tab", "pin_tab"])
        menu(tr("&Commands"), ["palette", "|", "search", "sync", "diff", "|", "terminal", "|", "transfers", "error_log"])
        self.fav_menu = mb.addMenu(tr("F&avorites"))
        self.fav_menu.aboutToShow.connect(lambda: self.fill_favorites_menu(self.fav_menu, None))
        self.conn_menu = mb.addMenu(tr("C&onnections"))
        self.conn_menu.aboutToShow.connect(lambda: self.fill_sites_menu(self.conn_menu, None))
        menu(tr("&Tools"), ["settings", "customize_toolbar", "customize_fkeys"])
        menu(tr("&Help"), ["help", "|", "about"])

    def _build_toolbar(self):
        self.toolbar.clear()
        for cid in self.s["toolbar"]:
            if cid == "|":
                self.toolbar.addSeparator()
            elif cid == "favorites":
                a = self.toolbar.addAction(icons.glyph_icon("favorites"), tr("Favorites"))
                a.triggered.connect(self.popup_favorites)
            elif cid == "sites":
                a = self.toolbar.addAction(icons.glyph_icon("sites"), tr("Connections"))
                a.triggered.connect(self.popup_sites)
            elif cid in self.cmds:
                self.toolbar.addAction(self.cmds[cid])
        sp = QWidget()
        from PySide6.QtWidgets import QSizePolicy
        sp.setSizePolicy(QSizePolicy.Expanding, QSizePolicy.Preferred)
        self.toolbar.addWidget(sp)
        self.toolbar.addAction(self.cmds["palette"])
        self.toolbar.addAction(self.cmds["settings"])

    def _update_fkey_bar(self):
        # retirer les anciens raccourcis F-keys puis réattribuer selon la configuration
        for a in self.cmds.values():
            keep = [sc for sc in a.shortcuts() if not sc.toString().startswith("F") or "+" in sc.toString()]
            if len(keep) != len(a.shortcuts()):
                a.setShortcuts(keep)
        if not hasattr(self, "_ext_fkey_actions"):
            self._ext_fkey_actions = []
        for a in self._ext_fkey_actions:
            self.removeAction(a)
        self._ext_fkey_actions = []
        labels = self.command_labels()
        for i, b in enumerate(self.fkey_buttons):
            key = f"F{i + 1}"
            conf = self.s["fkeys"].get(key, {})
            if conf.get("type") == "internal" and conf.get("command") in self.cmds:
                a = self.cmds[conf["command"]]
                a.setShortcuts(a.shortcuts() + [QKeySequence(key)])
                label = conf.get("label") or labels.get(conf["command"], conf["command"])
                b.setIcon(a.icon())
            else:
                a = QAction(self)
                a.setShortcut(QKeySequence(key))
                a.triggered.connect(lambda _=False, k=key: self.run_fkey(k))
                self.addAction(a)
                self._ext_fkey_actions.append(a)
                label = conf.get("label") or (os.path.basename(conf.get("command", "").split(" ")[0]) or "—")
                b.setIcon(icons.glyph_icon("terminal"))
            b.setText(f"{key}  {label}")
            b.setToolTip(conf.get("command", ""))

    def run_fkey(self, key: str):
        conf = self.s["fkeys"].get(key, {})
        if conf.get("type") == "internal":
            a = self.cmds.get(conf.get("command"))
            if a:
                a.trigger()
            return
        cmd = conf.get("command", "").strip()
        if not cmd:
            return
        try:
            run_external(cmd, self._context_vars(), self.active_tab().path if self.active_tab().provider.is_local else None)
        except Exception as e:
            self.show_error(tr("Unable to run: {c}\n\n{e}", c=cmd, e=e))

    def _context_vars(self):
        t, o = self.active_tab(), self.opposite_panel().tab()
        files = []
        for e in t.selected_entries():
            p, path = self.real_source(t, e)
            lp = p.local_path(path)
            if lp:
                files.append(lp)
        return {"%P": t.path if t.provider.is_local else "", "%O": o.path if o.provider.is_local else "", "%F": files}

    # =========================================================================== panneaux
    def active_panel(self) -> FilePanel:
        return self._active

    def opposite_panel(self) -> FilePanel:
        return self.right if self._active is self.left else self.left

    def active_tab(self):
        return self._active.tab()

    def set_active_panel(self, panel):
        if panel is self._active and panel.is_active():
            return
        self._active = panel
        self.left.set_active(panel is self.left)
        self.right.set_active(panel is self.right)
        mode = self.active_tab().view_mode if self.active_tab() else VIEW_DETAILS
        self.cmds[{"details": "view_details", "small": "view_small", "medium": "view_medium"}[mode]].setChecked(True)

    def switch_panel(self):
        other = self.opposite_panel()
        if not other.isVisible():
            return
        self.set_active_panel(other)
        other.tab().focus_view()

    def swap_panels(self):
        lt = [t.state() for t in self.left.tab_list()]
        rt = [t.state() for t in self.right.tab_list()]
        ls = [(t.provider, t.path, t.view_mode, t.pinned) for t in self.left.tab_list()]
        rs = [(t.provider, t.path, t.view_mode, t.pinned) for t in self.right.tab_list()]
        li, ri = self.left.tabs.currentIndex(), self.right.tabs.currentIndex()
        for panel, states, cur in ((self.left, rs, ri), (self.right, ls, li)):
            old = panel.tab_list()
            for p, path, view, pinned in states:
                panel.add_tab(p, path, view, pinned, activate=False)
            for t in old:
                panel.tabs.removeTab(panel.tabs.indexOf(t))
                t.deleteLater()
            panel.tabs.setCurrentIndex(max(0, min(cur, panel.tabs.count() - 1)))
        self.set_active_panel(self.opposite_panel())

    def toggle_single_panel(self):
        single = self.cmds["single_panel"].isChecked()
        self.opposite_panel().setVisible(not single)
        self.s["single_panel"] = single

    def same_path(self):
        t = self.active_tab()
        self.opposite_panel().tab().navigate(t.provider, t.path)

    def set_view(self, mode):
        self.active_tab().set_view_mode(mode)

    def sort_by(self, col):
        t = self.active_tab()
        order = Qt.DescendingOrder if (t.model.sort_col == col and t.model.sort_order == Qt.AscendingOrder) else Qt.AscendingOrder
        t.table.horizontalHeader().setSortIndicator(col, order)
        t.model.sort(col, order)

    def toggle_hidden(self):
        on = self.cmds["toggle_hidden"].isChecked()
        self.s["show_hidden"] = on
        for p in (self.left, self.right):
            for t in p.tab_list():
                t.model.show_hidden = on
                t.model.refresh_view()
                t._select_after_load()

    def toggle_dirs_first(self):
        on = self.cmds["dirs_first"].isChecked()
        self.s["dirs_first"] = on
        for p in (self.left, self.right):
            for t in p.tab_list():
                t.model.dirs_first = on
                t.model.refresh_view()

    def close_current_tab(self):
        p = self.active_panel()
        p.close_tab(p.tabs.currentIndex())

    def _cycle_tab(self, d):
        p = self.active_panel()
        n = p.tabs.count()
        p.tabs.setCurrentIndex((p.tabs.currentIndex() + d) % n)
        p.tab().focus_view()

    def set_theme(self, theme):
        self.s["theme"] = theme
        apply_theme(QApplication.instance(), theme)
        self.refresh_theme()

    def refresh_theme(self):
        icons.clear_cache()
        for cid, a in self.cmds.items():
            if cid in icons.GLYPHS:
                a.setIcon(icons.glyph_icon(cid))
        self._build_toolbar()
        self._update_fkey_bar()
        for p in (self.left, self.right):
            p.set_active(p is self._active)
            for b, ic in ((p.back_btn, "back"), (p.fwd_btn, "forward"), (p.up_btn, "up"), (p.refresh_btn, "refresh"),
                          (p.fav_btn, "favorites"), (p.site_btn, "sites"), (p.disc_btn, "disconnect"),
                          (p.home_btn, "home")):
                b.setIcon(icons.glyph_icon(ic))

    # =========================================================================== sources / emplacements
    def real_source(self, tab, entry) -> tuple:
        """(provider, chemin réel) — résout les entrées d'un panneau de résultats de recherche."""
        if isinstance(tab.provider, ResultsProvider):
            return tab.provider.real(entry.path)
        return tab.provider, entry.path

    def go_to_location(self, panel, text: str):
        if not text:
            return
        tab = panel.tab()
        try:
            if "::" in text and not text.startswith(("sftp://", "ftp://", "ftps://", "webdav://")):
                arc, _, inner = text.partition("::")
                text = f"arc://{arc}::{inner or '/'}"
            scheme, ident, path = registry.parse_url(text)
            if scheme in registry.REMOTE_SCHEMES and not self._site(ident):
                # connexion ad hoc : sftp://user@host:port/chemin
                site = self._adhoc_site(scheme, ident)
                prov = self.connect_site(site)
                if prov is None:
                    return
                tab.navigate(prov, path if path != "/" or not site.get("initial_path") else site["initial_path"])
                return
            if scheme == "file":
                p = os.path.expanduser(text)
                if os.path.isfile(p):
                    if is_archive(p):
                        self.open_archive(tab, p)
                        return
                    tab.navigate(LOCAL, os.path.dirname(p), select_name=os.path.basename(p))
                    return
            prov, path = registry.resolve(text, self._site, self.connect_site)
            tab.navigate(prov, path)
        except Exception as e:
            self.show_error(str(e))
        tab.focus_view()

    def _adhoc_site(self, scheme, ident):
        user, _, hostport = ident.rpartition("@")
        host, _, port = hostport.partition(":")
        return {"id": "adhoc-" + uuid.uuid4().hex[:8], "name": hostport, "protocol": scheme, "host": host,
                "port": int(port) if port.isdigit() else {"sftp": 22, "webdav": 443}.get(scheme, 21),
                "user": user, "save_password": False, "passive": True}

    def _site(self, sid):
        return next((s for s in self.s["sites"] if s.get("id") == sid), None)

    # =========================================================================== connexions distantes
    def _host_key_prompt(self, host, ktype, fp, changed):
        def ask():
            msg = tr("The authenticity of host <b>{h}</b> cannot be established.<br><br>{t} key fingerprint (MD5):<br>"
                     "<code>{fp}</code><br><br>Trust this host and remember its key?", h=host, t=ktype, fp=fp)
            return QMessageBox.question(self, tr("Unknown host key"), msg) == QMessageBox.Yes
        return self.prompter.run(ask)

    def _master_prompt(self, create, retry):
        def ask():
            if create:
                QMessageBox.information(self, tr("Password vault"),
                                        tr("Choose a master password to protect the saved site passwords. "
                                           "It will be asked once per session."))
                for _ in range(3):
                    a, ok = QInputDialog.getText(self, tr("Password vault"), tr("New master password:"), QLineEdit.Password)
                    if not ok or not a:
                        return None
                    b, ok = QInputDialog.getText(self, tr("Password vault"), tr("Confirm the master password:"),
                                                 QLineEdit.Password)
                    if not ok:
                        return None
                    if a == b:
                        return a
                    QMessageBox.warning(self, tr("Password vault"), tr("The passwords do not match."))
                return None
            msg = tr("Master password of the password vault:")
            if retry:
                msg = tr("Wrong master password.") + "\n" + msg
            pw, ok = QInputDialog.getText(self, tr("Password vault"), msg, QLineEdit.Password)
            return pw if ok and pw else None
        return self.prompter.run(ask)

    def connect_site(self, site, password=None, quiet=False):
        from .. import secrets
        from ..vfs.base import AuthError
        saved = secrets.get_password(site)
        if password is None and not saved and site.get("protocol") != "sftp" and \
                (site.get("user") or "anonymous") != "anonymous" and not quiet:
            password = self._ask_password(site)
            if password is None:
                return None
        timeout = int(self.s["network_timeout"])
        for attempt in range(3):
            try:
                prov = run_with_progress(self, tr("Connecting to {h}…", h=site.get("host")),
                                         lambda: remote_mod.make_remote(site, timeout, password))
                break
            except AuthError as e:
                if quiet or attempt == 2:
                    if not quiet:
                        self.show_error(tr("Connection to {h} failed:\n{e}", h=site.get("host"), e=e))
                    return None
                password = self._ask_password(site, retry=password is not None or bool(saved))
                if password is None:
                    return None
            except Exception as e:
                if not quiet:
                    self.show_error(tr("Connection to {h} failed:\n{e}", h=site.get("host"), e=e))
                return None
        registry.register(prov)
        return prov

    def _ask_password(self, site, retry=False):
        msg = tr("Password for {u}@{h}:", u=site.get("user", ""), h=site.get("host", ""))
        if retry:
            msg = tr("Authentication failed.") + "\n" + msg
        pw, ok = QInputDialog.getText(self, tr("Password"), msg, QLineEdit.Password)
        return pw if ok else None

    def open_site_in_panel(self, site, panel=None, password=None):
        panel = panel or self.active_panel()
        prov = registry.get(f"{site['protocol']}:{site['id']}")
        if prov is None:
            prov = self.connect_site(site, password)
        if prov is None:
            return
        path = site.get("initial_path") or prov.home()
        t = panel.tab()
        if t.provider.is_local and t.path == LOCAL.home() and t.hist_idx <= 0:
            t.navigate(prov, path)
        else:
            panel.add_tab(prov, path)
        self.set_active_panel(panel)

    def disconnect_panel(self, panel):
        t = panel.tab()
        p = t.provider
        if p.is_local:
            return
        for pan in (self.left, self.right):
            for tab in pan.tab_list():
                if tab.provider is p:
                    tab.navigate(LOCAL, LOCAL.home(), force=True)
        registry.unregister(p)
        self.statusBar().showMessage(tr("Disconnected from {n}", n=p.display_name()), 4000)

    def fill_sites_menu(self, menu: QMenu, panel):
        from .site_manager import PROTO_COLORS
        menu.clear()
        menu.addAction(self.cmds["sites"])
        menu.addAction(self.cmds["quick_connect"])
        if any(not p.is_local and p.scheme not in ("arc", "results") for p in registry.all_open()):
            menu.addAction(self.cmds["disconnect"])
        menu.addSeparator()
        sm = None
        for s in self.s["sites"]:
            a = menu.addAction(f"{s.get('name')}   ({s.get('protocol', '').upper()})")
            a.setIcon(self._proto_icon(s.get("protocol")))
            a.triggered.connect(lambda _=False, s=s: self.open_site_in_panel(s, panel))
        if not self.s["sites"]:
            a = menu.addAction(tr("(no site saved)"))
            a.setEnabled(False)

    def _proto_icon(self, proto):
        from PySide6.QtGui import QColor, QIcon, QPainter, QPixmap
        from .site_manager import PROTO_COLORS
        pm = QPixmap(12, 12)
        pm.fill(Qt.transparent)
        p = QPainter(pm)
        p.setRenderHint(QPainter.Antialiasing)
        p.setBrush(QColor(PROTO_COLORS.get(proto, "#888")))
        p.setPen(Qt.NoPen)
        p.drawEllipse(1, 1, 10, 10)
        p.end()
        return QIcon(pm)

    def popup_sites(self):
        m = QMenu(self)
        self.fill_sites_menu(m, self.active_panel())
        m.exec(self.cursor().pos())

    def open_site_manager(self):
        from .site_manager import SiteManager
        dlg = SiteManager(self.s["sites"], self)
        if dlg.exec() == QDialog.Accepted:
            self.s["sites"] = dlg.sites
            dlg.commit_secrets()
            self.s.save()
            if dlg.connect_site:
                site = self._site(dlg.connect_site["id"])
                self.open_site_in_panel(site, password=dlg.session_password(site) if not site.get("save_password", True) else None)

    def quick_connect(self):
        text, ok = QInputDialog.getText(self, tr("Quick connect"),
                                        tr("URL (e.g. sftp://user@host:22/path, ftp://user@host, "
                                           "webdav://user@host):"), QLineEdit.Normal, "sftp://")
        if ok and text.strip():
            self.go_to_location(self.active_panel(), text.strip())

    # =========================================================================== favoris
    def fill_favorites_menu(self, menu: QMenu, panel):
        menu.clear()
        menu.addAction(self.cmds["add_favorite"])
        menu.addAction(self.cmds["manage_favorites"])
        menu.addSeparator()
        # emplacements standard
        std = QMenu(tr("Standard locations"), menu)
        from PySide6.QtCore import QStandardPaths as SP
        for loc, label in ((SP.HomeLocation, tr("Home")), (SP.DesktopLocation, tr("Desktop")),
                           (SP.DocumentsLocation, tr("Documents")), (SP.DownloadLocation, tr("Downloads")),
                           (SP.PicturesLocation, tr("Pictures")), (SP.MusicLocation, tr("Music")),
                           (SP.MoviesLocation, tr("Videos"))):
            p = SP.writableLocation(loc)
            if p and os.path.isdir(p):
                std.addAction(icons.folder_icon(), label, lambda p=p: self._goto_fav(panel, p))
        if IS_MAC and os.path.isdir("/Applications"):
            std.addAction(icons.folder_icon(), tr("Applications"), lambda: self._goto_fav(panel, "/Applications"))
        menu.addMenu(std)
        menu.addSeparator()
        for fav in self.s["favorites"]:
            a = menu.addAction(icons.glyph_icon("favorites"), fav.get("name") or fav.get("url"))
            a.setToolTip(fav.get("url"))
            a.triggered.connect(lambda _=False, u=fav.get("url"): self._goto_fav(panel, u))

    def _goto_fav(self, panel, url):
        panel = panel or self.active_panel()
        self.go_to_location(panel, url)
        self.set_active_panel(panel)

    def popup_favorites(self):
        m = QMenu(self)
        self.fill_favorites_menu(m, self.active_panel())
        p = self.active_panel()
        m.exec(p.fav_btn.mapToGlobal(p.fav_btn.rect().bottomLeft()))

    def add_favorite(self):
        t = self.active_tab()
        if isinstance(t.provider, ResultsProvider):
            return
        url = t.location_url() if t.provider.scheme != "arc" else t.provider.url(t.path)
        name, ok = QInputDialog.getText(self, tr("Add to favorites"), tr("Name:"), QLineEdit.Normal,
                                        t.provider.basename(t.path) or url)
        if ok:
            self.s["favorites"].append({"name": name or url, "url": url})
            self.s.save()

    def manage_favorites(self):
        dlg = FavoritesDialog(self, self.s["favorites"])
        if dlg.exec() == QDialog.Accepted:
            self.s["favorites"] = dlg.favorites()
            self.s.save()

    # =========================================================================== ouverture
    def open_entry(self, panel, tab, e: FileEntry):
        self.set_active_panel(panel)
        if e is tab.model.parent_entry:
            tab.go_up()
            return
        prov, path = self.real_source(tab, e)
        if e.is_dir:
            if isinstance(tab.provider, ResultsProvider):
                tab.navigate(prov, path)
            else:
                tab.navigate(tab.provider, e.path)
            return
        if is_archive(e.name):
            try:
                lp = prov.local_path(path) or fetch_to_temp(prov, path, self)
                self.open_archive(tab, lp)
            except Exception as ex:
                self.show_error(str(ex))
            return
        self.open_system(prov, path)

    def open_archive(self, tab, local_path):
        key = f"arc:{local_path}"
        ap = registry.get(key)
        if ap is None:
            try:
                ap = run_with_progress(self, tr("Reading archive…"), lambda: ArchiveProvider(local_path))
            except Exception as e:
                self.show_error(str(e))
                return
            registry.register(ap)
        tab.navigate(ap, "/")

    def open_system(self, prov, path):
        try:
            lp = prov.local_path(path) or fetch_to_temp(prov, path, self)
            open_with_system(lp)
        except Exception as e:
            self.show_error(str(e))

    def open_system_current(self):
        t = self.active_tab()
        for e in t.selected_entries():
            self.open_system(*self.real_source(t, e))

    def view_current(self):
        t = self.active_tab()
        e = t.current_entry()
        if e is None or e is t.model.parent_entry:
            return
        if e.is_dir:
            t.calc_dir_size(e)
            return
        prov, path = self.real_source(t, e)
        self.view_file(prov, path, e.name)

    def view_file(self, prov, path, name):
        from .viewer import ViewerWindow
        try:
            lp = prov.local_path(path) or fetch_to_temp(prov, path, self)
        except Exception as ex:
            self.show_error(str(ex))
            return
        try:
            w = ViewerWindow(lp, name, self, self.s["text_wrap"])
            w.show()
        except Exception as ex:
            self.show_error(tr("Unable to preview this file: {e}", e=ex))

    def edit_current(self):
        t = self.active_tab()
        e = t.current_entry()
        if e is None or e.is_dir:
            return
        prov, path = self.real_source(t, e)
        try:
            lp = prov.local_path(path)
            if lp is None:
                if not prov.writable:
                    lp = fetch_to_temp(prov, path, self)
                else:
                    lp = fetch_to_temp(prov, path, self)
                    self._edits[lp] = (prov, path)
                    self._edit_watch.addPath(lp)
                    self.statusBar().showMessage(tr("Editing a remote file: changes will be uploaded on save."), 6000)
            ed = self.s["external_editor"]
            if ed:
                ctx = {"%P": os.path.dirname(lp), "%O": "", "%F": [lp]}
                run_external(ed if "%F" in ed else ed + " %F", ctx)
            else:
                open_with_system(lp)
        except Exception as ex:
            self.show_error(str(ex))

    def _on_edited_file_changed(self, lp):
        if lp not in self._edits or not os.path.exists(lp):
            return
        if lp not in self._edit_watch.files():
            self._edit_watch.addPath(lp)  # certains éditeurs remplacent le fichier
        prov, path = self._edits[lp]
        if not confirm(self, tr("The file {n} was modified. Upload it to the server?", n=os.path.basename(lp))):
            return
        job = T.Job("copy", [(LOCAL, lp)], prov, prov.parent(path), dst_names={lp: prov.basename(path)},
                    title=tr("Upload {n}", n=os.path.basename(lp)))
        job.conflict_policy = T.OVERWRITE
        self.transfers.add(job)

    # =========================================================================== opérations
    def _need_selection(self, t):
        ents = t.selected_entries()
        if not ents:
            self.statusBar().showMessage(tr("Nothing selected"), 3000)
        return ents

    def copy_move(self, op):
        src, dst = self.active_tab(), self.opposite_panel().tab()
        ents = self._need_selection(src)
        if not ents:
            return
        if op == "move" and not src.provider.writable and not isinstance(src.provider, ResultsProvider):
            self.show_error(tr("The source is read-only (archive): use Copy."))
            return
        sources = [self.real_source(src, e) for e in ents]
        dst_prov, dst_dir = dst.provider, dst.path
        dst_names = {}
        opts = dict(conflict=None, prio=T.PRIO_NORMAL, limit=0, keep=True, bg=False)
        if self.s["confirm_copy"]:
            target = dst.provider.url(dst.path) if not dst.provider.is_local else dst.path
            if not dst.provider.writable:
                target = ""
            dlg = CopyDialog(self, op, len(ents), ents[0].name, target)
            if dlg.exec() != QDialog.Accepted:
                return
            txt = dlg.target.text().strip()
            opts = dict(conflict=dlg.conflict.currentData(), prio=dlg.priority.currentData(),
                        limit=dlg.limit.value() * 1024, keep=dlg.keep_date.isChecked(), bg=dlg.background.isChecked())
            if txt != target:
                try:
                    dst_prov, dst_dir, name = self._resolve_target(txt, len(ents), src)
                except Exception as e:
                    self.show_error(str(e))
                    return
                if name:
                    dst_names[sources[0][1]] = name
        if not dst_prov.writable:
            self.show_error(tr("The destination is read-only."))
            return
        # copie sur soi-même
        for p, path in sources:
            if p is dst_prov and (dst_dir == path or dst_dir.startswith(path.rstrip("/\\") + p.sep())):
                self.show_error(tr("Cannot copy a folder into itself."))
                return
        what = ents[0].name if len(ents) == 1 else tr("{n} items", n=len(ents))
        title = f"{what} → {dst_prov.display_name() + ':' if not dst_prov.is_local else ''}{dst_dir}"
        job = T.Job(op, sources, dst_prov, dst_dir, dst_names=dst_names, priority=opts["prio"], title=title,
                    preserve_mtime=opts["keep"], speed_limit=opts["limit"])
        job.conflict_policy = opts["conflict"]
        self.transfers.add(job)
        if not opts["bg"]:
            self.show_transfers(activate=False)

    def _resolve_target(self, txt, count, src_tab):
        """Interprète la cible saisie : dossier existant, ou nouveau nom (fichier unique)."""
        prov, path = registry.resolve(txt, self._site, self.connect_site) if (
            "://" in txt) else (LOCAL, os.path.expanduser(txt)) if os.path.isabs(os.path.expanduser(txt)) else (
            src_tab.provider, src_tab.provider.join(src_tab.path, txt))
        st = prov.stat(path)
        if st is not None and st.is_dir:
            return prov, path, None
        if count == 1:
            return prov, prov.parent(path), prov.basename(path)
        prov.makedirs(path)
        return prov, path, None

    def handle_drop(self, panel, payload, target_dir, move):
        dst_tab = panel.tab()
        key = payload.get("provider") or "file"
        src_prov = LOCAL if key == "file" else registry.get(key)
        if src_prov is None:
            return
        sources = []
        for path in payload.get("paths", []):
            if isinstance(src_prov, ResultsProvider):
                sources.append(src_prov.real(path))
            else:
                sources.append((src_prov, path))
        if not sources:
            return
        if not src_prov.writable and move:
            move = False
        op = "move" if move else "copy"
        n = len(sources)
        what = src_prov.basename(sources[0][1]) if n == 1 else tr("{n} items", n=n)
        job = T.Job(op, sources, dst_tab.provider, target_dir,
                    title=f"{what} → {target_dir}")
        self.transfers.add(job)
        self.set_active_panel(panel)

    # --- presse-papiers (compatible Finder / Explorateur) --------------------------------------
    def clip_copy(self, cut=False):
        from PySide6.QtCore import QMimeData, QUrl
        import json
        from .file_model import MIME_INTERNAL
        t = self.active_tab()
        ents = self._need_selection(t)
        if not ents:
            return
        srcs = [self.real_source(t, e) for e in ents]
        md = QMimeData()
        urls = [QUrl.fromLocalFile(p.local_path(path)) for p, path in srcs if p.local_path(path)]
        if urls:
            md.setUrls(urls)          # le Finder / l'Explorateur peuvent coller ces fichiers
        provs = {p.key() for p, _ in srcs}
        if len(provs) == 1:
            payload = {"provider": srcs[0][0].key(), "paths": [path for _, path in srcs], "cut": cut}
            md.setData(MIME_INTERNAL, json.dumps(payload).encode())
        md.setText("\n".join(p.local_path(path) or p.url(path) for p, path in srcs))
        QGuiApplication.clipboard().setMimeData(md)
        what = ents[0].name if len(ents) == 1 else tr("{n} items", n=len(ents))
        self.statusBar().showMessage((tr("{what} cut — paste with Cmd/Ctrl+V") if cut else
                                      tr("{what} copied — paste with Cmd/Ctrl+V (Shift = move)")).format(what=what), 5000)

    def paste(self, move=None, target=None, panel=None):
        import json
        from .file_model import MIME_INTERNAL
        panel = panel or self.active_panel()
        t = panel.tab()
        if not t.provider.writable:
            self.show_error(tr("Read-only location."))
            return
        md = QGuiApplication.clipboard().mimeData()
        cut = False
        if md is not None and md.hasFormat(MIME_INTERNAL):
            payload = json.loads(bytes(md.data(MIME_INTERNAL)).decode())
            cut = bool(payload.get("cut"))
        elif md is not None and md.hasUrls():
            paths = [u.toLocalFile() for u in md.urls() if u.isLocalFile()]
            payload = {"provider": "file", "paths": paths}
        else:
            payload = None
        if not payload or not payload.get("paths"):
            self.statusBar().showMessage(tr("Nothing to paste (copy files in the Finder or here first)"), 4000)
            return
        if move is None:
            move = cut or bool(QApplication.keyboardModifiers() & Qt.ShiftModifier)
        target = target or t.path
        key = payload.get("provider") or "file"
        if key == t.provider.key() and all(t.provider.parent(p) == target for p in payload["paths"]) and not move:
            # coller au même endroit : copie avec renommage automatique (« nom (1).ext »)
            src_prov = t.provider
            job = T.Job("copy", [(src_prov, p) for p in payload["paths"]], src_prov, target,
                        title=tr("Duplicate {n} item(s)", n=len(payload["paths"])))
            job.conflict_policy = T.RENAME
            self.transfers.add(job)
            return
        if move and key == t.provider.key() and all(t.provider.parent(p) == target for p in payload["paths"]):
            return
        self.handle_drop(panel, payload, target, move)
        if cut:
            QGuiApplication.clipboard().clear()

    def delete_selected(self, permanent=False):
        t = self.active_tab()
        ents = self._need_selection(t)
        if not ents:
            return
        prov = t.provider
        if not prov.writable and not isinstance(prov, ResultsProvider):
            self.show_error(tr("Read-only location."))
            return
        sources = [self.real_source(t, e) for e in ents]
        to_trash = self.s["delete_to_trash"] and not permanent and all(p.can_trash for p, _ in sources)
        if self.s["confirm_delete"] or not to_trash:
            what = ents[0].name if len(ents) == 1 else tr("{n} items", n=len(ents))
            if to_trash:
                msg = tr("Move {what} to the trash?", what=what)
            else:
                msg = tr("Permanently delete {what}?\nThis cannot be undone.", what=what)
            if not confirm(self, msg, tr("Delete"), default_yes=to_trash):
                return
        job = T.Job("delete", sources, title=tr("Delete {n} item(s)", n=len(sources)), to_trash=to_trash)
        self.transfers.add(job)

    def make_dir(self):
        t = self.active_tab()
        if not t.provider.writable:
            return
        name, ok = QInputDialog.getText(self, tr("New folder"), tr("Folder name:"))
        if not ok or not name.strip():
            return
        name = name.strip()
        p, path = t.provider, t.provider.join(t.path, name)

        def done(_, err):
            if err:
                self.show_error(str(err))
            else:
                t._pending_select = name.split("/")[0]
                t.reload()
                QTimer.singleShot(300, lambda: t.set_current_name(name.split("/")[0]))
        run_bg(lambda: p.makedirs(path), done)

    def new_file(self):
        t = self.active_tab()
        if not t.provider.writable:
            return
        name, ok = QInputDialog.getText(self, tr("New file"), tr("File name:"), QLineEdit.Normal, "nouveau.txt")
        if not ok or not name.strip():
            return
        p, path = t.provider, t.provider.join(t.path, name.strip())

        def create():
            if p.exists(path):
                raise VfsError(tr("{n} already exists", n=name))
            f = p.open_write(path)
            f.close()

        def done(_, err):
            if err:
                self.show_error(str(err))
                return
            t.reload()
            QTimer.singleShot(400, lambda: (t.set_current_name(name.strip()), self.edit_current()))
        run_bg(create, done)

    def rename_entry(self):
        t = self.active_tab()
        e = t.current_entry()
        if e is None or e is t.model.parent_entry or not t.provider.writable:
            return
        dlg = QInputDialog(self)
        dlg.setWindowTitle(tr("Rename"))
        dlg.setLabelText(tr("New name:"))
        dlg.setTextValue(e.name)
        le = dlg.findChild(QLineEdit)
        if le and not e.is_dir and "." in e.name[1:]:
            QTimer.singleShot(0, lambda: le.setSelection(0, len(e.stem)))
        if dlg.exec() != QDialog.Accepted:
            return
        new = dlg.textValue().strip()
        if not new or new == e.name:
            return
        p = t.provider
        dst = p.join(t.path, new)

        def work():
            if p.exists(dst) and new.lower() != e.name.lower():
                raise VfsError(tr("{n} already exists", n=new))
            p.rename(e.path, dst)

        def done(_, err):
            if err:
                self.show_error(str(err))
            else:
                t._pending_select = new
                t.reload()
                QTimer.singleShot(300, lambda: t.set_current_name(new))
        run_bg(work, done)

    def batch_rename(self):
        from .rename_dialog import BatchRenameDialog
        t = self.active_tab()
        if not t.provider.writable:
            return
        ents = t.selected_entries()
        if not ents:
            return
        names = {e.name for e in t.model.all_entries}
        dlg = BatchRenameDialog(self, t.provider, t.path, ents, names)
        if dlg.exec() == QDialog.Accepted:
            t.reload(keep_selection=False)

    def select_pattern(self, select):
        t = self.active_tab()
        text, ok = QInputDialog.getText(self, tr("Select by pattern") if select else tr("Deselect by pattern"),
                                        tr("Pattern(s), separated by ';'  (e.g. *.jpg;report_*.pdf):"),
                                        QLineEdit.Normal, getattr(self, "_last_pattern", "*.*"))
        if ok and text.strip():
            self._last_pattern = text.strip()
            t.select_pattern(text.strip(), select, include_dirs=False)

    def select_newer(self):
        t, o = self.active_tab(), self.opposite_panel().tab()
        other = {e.name: e for e in o.model.all_entries}
        t.deselect_all()
        t.select_rows(lambda e: not e.is_dir and (e.name not in other or e.mtime > other[e.name].mtime + 1))
        self.statusBar().showMessage(tr("{n} newer or missing file(s) selected", n=len(t.selected_entries(False))), 4000)

    def copy_paths(self):
        t = self.active_tab()
        paths = []
        for e in t.selected_entries():
            p, path = self.real_source(t, e)
            paths.append(p.local_path(path) or p.url(path))
        if not paths:
            paths = [t.path if t.provider.is_local else t.location_url()]
        QGuiApplication.clipboard().setText("\n".join(paths))
        self.statusBar().showMessage(tr("Path copied"), 2500)

    def reveal(self):
        t = self.active_tab()
        e = t.current_entry()
        if t.provider.is_local:
            reveal_in_file_manager(e.path if e and e is not t.model.parent_entry else t.path)

    def properties(self):
        t = self.active_tab()
        ents = t.selected_entries()
        if not ents:
            return
        p = t.provider

        def work():
            total = files = dirs = 0
            for e in ents:
                rp, path = self.real_source(t, e)
                if e.is_dir:
                    s, n = rp.tree_size(path)
                    total += s
                    files += n
                    dirs += 1
                else:
                    total += e.size
                    files += 1
            return total, files, dirs

        def done(r, err):
            if err:
                self.show_error(str(err))
                return
            total, files, dirs = r
            e = ents[0]
            from .common import fmt_date
            lines = [f"<b>{e.name if len(ents) == 1 else tr('{n} items', n=len(ents))}</b>",
                     tr("Location: {p}", p=t.path if p.is_local else t.location_url()),
                     tr("Total size: {s} ({b} bytes)", s=human_size(total), b=f"{total:,}".replace(",", " ")),
                     tr("{f} file(s), {d} folder(s)", f=files, d=dirs)]
            if len(ents) == 1:
                lines.append(tr("Modified: {d}", d=fmt_date(e.mtime)))
                if e.mode:
                    lines.append(tr("Permissions: {m}", m=e.mode))
            QMessageBox.information(self, tr("Properties"), "<br>".join(lines))
            for e2 in ents:
                if e2.is_dir:
                    t.calc_dir_size(e2)
        run_bg(work, done)

    # --- archives -------------------------------------------------------------------------
    def compress(self):
        t, o = self.active_tab(), self.opposite_panel().tab()
        ents = self._need_selection(t)
        if not ents:
            return
        srcs = [self.real_source(t, e) for e in ents]
        if not all(p.is_local for p, _ in srcs):
            self.show_error(tr("Compression works on local files (copy remote files locally first)."))
            return
        paths = [path for _, path in srcs]
        default = (ents[0].stem if len(ents) == 1 else os.path.basename(t.path) or "archive")
        cur_dir = t.path if t.provider.is_local else os.path.dirname(paths[0])
        dlg = CompressDialog(self, default + ".zip", cur_dir, o.path if o.provider.is_local else None)
        if dlg.exec() != QDialog.Accepted:
            return
        dest, fmt, level, pw = dlg.destination(), dlg.fmt.currentData(), dlg.level.value(), dlg.password.text()
        if os.path.exists(dest) and not confirm(self, tr("{n} already exists. Replace it?", n=os.path.basename(dest))):
            return
        job = T.Job("task", title=tr("Compress → {n}", n=os.path.basename(dest)),
                    task_fn=lambda job: AR.compress(paths, dest, fmt, level, job, pw or None))
        self.transfers.add(job)

    def extract(self):
        t, o = self.active_tab(), self.opposite_panel().tab()
        ents = [e for e in t.selected_entries() if AR.can_extract(e.name)]
        if not ents:
            self.statusBar().showMessage(tr("Select one or more archives"), 3000)
            return
        srcs = [self.real_source(t, e) for e in ents]
        if not all(p.is_local for p, _ in srcs):
            self.show_error(tr("Extraction works on local archives."))
            return
        if not t.provider.is_local and not isinstance(t.provider, ResultsProvider):
            return
        cur_dir = t.path if t.provider.is_local else os.path.dirname(srcs[0][1])
        dlg = ExtractDialog(self, [e.name for e in ents], cur_dir, o.path if o.provider.is_local else None,
                            AR.default_extract_dir(ents[0].name))
        if dlg.exec() != QDialog.Accepted:
            return
        base, sub, pw, test = dlg.dest.currentData(), dlg.sub.isChecked(), dlg.password.text() or None, dlg.test.isChecked()
        for _, path in srcs:
            dest = os.path.join(base, AR.default_extract_dir(os.path.basename(path))) if sub else base

            def task(job, path=path, dest=dest):
                if test:
                    ok, msg = AR.test_archive(path, pw)
                    if not ok:
                        raise RuntimeError(tr("Archive damaged: {m}", m=msg))
                AR.extract(path, dest, job, pw)
            self.transfers.add(T.Job("task", title=tr("Extract {n}", n=os.path.basename(path)), task_fn=task))

    def test_archive(self):
        t = self.active_tab()
        ents = [e for e in t.selected_entries() if AR.can_extract(e.name)]
        srcs = [self.real_source(t, e) for e in ents]
        srcs = [(p, path) for p, path in srcs if p.is_local]
        if not srcs:
            return

        def work():
            return [(os.path.basename(path),) + AR.test_archive(path) for _, path in srcs]

        def done(r, err):
            if err:
                self.show_error(str(err))
                return
            lines = [f"{'✅' if ok else '❌'} {n} — {msg}" for n, ok, msg in r]
            QMessageBox.information(self, tr("Test archive"), "\n".join(lines))
        run_bg(work, done)

    # --- outils ---------------------------------------------------------------------------
    def open_terminal_here(self):
        t = self.active_tab()
        try:
            if t.provider.is_local:
                open_terminal(t.path, custom=self.s["external_terminal"])
            elif t.provider.scheme == "sftp":
                s = t.provider.site
                cmd = f"ssh {'-p ' + str(s.get('port')) + ' ' if int(s.get('port') or 22) != 22 else ''}" \
                      f"{s.get('user') + '@' if s.get('user') else ''}{s.get('host')}"
                if s.get("key_file"):
                    cmd += f" -i '{s['key_file']}'"
                open_terminal(None, ssh=cmd)
            else:
                self.statusBar().showMessage(tr("Terminal not available for this location"), 3000)
        except Exception as e:
            self.show_error(str(e))

    def open_search(self):
        from .search_dialog import SearchDialog
        t = self.active_tab()
        if isinstance(t.provider, ResultsProvider):
            return
        dlg = SearchDialog(self, t.provider, t.path, self)
        dlg.setAttribute(Qt.WA_DeleteOnClose)
        dlg.show()

    def open_sync(self):
        from .sync_dialog import SyncDialog
        l, r = self.left.tab(), self.right.tab()
        if isinstance(l.provider, ResultsProvider) or isinstance(r.provider, ResultsProvider):
            return
        dlg = SyncDialog(self, l.provider, l.path, r.provider, r.path, self)
        dlg.show()

    def diff_selected(self):
        t, o = self.active_tab(), self.opposite_panel().tab()
        a = [e for e in t.selected_entries() if not e.is_dir]
        if len(a) >= 2:
            (p1, f1), (p2, f2) = self.real_source(t, a[0]), self.real_source(t, a[1])
        else:
            b = [e for e in o.selected_entries() if not e.is_dir]
            if not a or not b:
                self.statusBar().showMessage(tr("Select two files (one in each panel, or two in the same panel)"), 4000)
                return
            (p1, f1), (p2, f2) = self.real_source(t, a[0]), self.real_source(o, b[0])
            if self._active is self.right:
                (p1, f1), (p2, f2) = (p2, f2), (p1, f1)
        self.diff_files(p1, f1, p2, f2)

    def diff_files(self, p1, f1, p2, f2):
        from .diff_dialog import DiffDialog
        try:
            l1 = p1.local_path(f1) or fetch_to_temp(p1, f1, self)
            l2 = p2.local_path(f2) or fetch_to_temp(p2, f2, self)
            DiffDialog(l1, l2, p1.basename(f1), p2.basename(f2), self).show()
        except Exception as e:
            self.show_error(str(e))

    # --- transferts -----------------------------------------------------------------------
    def show_transfers(self, log=False, activate=True):
        if self.transfers_win is None:
            self.transfers_win = TransfersWindow(self.transfers, self)
        w = self.transfers_win
        w.setAttribute(Qt.WA_ShowWithoutActivating, not activate)
        w.show()
        if activate:
            w.raise_()
            w.activateWindow()
        else:
            # la fenêtre de progression apparaît sans voler le focus clavier des panneaux
            self.activateWindow()
            self.active_tab().focus_view()
        if log:
            w.show_log()

    def _on_conflict(self, job, src, dst):
        dlg = ConflictDialog(self, src, dst)
        dlg.exec()
        job.answer(dlg.result_value)

    def _on_transfer_error(self, job, path, msg):
        dlg = ErrorDialog(self, path, msg)
        dlg.exec()
        job.answer(dlg.result_value)

    def _on_job_finished(self, job):
        # rafraîchir les panneaux distants (les locaux se rafraîchissent seuls)
        for p in (self.left, self.right):
            t = p.tab()
            if not t.provider.is_local or not self.s["auto_refresh"]:
                t.reload()
        if job.state == T.DONE:
            msg = tr("Finished: {t}", t=job.title)
            if job.errors:
                msg += " — " + tr("{n} error(s)", n=len(job.errors))
        elif job.state == T.FAILED:
            msg = tr("Failed: {t} — {m}", t=job.title, m=job.message)
            if job.op == "task":
                self.show_error(msg)
        else:
            msg = tr("Cancelled: {t}", t=job.title)
        self.statusBar().showMessage(msg, 8000)
        self._update_transfer_indicator()

    def _update_transfer_indicator(self, *_):
        act = self.transfers.active() + self.transfers.queued()
        if not act:
            self.tr_btn.setText(tr("No transfer"))
            self.tr_bar.hide()
            return
        done = sum(j.bytes_done for j in act)
        tot = sum(j.bytes_total for j in act)
        pct = int(100 * done / tot) if tot else 0
        speed = sum(j.speed for j in act)
        sp_txt = human_size(int(speed))
        self.tr_btn.setText(tr("{n} transfer(s) — {p} % — {s}/s", n=len(act), p=f"{pct:>3}", s=sp_txt))
        self.tr_bar.show()
        self.tr_bar.setValue(pct)

    # =========================================================================== menu contextuel
    def context_menu_key(self):
        t = self.active_tab()
        v = t.current_view()
        idx = v.currentIndex()
        rect = v.visualRect(idx)
        self.show_context_menu(self.active_panel(), v.viewport().mapToGlobal(rect.center()))

    def show_context_menu(self, panel, pos):
        self.set_active_panel(panel)
        t = panel.tab()
        ents = t.selected_entries()
        A = self.cmds
        m = QMenu(self)
        if ents:
            e = ents[0]
            m.addAction(A["open"])
            if not e.is_dir:
                m.addAction(A["view"])
                m.addAction(A["edit"])
            m.addSeparator()
            for k in ("copy", "move", "rename", "batch_rename", "delete"):
                m.addAction(A[k])
            m.addSeparator()
            m.addAction(A["compress"])
            if any(AR.can_extract(x.name) for x in ents):
                m.addAction(A["extract"])
                m.addAction(A["test_archive"])
            if len([x for x in ents if not x.is_dir]) == 2:
                m.addAction(A["diff"])
            m.addSeparator()
            m.addAction(A["clip_copy"])
            m.addAction(A["clip_cut"])
            m.addSeparator()
            m.addAction(A["copy_path"])
            if t.provider.is_local:
                m.addAction(A["reveal"])
            m.addAction(A["properties"])
            m.addSeparator()
        m.addAction(A["paste"])
        m.addAction(A["paste_move"])
        if ents and len(ents) == 1 and ents[0].is_dir and ents[0] is not t.model.parent_entry \
                and not isinstance(t.provider, ResultsProvider):
            d = ents[0]
            a = m.addAction(icons.glyph_icon("paste"), tr("Paste into « {n} » (Shift = move)", n=d.name))
            a.triggered.connect(lambda _=False, d=d: self.paste(target=d.path, panel=panel))
        cb = QGuiApplication.clipboard().mimeData()
        from .file_model import MIME_INTERNAL
        has = cb is not None and (cb.hasUrls() or cb.hasFormat(MIME_INTERNAL))
        A["paste"].setEnabled(has and t.provider.writable)
        A["paste_move"].setEnabled(has and t.provider.writable)
        m.addSeparator()
        m.addAction(A["mkdir"])
        m.addAction(A["new_file"])
        m.addAction(A["refresh"])
        m.addAction(A["add_favorite"])
        m.addAction(A["terminal"])
        m.exec(pos)
        A["paste"].setEnabled(True)
        A["paste_move"].setEnabled(True)

    # =========================================================================== divers
    def open_palette(self):
        from .palette import CommandPalette
        items = []
        for cid, a in self.cmds.items():
            if cid in ("context_menu",):
                continue
            sc = a.shortcut().toString(QKeySequence.NativeText)
            items.append((a.text().replace("&", ""), tr("Command"), sc, a.trigger, a.icon()))
        for fav in self.s["favorites"]:
            items.append((fav.get("name"), tr("Favorite"), "",
                          lambda u=fav.get("url"): self.go_to_location(self.active_panel(), u), icons.glyph_icon("favorites")))
        for s in self.s["sites"]:
            items.append((s.get("name"), tr("Connection") + " " + s.get("protocol", "").upper(), "",
                          lambda s=s: self.open_site_in_panel(s), self._proto_icon(s.get("protocol"))))
        for key, label in (("delete_to_trash", tr("Setting: delete to the trash")),
                           ("confirm_delete", tr("Setting: confirm deletions")),
                           ("confirm_copy", tr("Setting: confirm copy/move")),
                           ("space_moves_down", tr("Setting: space bar moves down")),
                           ("right_click_selects", tr("Setting: right click selects"))):
            state = tr("on") if self.s[key] else tr("off")
            items.append((f"{label} ({state})", tr("Setting"), "", lambda k=key: self._toggle_setting(k), None))
        CommandPalette(items, self).exec()

    def _toggle_setting(self, key):
        self.s[key] = not self.s[key]
        self.s.save()
        self.statusBar().showMessage(f"{key} = {self.s[key]}", 3000)

    def open_settings(self, tab=0):
        from .settings_dialog import SettingsDialog
        old_lang, old_theme = self.s["language"], self.s["theme"]
        dlg = SettingsDialog(self.s, self.command_labels(), self, tab)
        if dlg.exec() != QDialog.Accepted:
            return
        self.transfers.global_limit = int(self.s["speed_limit_kbps"]) * 1024
        self.transfers.max_concurrent = int(self.s.get("max_concurrent", 2) or 2)
        if self.s["theme"] != old_theme:
            self.set_theme(self.s["theme"])
            self.cmds[f"theme_{self.s['theme']}"].setChecked(True)
        self.cmds["toggle_hidden"].setChecked(self.s["show_hidden"])
        self.toggle_hidden()
        self.cmds["dirs_first"].setChecked(self.s["dirs_first"])
        self.toggle_dirs_first()
        self._build_toolbar()
        self._update_fkey_bar()
        for p in (self.left, self.right):
            for t in p.tab_list():
                t._update_watch()
        if self.s["language"] != old_lang:
            QMessageBox.information(self, APP_NAME, tr("The language will change the next time the application starts."))

    def show_about(self):
        AboutDialog(self).exec()

    def show_help(self):
        rows = []
        for cid, a in sorted(self.cmds.items(), key=lambda x: x[1].text().lower()):
            sc = ", ".join(s.toString(QKeySequence.NativeText) for s in a.shortcuts())
            if sc:
                rows.append(f"<tr><td style='padding-right:18px'><code>{sc}</code></td><td>{a.text().replace('&', '')}</td></tr>")
        extra = [(tr("Tab"), tr("Switch panel")), (tr("Space / Insert"), tr("Select file and move down")),
                 (tr("Enter"), tr("Open folder / archive / file")), (tr("Backspace"), tr("Parent folder")),
                 (tr("Letters"), tr("Quick search (type a name)")), (tr("Esc"), tr("Close quick search / filter"))]
        rows = [f"<tr><td style='padding-right:18px'><code>{k}</code></td><td>{v}</td></tr>" for k, v in extra] + rows
        dlg = QDialog(self)
        dlg.setWindowTitle(tr("Keyboard shortcuts"))
        dlg.resize(620, 680)
        b = QTextBrowser()
        b.setHtml(f"<h3>{APP_NAME} v{VERSION}</h3><table>{''.join(rows)}</table>")
        lay = QVBoxLayout(dlg)
        lay.addWidget(b)
        dlg.exec()

    def show_error(self, msg):
        error_box(self, msg)

    # =========================================================================== session
    def restore_session(self):
        sess = self.s["session"] or {}
        geo = (self.s["window"] or {}).get("geometry")
        if geo:
            try:
                self.restoreGeometry(QByteArray(base64.b64decode(geo)))
            except Exception:
                pass
        for side, panel in (("left", self.left), ("right", self.right)):
            st = sess.get(side) or {}
            tabs = st.get("tabs") or []
            restored = 0
            for ts in tabs:
                url = ts.get("url") or LOCAL.home()
                scheme, ident, path = registry.parse_url(url)
                prov, p = LOCAL, None
                if scheme == "file":
                    p = path if os.path.isdir(path) else None
                elif scheme == "arc":
                    if os.path.isfile(ident):
                        try:
                            prov = registry.get(f"arc:{ident}") or registry.register(ArchiveProvider(ident))
                            p = path
                        except Exception:
                            prov = LOCAL
                elif scheme in registry.REMOTE_SCHEMES:
                    site = self._site(ident)
                    if site:
                        panel.add_tab(LOCAL, LOCAL.home(), ts.get("view", VIEW_DETAILS), ts.get("pinned", False),
                                      activate=False, sort=ts.get("sort"))
                        tab = panel.tab_list()[-1]
                        tab._restore_remote = (site, path)
                        restored += 1
                        continue
                if p is None:
                    prov, p = LOCAL, LOCAL.home()
                panel.add_tab(prov, p, ts.get("view", VIEW_DETAILS), ts.get("pinned", False), activate=False,
                              sort=ts.get("sort"))
                restored += 1
            if not restored:
                panel.add_tab(LOCAL, LOCAL.home())
            panel.tabs.setCurrentIndex(max(0, min(int(st.get("current", 0)), panel.tabs.count() - 1)))
            panel.tabs.currentChanged.connect(lambda _=0, panel=panel: self._maybe_reconnect(panel))
        sizes = (self.s["window"] or {}).get("splitter")
        if sizes:
            self.splitter.setSizes(sizes)
        else:
            self.splitter.setSizes([1, 1])
        active = self.right if sess.get("active") == "right" else self.left
        self.set_active_panel(active)
        if self.s["single_panel"]:
            self.cmds["single_panel"].setChecked(True)
            self.toggle_single_panel()
        QTimer.singleShot(200, lambda: (self._maybe_reconnect(self.left), self._maybe_reconnect(self.right),
                                        self.active_tab().focus_view()))

    def _maybe_reconnect(self, panel):
        """Les onglets distants restaurés se reconnectent à leur première activation."""
        t = panel.tab()
        info = getattr(t, "_restore_remote", None)
        if not info:
            return
        t._restore_remote = None
        site, path = info
        key = f"{site['protocol']}:{site['id']}"
        prov = registry.get(key) or self.connect_site(site)
        if prov:
            t.navigate(prov, path, force=True)

    def save_session(self):
        def panel_state(p):
            st = p.state()
            for i, t in enumerate(p.tab_list()):
                info = getattr(t, "_restore_remote", None)
                if info:
                    site, path = info
                    st["tabs"][i]["url"] = f"{site['protocol']}://{site['id']}{path}"
                if isinstance(t.provider, ResultsProvider) or (t.provider.scheme in registry.REMOTE_SCHEMES and
                                                               str(getattr(t.provider, 'site', {}).get('id', '')).startswith("adhoc-")):
                    st["tabs"][i]["url"] = LOCAL.home()
            return st
        self.s["session"] = {"left": panel_state(self.left), "right": panel_state(self.right),
                             "active": "right" if self._active is self.right else "left"}
        self.s["window"] = {"geometry": base64.b64encode(bytes(self.saveGeometry())).decode(),
                            "splitter": self.splitter.sizes()}
        self.s["max_concurrent"] = self.transfers.max_concurrent
        self.s.save()

    def closeEvent(self, ev):
        running = self.transfers.active() + self.transfers.queued()
        if running and not confirm(self, tr("{n} transfer(s) in progress. Quit anyway?", n=len(running)), default_yes=False):
            ev.ignore()
            return
        for j in running:
            j.cancel()
        self.save_session()
        for p in registry.all_open():
            if p is not LOCAL:
                try:
                    p.close()
                except Exception:
                    pass
        from .common import cleanup_temp
        cleanup_temp()
        super().closeEvent(ev)
