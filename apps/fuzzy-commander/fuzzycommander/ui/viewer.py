"""Visionneuse intégrée (F3) : images, texte (détection d'encodage), PDF, DOCX, audio/vidéo, hexadécimal."""
from __future__ import annotations

import os
import re
import zipfile
from xml.etree import ElementTree as ET

from PySide6.QtCore import QSize, Qt, QUrl, QTimer
from PySide6.QtGui import QFont, QFontDatabase, QImageReader, QKeySequence, QPixmap, QShortcut
from PySide6.QtWidgets import (QCheckBox, QComboBox, QDialog, QHBoxLayout, QLabel, QPlainTextEdit, QPushButton,
                               QScrollArea, QSlider, QSpinBox, QStackedWidget, QTextBrowser, QToolButton,
                               QVBoxLayout, QWidget, QSizePolicy)

from ..i18n import tr
from ..vfs.base import human_size
from . import icons

IMAGE_EXT = {"jpg", "jpeg", "png", "webp", "gif", "bmp", "tif", "tiff", "ico", "svg", "heic"}
TEXT_EXT = {"txt", "log", "md", "markdown", "json", "xml", "csv", "tsv", "ini", "cfg", "conf", "yaml", "yml", "toml",
            "py", "js", "ts", "html", "htm", "css", "sh", "bat", "ps1", "c", "h", "cpp", "hpp", "java", "kt", "swift",
            "go", "rs", "rb", "php", "sql", "plist", "srt", "nfo", "properties", "gitignore", "env", "tex", "rtf"}
AUDIO_EXT = {"mp3", "wav", "m4a", "aac", "flac", "ogg", "aiff", "aif", "opus", "wma"}
VIDEO_EXT = {"mp4", "mov", "m4v", "webm", "mkv", "avi"}
PDF_EXT = {"pdf"}
DOCX_EXT = {"docx"}
DOC_EXT = {"doc"}

ENCODINGS = ["auto", "utf-8", "utf-16", "windows-1252", "latin-1", "mac-roman", "cp850", "shift_jis", "gb18030"]
MAX_TEXT = 32 * 1024 * 1024


def kind_for(name: str) -> str:
    ext = name.rsplit(".", 1)[-1].lower() if "." in name else ""
    for k, s in (("image", IMAGE_EXT), ("text", TEXT_EXT), ("audio", AUDIO_EXT), ("video", VIDEO_EXT),
                 ("pdf", PDF_EXT), ("docx", DOCX_EXT), ("doc", DOC_EXT)):
        if ext in s:
            return k
    return "auto"


def detect_encoding(data: bytes) -> str:
    if data.startswith(b"\xef\xbb\xbf"):
        return "utf-8-sig"
    if data.startswith((b"\xff\xfe", b"\xfe\xff")):
        return "utf-16"
    # UTF-16 sans BOM : beaucoup de zéros alternés
    sample = data[:4096]
    if len(sample) > 16 and sample[1::2].count(0) > len(sample) // 4:
        return "utf-16-le"
    if len(sample) > 16 and sample[0::2].count(0) > len(sample) // 4:
        return "utf-16-be"
    try:
        data.decode("utf-8")
        return "utf-8"
    except UnicodeDecodeError as e:
        if e.start > len(data) - 4:  # coupé au milieu d'un caractère
            return "utf-8"
    # Windows-1252 si caractères 0x80-0x9F typiques, sinon Latin-1
    if re.search(rb"[\x80-\x9f]", data[:65536]):
        return "windows-1252"
    return "latin-1"


def looks_binary(data: bytes) -> bool:
    chunk = data[:8192]
    if not chunk:
        return False
    if chunk.startswith((b"\xff\xfe", b"\xfe\xff")):
        return False
    if b"\x00" in chunk and chunk[1::2].count(0) < len(chunk) // 4:
        return True
    ctrl = sum(1 for b in chunk if b < 9 or (13 < b < 32))
    return ctrl > len(chunk) * 0.1


def hexdump(data: bytes, limit=256 * 1024) -> str:
    out = []
    for i in range(0, min(len(data), limit), 16):
        row = data[i:i + 16]
        hx = " ".join(f"{b:02x}" for b in row)
        asc = "".join(chr(b) if 32 <= b < 127 else "." for b in row)
        out.append(f"{i:08x}  {hx:<48}  {asc}")
    if len(data) > limit:
        out.append(f"… ({human_size(len(data))})")
    return "\n".join(out)


def docx_to_html(path: str) -> str:
    W = "{http://schemas.openxmlformats.org/wordprocessingml/2006/main}"
    with zipfile.ZipFile(path) as z:
        root = ET.fromstring(z.read("word/document.xml"))
    body = root.find(f"{W}body")
    html = []

    def runs(p):
        parts = []
        for r in p.iter(f"{W}r"):
            txt = "".join((t.text or "") for t in r.iter(f"{W}t"))
            if r.find(f"{W}tab") is not None:
                txt = "&emsp;" + txt
            if r.find(f"{W}br") is not None:
                txt += "<br>"
            txt = txt.replace("<", "&lt;").replace(">", "&gt;") if "<br>" not in txt else txt
            rpr = r.find(f"{W}rPr")
            if rpr is not None:
                if rpr.find(f"{W}b") is not None:
                    txt = f"<b>{txt}</b>"
                if rpr.find(f"{W}i") is not None:
                    txt = f"<i>{txt}</i>"
                if rpr.find(f"{W}u") is not None:
                    txt = f"<u>{txt}</u>"
            parts.append(txt)
        return "".join(parts)

    def para(p):
        style = p.find(f"{W}pPr/{W}pStyle")
        sv = style.get(f"{W}val", "") if style is not None else ""
        content = runs(p) or "&nbsp;"
        m = re.match(r"(?i)(heading|titre)\s*(\d)", sv)
        if m:
            return f"<h{min(6, int(m.group(2)))}>{content}</h{min(6, int(m.group(2)))}>"
        if sv.lower() == "title":
            return f"<h1>{content}</h1>"
        if p.find(f"{W}pPr/{W}numPr") is not None:
            return f"<p>• {content}</p>"
        return f"<p>{content}</p>"

    for el in body:
        if el.tag == f"{W}p":
            html.append(para(el))
        elif el.tag == f"{W}tbl":
            html.append("<table border='1' cellspacing='0' cellpadding='4'>")
            for tr_ in el.iter(f"{W}tr"):
                html.append("<tr>" + "".join(
                    "<td>" + "".join(para(p) for p in tc.iter(f"{W}p")) + "</td>" for tc in tr_.iter(f"{W}tc")) + "</tr>")
            html.append("</table>")
    return "<html><body style='font-family: sans-serif'>" + "\n".join(html) + "</body></html>"


class ViewerWindow(QDialog):
    def __init__(self, local_path: str, display_name: str, parent=None, text_wrap=True):
        super().__init__(parent)
        self.setWindowFlags(self.windowFlags() | Qt.WindowMinMaxButtonsHint)
        self.setAttribute(Qt.WA_DeleteOnClose)
        self.path = local_path
        self.name = display_name
        self.text_wrap = text_wrap
        self.setWindowTitle(f"{display_name} — {tr('Viewer')}")
        self.resize(1000, 720)
        self.info = QLabel()
        self.info.setTextInteractionFlags(Qt.TextSelectableByMouse)
        self.tools = QHBoxLayout()
        self.stack = QStackedWidget()
        lay = QVBoxLayout(self)
        lay.addLayout(self.tools)
        lay.addWidget(self.stack, 1)
        lay.addWidget(self.info)
        QShortcut(QKeySequence(Qt.Key_Escape), self, self.close)
        QShortcut(QKeySequence(Qt.Key_F3), self, self.close)
        self.player = None
        k = kind_for(display_name)
        try:
            size = os.path.getsize(local_path)
        except OSError:
            size = 0
        self.file_size = size
        if k == "auto":
            with open(local_path, "rb") as f:
                head = f.read(8192)
            if QImageReader.imageFormat(local_path):
                k = "image"
            elif head.startswith(b"%PDF"):
                k = "pdf"
            else:
                k = "hex" if looks_binary(head) else "text"
        getattr(self, f"_show_{k}")()

    # ----------------------------------------------------------------- images
    def _show_image(self):
        self.zoom = 1.0
        self.fit = True
        reader = QImageReader(self.path)
        reader.setAutoTransform(True)
        fmt = bytes(reader.format()).decode().upper()
        img = reader.read()
        if img.isNull():
            return self._show_hex()
        self.pix = QPixmap.fromImage(img)
        self.img_label = QLabel()
        self.img_label.setAlignment(Qt.AlignCenter)
        self.scroll = QScrollArea()
        self.scroll.setWidget(self.img_label)
        self.scroll.setWidgetResizable(True)
        self.scroll.setAlignment(Qt.AlignCenter)
        self.stack.addWidget(self.scroll)
        for label, fn in (("−", lambda: self._zoom(1 / 1.25)), ("+", lambda: self._zoom(1.25)),
                          ("1:1", lambda: self._set_zoom(1.0)), (tr("Fit"), self._fit)):
            b = QPushButton(label)
            b.clicked.connect(fn)
            self.tools.addWidget(b)
        self.tools.addStretch(1)
        self.info.setText(f"{self.pix.width()} × {self.pix.height()} px — {fmt} — {human_size(self.file_size)}")
        QShortcut(QKeySequence.ZoomIn, self, lambda: self._zoom(1.25))
        QShortcut(QKeySequence.ZoomOut, self, lambda: self._zoom(1 / 1.25))
        QTimer.singleShot(0, self._render_image)

    def _fit(self):
        self.fit = True
        self._render_image()

    def _zoom(self, f):
        if self.fit:
            self.zoom = self._fit_factor()
        self.fit = False
        self.zoom = max(0.02, min(32, self.zoom * f))
        self._render_image()

    def _set_zoom(self, z):
        self.fit = False
        self.zoom = z
        self._render_image()

    def _fit_factor(self):
        vp = self.scroll.viewport().size()
        return min(1.0, vp.width() / max(1, self.pix.width()), vp.height() / max(1, self.pix.height()))

    def _render_image(self):
        z = self._fit_factor() if self.fit else self.zoom
        w, h = max(1, int(self.pix.width() * z)), max(1, int(self.pix.height() * z))
        self.img_label.setPixmap(self.pix.scaled(w, h, Qt.KeepAspectRatio, Qt.SmoothTransformation))

    def resizeEvent(self, e):
        super().resizeEvent(e)
        if getattr(self, "fit", False) and hasattr(self, "pix"):
            self._render_image()

    # ----------------------------------------------------------------- texte
    def _show_text(self):
        with open(self.path, "rb") as f:
            self.raw = f.read(MAX_TEXT)
        self.text = QPlainTextEdit()
        self.text.setReadOnly(True)
        self.text.setFont(QFontDatabase.systemFont(QFontDatabase.FixedFont))
        self.text.setLineWrapMode(QPlainTextEdit.WidgetWidth if self.text_wrap else QPlainTextEdit.NoWrap)
        self.stack.addWidget(self.text)
        self.enc = QComboBox()
        self.enc.addItems(ENCODINGS)
        self.enc.currentTextChanged.connect(self._decode)
        self.wrap = QCheckBox(tr("Word wrap"))
        self.wrap.setChecked(self.text_wrap)
        self.wrap.toggled.connect(lambda on: self.text.setLineWrapMode(
            QPlainTextEdit.WidgetWidth if on else QPlainTextEdit.NoWrap))
        self.tools.addWidget(QLabel(tr("Encoding:")))
        self.tools.addWidget(self.enc)
        self.tools.addWidget(self.wrap)
        if self.name.lower().endswith((".md", ".markdown")):
            self.md = QCheckBox(tr("Render Markdown"))
            self.md_view = QTextBrowser()
            self.md_view.setOpenExternalLinks(True)
            self.stack.addWidget(self.md_view)
            self.md.toggled.connect(self._toggle_md)
            self.tools.addWidget(self.md)
        if self.name.lower().endswith(".json"):
            b = QPushButton(tr("Format JSON"))
            b.clicked.connect(self._pretty_json)
            self.tools.addWidget(b)
        hexb = QPushButton(tr("Hex"))
        hexb.setCheckable(True)
        hexb.toggled.connect(lambda on: self.text.setPlainText(hexdump(self.raw)) if on else self._decode(self.enc.currentText()))
        self.tools.addWidget(hexb)
        self.tools.addStretch(1)
        self._decode("auto")

    def _decode(self, enc):
        used = detect_encoding(self.raw) if enc == "auto" else enc
        try:
            txt = self.raw.decode(used, errors="replace")
        except LookupError:
            txt = self.raw.decode("latin-1", errors="replace")
        self.text.setPlainText(txt)
        trunc = f" — {tr('truncated to')} {human_size(MAX_TEXT)}" if self.file_size > MAX_TEXT else ""
        lines = txt.count("\n") + 1
        self.info.setText(f"{human_size(self.file_size)} — {lines} {tr('lines')} — {tr('encoding')}: {used}{trunc}")

    def _toggle_md(self, on):
        if on:
            self.md_view.setMarkdown(self.text.toPlainText())
            self.stack.setCurrentWidget(self.md_view)
        else:
            self.stack.setCurrentWidget(self.text)

    def _pretty_json(self):
        import json
        try:
            self.text.setPlainText(json.dumps(json.loads(self.text.toPlainText()), indent=2, ensure_ascii=False))
        except Exception as e:
            self.info.setText(f"JSON : {e}")

    # ----------------------------------------------------------------- hex
    def _show_hex(self):
        with open(self.path, "rb") as f:
            data = f.read(256 * 1024 + 1)
        t = QPlainTextEdit()
        t.setReadOnly(True)
        t.setFont(QFontDatabase.systemFont(QFontDatabase.FixedFont))
        t.setLineWrapMode(QPlainTextEdit.NoWrap)
        t.setPlainText(hexdump(data))
        self.stack.addWidget(t)
        self.info.setText(f"{human_size(self.file_size)} — {tr('binary file (hexadecimal view)')}")

    # ----------------------------------------------------------------- PDF
    def _show_pdf(self):
        try:
            from PySide6.QtPdf import QPdfDocument
            from PySide6.QtPdfWidgets import QPdfView
        except ImportError:
            return self._show_message(tr("PDF preview is not available (QtPdf module missing)."))
        self.pdf = QPdfDocument(self)
        self.pdf.load(self.path)
        view = QPdfView()
        view.setDocument(self.pdf)
        view.setPageMode(QPdfView.PageMode.MultiPage)
        view.setZoomMode(QPdfView.ZoomMode.FitToWidth)
        self.pdf_view = view
        self.stack.addWidget(view)
        nav = view.pageNavigator()
        self.page = QSpinBox()
        self.page.setRange(1, max(1, self.pdf.pageCount()))
        self.page.valueChanged.connect(lambda v: nav.jump(v - 1, view.pageNavigator().currentLocation(), 0))
        nav.currentPageChanged.connect(lambda p: (self.page.blockSignals(True), self.page.setValue(p + 1),
                                                  self.page.blockSignals(False)))
        zoom = QComboBox()
        zoom.addItems([tr("Fit width"), tr("Fit page"), "50 %", "75 %", "100 %", "125 %", "150 %", "200 %", "300 %"])

        def set_zoom(i):
            if i == 0:
                view.setZoomMode(QPdfView.ZoomMode.FitToWidth)
            elif i == 1:
                view.setZoomMode(QPdfView.ZoomMode.FitInView)
            else:
                view.setZoomMode(QPdfView.ZoomMode.Custom)
                view.setZoomFactor(int(zoom.itemText(i).split()[0]) / 100)
        zoom.currentIndexChanged.connect(set_zoom)
        self.tools.addWidget(QLabel(tr("Page:")))
        self.tools.addWidget(self.page)
        self.tools.addWidget(QLabel(f"/ {self.pdf.pageCount()}"))
        self.tools.addSpacing(12)
        self.tools.addWidget(QLabel(tr("Zoom:")))
        self.tools.addWidget(zoom)
        self.tools.addStretch(1)
        title = self.pdf.metaData(QPdfDocument.MetaDataField.Title) or ""
        self.info.setText(f"{self.pdf.pageCount()} {tr('pages')} — {human_size(self.file_size)}" + (f" — {title}" if title else ""))

    # ----------------------------------------------------------------- DOCX / DOC
    def _show_docx(self):
        try:
            html = docx_to_html(self.path)
        except Exception as e:
            return self._show_message(tr("Unable to read this document: {e}", e=e))
        b = QTextBrowser()
        b.setHtml(html)
        self.stack.addWidget(b)
        self.info.setText(f"DOCX — {human_size(self.file_size)} — {tr('simplified preview')}")

    def _show_doc(self):
        # Word 97-2003 : extraction best-effort du texte brut
        with open(self.path, "rb") as f:
            data = f.read(MAX_TEXT)
        txt = data.decode("utf-16-le", errors="ignore")
        chunks = re.findall(r"[\w\s.,;:!?'\"()\-éèêàùçôîâûëïüÉÈÀÇ€%/@]{20,}", txt)
        if not chunks:
            return self._show_message(tr("The legacy .doc format (Word 97-2003) cannot be rendered natively. "
                                         "Open it with Word, Pages or LibreOffice."))
        t = QPlainTextEdit("\n".join(c.strip() for c in chunks))
        t.setReadOnly(True)
        self.stack.addWidget(t)
        self.info.setText(tr("Legacy .doc format: raw text extracted (layout not available)."))

    def _show_message(self, msg):
        lab = QLabel(msg)
        lab.setWordWrap(True)
        lab.setAlignment(Qt.AlignCenter)
        self.stack.addWidget(lab)

    # ----------------------------------------------------------------- audio / vidéo
    def _show_audio(self, video=False):
        try:
            from PySide6.QtMultimedia import QAudioOutput, QMediaMetaData, QMediaPlayer
        except ImportError:
            return self._show_message(tr("Audio playback is not available (QtMultimedia module missing)."))
        self.player = QMediaPlayer(self)
        self.audio = QAudioOutput(self)
        self.player.setAudioOutput(self.audio)
        if video:
            from PySide6.QtMultimediaWidgets import QVideoWidget
            vw = QVideoWidget()
            self.player.setVideoOutput(vw)
            self.stack.addWidget(vw)
        else:
            self.meta = QLabel(tr("Loading…"))
            self.meta.setAlignment(Qt.AlignCenter)
            self.meta.setWordWrap(True)
            self.meta.setTextFormat(Qt.RichText)
            self.stack.addWidget(self.meta)
        self.player.setSource(QUrl.fromLocalFile(self.path))
        play = QToolButton()
        play.setIcon(icons.glyph_icon("resume"))
        play.setToolTip(tr("Play"))
        play.clicked.connect(self.player.play)
        pause = QToolButton()
        pause.setIcon(icons.glyph_icon("pause"))
        pause.setToolTip(tr("Pause"))
        pause.clicked.connect(self.player.pause)
        stop = QToolButton()
        stop.setIcon(icons.glyph_icon("cancel"))
        stop.setToolTip(tr("Stop"))
        stop.clicked.connect(self.player.stop)
        self.seek = QSlider(Qt.Horizontal)
        self.seek.sliderMoved.connect(self.player.setPosition)
        self.time_lab = QLabel("0:00 / 0:00")
        vol = QSlider(Qt.Horizontal)
        vol.setRange(0, 100)
        vol.setValue(80)
        vol.setMaximumWidth(120)
        vol.valueChanged.connect(lambda v: self.audio.setVolume(v / 100))
        self.audio.setVolume(0.8)
        for w in (play, pause, stop):
            self.tools.addWidget(w)
        self.tools.addWidget(self.seek, 1)
        self.tools.addWidget(self.time_lab)
        self.tools.addWidget(QLabel(tr("Volume")))
        self.tools.addWidget(vol)

        def fmt(ms):
            s = int(ms / 1000)
            return f"{s // 60}:{s % 60:02d}"

        def pos(p):
            if not self.seek.isSliderDown():
                self.seek.setValue(p)
            self.time_lab.setText(f"{fmt(p)} / {fmt(self.player.duration())}")
        self.player.positionChanged.connect(pos)
        self.player.durationChanged.connect(lambda d: self.seek.setRange(0, d))
        self.player.errorOccurred.connect(lambda *_: self.info.setText(tr("Playback error: {e}", e=self.player.errorString())))

        if not video:
            def meta_changed():
                md = self.player.metaData()
                rows = []
                for key, label in ((QMediaMetaData.Title, tr("Title")), (QMediaMetaData.ContributingArtist, tr("Artist")),
                                   (QMediaMetaData.AlbumArtist, tr("Album artist")), (QMediaMetaData.AlbumTitle, tr("Album")),
                                   (QMediaMetaData.Genre, tr("Genre")), (QMediaMetaData.Date, tr("Date")),
                                   (QMediaMetaData.TrackNumber, tr("Track")), (QMediaMetaData.AudioCodec, tr("Codec")),
                                   (QMediaMetaData.AudioBitRate, tr("Bitrate"))):
                    v = md.value(key)
                    if v not in (None, "", 0, []):
                        if isinstance(v, list):
                            v = ", ".join(map(str, v))
                        if key == QMediaMetaData.AudioBitRate:
                            v = f"{int(v) // 1000} kbit/s"
                        if hasattr(v, "toString"):
                            v = v.toString()
                        rows.append(f"<tr><td style='color:gray;padding-right:12px'>{label}</td><td><b>{v}</b></td></tr>")
                rows += self._wav_info()
                self.meta.setText(f"<h2>♫ {self.name}</h2><table>{''.join(rows)}</table>")
            self.player.metaDataChanged.connect(meta_changed)
            QTimer.singleShot(300, meta_changed)
        self.info.setText(human_size(self.file_size))
        self.player.play()

    def _wav_info(self):
        if not self.name.lower().endswith(".wav"):
            return []
        import wave
        try:
            with wave.open(self.path) as w:
                return [f"<tr><td style='color:gray;padding-right:12px'>WAV</td><td><b>{w.getframerate()} Hz, "
                        f"{w.getsampwidth() * 8} bit, {w.getnchannels()} ch</b></td></tr>"]
        except Exception:
            return []

    def _show_video(self):
        self._show_audio(video=True)

    def closeEvent(self, e):
        if self.player:
            self.player.stop()
        super().closeEvent(e)
