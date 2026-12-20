"""Point d'entrée de Fuzzy Commander."""
from __future__ import annotations

import os
import sys


def main():
    # HiDPI correct sur toutes les plateformes
    os.environ.setdefault("QT_ENABLE_HIGHDPI_SCALING", "1")
    from PySide6.QtCore import QCoreApplication, Qt
    from PySide6.QtWidgets import QApplication

    from . import APP_NAME, ORG_DOMAIN, PUBLISHER, VERSION
    from .i18n import set_language
    from .settings import settings
    from .theme import apply_theme

    QCoreApplication.setOrganizationName(PUBLISHER)
    QCoreApplication.setOrganizationDomain(ORG_DOMAIN)
    QCoreApplication.setApplicationName(APP_NAME)
    QCoreApplication.setApplicationVersion(VERSION)
    app = QApplication(sys.argv)
    app.setApplicationDisplayName(APP_NAME)

    s = settings()
    set_language(s["language"])
    # traductions des boutons standard de Qt (OK/Annuler, boîtes de fichiers…)
    from PySide6.QtCore import QLibraryInfo, QTranslator
    from .i18n import current_language
    qt_tr = QTranslator(app)
    if qt_tr.load(f"qtbase_{current_language()}", QLibraryInfo.path(QLibraryInfo.TranslationsPath)):
        app.installTranslator(qt_tr)
    apply_theme(app, s["theme"])

    from .ui import icons
    from .ui.main_window import MainWindow

    app.setWindowIcon(icons.app_icon())
    w = MainWindow()

    # suivre le thème du système en direct
    try:
        def on_scheme(_):
            if s["theme"] == "system":
                apply_theme(app, "system")
                w.refresh_theme()
        app.styleHints().colorSchemeChanged.connect(on_scheme)
    except Exception:
        pass

    # chemin passé en argument : ouvrir dans le panneau gauche
    if len(sys.argv) > 1 and os.path.exists(sys.argv[1]):
        w.go_to_location(w.left, os.path.abspath(sys.argv[1]))
    w.show()
    sys.exit(app.exec())


if __name__ == "__main__":
    main()
