// Traductions : français, anglais, espagnol, portugais, allemand, italien.
// Pour ajouter une langue : copier un bloc, traduire, et l'ajouter à LANGS.

export const LANGS = [
  { code: "fr", name: "Français" },
  { code: "en", name: "English" },
  { code: "es", name: "Español" },
  { code: "pt", name: "Português" },
  { code: "de", name: "Deutsch" },
  { code: "it", name: "Italiano" }
];

export const I18N = {
  fr: {
    add: "Ajouter des fichiers…", dropTitle: "Déposez vos fichiers audio ici", dropSub: "ou cliquez sur « Ajouter des fichiers »",
    format: "Format de sortie", quality: "Débit", sampleRate: "Fréquence", channels: "Canaux", same: "Identique à la source",
    mono: "Mono", stereo: "Stéréo", outFolder: "Dossier de sortie", sameFolder: "Dossier du fichier source", choose: "Choisir…",
    convertOnAdd: "Convertir dès l’ajout", saveAll: "Enregistrer tout", save: "Enregistrer", clear: "Tout effacer",
    cancel: "Annuler", remove: "Retirer", stWaiting: "En attente", stQueued: "Dans la file", stConverting: "Conversion…",
    stDone: "Terminé", stError: "Erreur", stCancelled: "Annulé",
    legendLow: "Peu compressé", legendMid: "Moyennement compressé", legendHigh: "Très compressé",
    settings: "Réglages", language: "Langue", theme: "Apparence", themeSystem: "Système", themeDark: "Sombre", themeLight: "Clair",
    close: "Fermer", about: "À propos", aboutTitle: "À propos de Fuzzy Audio Converter", version: "Version", publisher: "Éditeur",
    engine: "Moteur de conversion", filesCount: "{n} fichier(s)", doneCount: "{done}/{total} terminés",
    pickFolder: "Choisir le dossier de sortie", errMissing: "Moteur FFmpeg introuvable.", errFailed: "La conversion a échoué.",
    menuPrefs: "Préférences…", menuFile: "Fichier", menuEdit: "Édition", menuWindow: "Fenêtre",
    hide: "Masquer", hideOthers: "Masquer les autres", showAll: "Tout afficher", quit: "Quitter",
    undo: "Annuler", redo: "Rétablir", cut: "Couper", copy: "Copier", paste: "Coller", selectAll: "Tout sélectionner",
    minimize: "Réduire", closeWin: "Fermer la fenêtre"
  },
  en: {
    add: "Add Files…", dropTitle: "Drop your audio files here", dropSub: "or click “Add Files”",
    format: "Output format", quality: "Bitrate", sampleRate: "Sample rate", channels: "Channels", same: "Same as source",
    mono: "Mono", stereo: "Stereo", outFolder: "Output folder", sameFolder: "Source file folder", choose: "Choose…",
    convertOnAdd: "Convert as soon as added", saveAll: "Save All", save: "Save", clear: "Clear All",
    cancel: "Cancel", remove: "Remove", stWaiting: "Waiting", stQueued: "Queued", stConverting: "Converting…",
    stDone: "Done", stError: "Error", stCancelled: "Cancelled",
    legendLow: "Lightly compressed", legendMid: "Moderately compressed", legendHigh: "Highly compressed",
    settings: "Settings", language: "Language", theme: "Appearance", themeSystem: "System", themeDark: "Dark", themeLight: "Light",
    close: "Close", about: "About", aboutTitle: "About Fuzzy Audio Converter", version: "Version", publisher: "Publisher",
    engine: "Conversion engine", filesCount: "{n} file(s)", doneCount: "{done}/{total} done",
    pickFolder: "Choose the output folder", errMissing: "FFmpeg engine not found.", errFailed: "Conversion failed.",
    menuPrefs: "Preferences…", menuFile: "File", menuEdit: "Edit", menuWindow: "Window",
    hide: "Hide", hideOthers: "Hide Others", showAll: "Show All", quit: "Quit",
    undo: "Undo", redo: "Redo", cut: "Cut", copy: "Copy", paste: "Paste", selectAll: "Select All",
    minimize: "Minimize", closeWin: "Close Window"
  },
  es: {
    add: "Añadir archivos…", dropTitle: "Suelta aquí tus archivos de audio", dropSub: "o haz clic en «Añadir archivos»",
    format: "Formato de salida", quality: "Tasa de bits", sampleRate: "Frecuencia", channels: "Canales", same: "Igual que el origen",
    mono: "Mono", stereo: "Estéreo", outFolder: "Carpeta de salida", sameFolder: "Carpeta del archivo de origen", choose: "Elegir…",
    convertOnAdd: "Convertir al añadir", saveAll: "Guardar todo", save: "Guardar", clear: "Borrar todo",
    cancel: "Cancelar", remove: "Quitar", stWaiting: "En espera", stQueued: "En cola", stConverting: "Convirtiendo…",
    stDone: "Terminado", stError: "Error", stCancelled: "Cancelado",
    legendLow: "Poco comprimido", legendMid: "Moderadamente comprimido", legendHigh: "Muy comprimido",
    settings: "Ajustes", language: "Idioma", theme: "Apariencia", themeSystem: "Sistema", themeDark: "Oscuro", themeLight: "Claro",
    close: "Cerrar", about: "Acerca de", aboutTitle: "Acerca de Fuzzy Audio Converter", version: "Versión", publisher: "Editor",
    engine: "Motor de conversión", filesCount: "{n} archivo(s)", doneCount: "{done}/{total} terminados",
    pickFolder: "Elegir la carpeta de salida", errMissing: "No se encuentra el motor FFmpeg.", errFailed: "La conversión ha fallado.",
    menuPrefs: "Preferencias…", menuFile: "Archivo", menuEdit: "Edición", menuWindow: "Ventana",
    hide: "Ocultar", hideOthers: "Ocultar otros", showAll: "Mostrar todo", quit: "Salir",
    undo: "Deshacer", redo: "Rehacer", cut: "Cortar", copy: "Copiar", paste: "Pegar", selectAll: "Seleccionar todo",
    minimize: "Minimizar", closeWin: "Cerrar ventana"
  },
  pt: {
    add: "Adicionar ficheiros…", dropTitle: "Largue aqui os seus ficheiros de áudio", dropSub: "ou clique em «Adicionar ficheiros»",
    format: "Formato de saída", quality: "Taxa de bits", sampleRate: "Frequência", channels: "Canais", same: "Igual à origem",
    mono: "Mono", stereo: "Estéreo", outFolder: "Pasta de saída", sameFolder: "Pasta do ficheiro de origem", choose: "Escolher…",
    convertOnAdd: "Converter ao adicionar", saveAll: "Guardar tudo", save: "Guardar", clear: "Limpar tudo",
    cancel: "Cancelar", remove: "Remover", stWaiting: "Em espera", stQueued: "Na fila", stConverting: "A converter…",
    stDone: "Concluído", stError: "Erro", stCancelled: "Cancelado",
    legendLow: "Pouco comprimido", legendMid: "Moderadamente comprimido", legendHigh: "Muito comprimido",
    settings: "Definições", language: "Idioma", theme: "Aparência", themeSystem: "Sistema", themeDark: "Escuro", themeLight: "Claro",
    close: "Fechar", about: "Sobre", aboutTitle: "Sobre o Fuzzy Audio Converter", version: "Versão", publisher: "Editor",
    engine: "Motor de conversão", filesCount: "{n} ficheiro(s)", doneCount: "{done}/{total} concluídos",
    pickFolder: "Escolher a pasta de saída", errMissing: "Motor FFmpeg não encontrado.", errFailed: "A conversão falhou.",
    menuPrefs: "Preferências…", menuFile: "Ficheiro", menuEdit: "Editar", menuWindow: "Janela",
    hide: "Ocultar", hideOthers: "Ocultar outras", showAll: "Mostrar tudo", quit: "Sair",
    undo: "Desfazer", redo: "Refazer", cut: "Cortar", copy: "Copiar", paste: "Colar", selectAll: "Selecionar tudo",
    minimize: "Minimizar", closeWin: "Fechar janela"
  },
  de: {
    add: "Dateien hinzufügen…", dropTitle: "Audiodateien hier ablegen", dropSub: "oder auf „Dateien hinzufügen“ klicken",
    format: "Ausgabeformat", quality: "Bitrate", sampleRate: "Abtastrate", channels: "Kanäle", same: "Wie Quelle",
    mono: "Mono", stereo: "Stereo", outFolder: "Ausgabeordner", sameFolder: "Ordner der Quelldatei", choose: "Auswählen…",
    convertOnAdd: "Sofort beim Hinzufügen konvertieren", saveAll: "Alle sichern", save: "Sichern", clear: "Alle entfernen",
    cancel: "Abbrechen", remove: "Entfernen", stWaiting: "Wartet", stQueued: "In der Warteschlange", stConverting: "Konvertiere…",
    stDone: "Fertig", stError: "Fehler", stCancelled: "Abgebrochen",
    legendLow: "Wenig komprimiert", legendMid: "Mittel komprimiert", legendHigh: "Stark komprimiert",
    settings: "Einstellungen", language: "Sprache", theme: "Darstellung", themeSystem: "System", themeDark: "Dunkel", themeLight: "Hell",
    close: "Schließen", about: "Über", aboutTitle: "Über Fuzzy Audio Converter", version: "Version", publisher: "Herausgeber",
    engine: "Konvertierungs-Engine", filesCount: "{n} Datei(en)", doneCount: "{done}/{total} fertig",
    pickFolder: "Ausgabeordner wählen", errMissing: "FFmpeg-Engine nicht gefunden.", errFailed: "Konvertierung fehlgeschlagen.",
    menuPrefs: "Einstellungen…", menuFile: "Ablage", menuEdit: "Bearbeiten", menuWindow: "Fenster",
    hide: "Ausblenden", hideOthers: "Andere ausblenden", showAll: "Alle einblenden", quit: "Beenden",
    undo: "Widerrufen", redo: "Wiederholen", cut: "Ausschneiden", copy: "Kopieren", paste: "Einsetzen", selectAll: "Alles auswählen",
    minimize: "Minimieren", closeWin: "Fenster schließen"
  },
  it: {
    add: "Aggiungi file…", dropTitle: "Trascina qui i tuoi file audio", dropSub: "oppure fai clic su «Aggiungi file»",
    format: "Formato di uscita", quality: "Bitrate", sampleRate: "Frequenza", channels: "Canali", same: "Uguale all’origine",
    mono: "Mono", stereo: "Stereo", outFolder: "Cartella di destinazione", sameFolder: "Cartella del file di origine", choose: "Scegli…",
    convertOnAdd: "Converti subito all’aggiunta", saveAll: "Salva tutto", save: "Salva", clear: "Cancella tutto",
    cancel: "Annulla", remove: "Rimuovi", stWaiting: "In attesa", stQueued: "In coda", stConverting: "Conversione…",
    stDone: "Completato", stError: "Errore", stCancelled: "Annullato",
    legendLow: "Poco compresso", legendMid: "Mediamente compresso", legendHigh: "Molto compresso",
    settings: "Impostazioni", language: "Lingua", theme: "Aspetto", themeSystem: "Sistema", themeDark: "Scuro", themeLight: "Chiaro",
    close: "Chiudi", about: "Informazioni", aboutTitle: "Informazioni su Fuzzy Audio Converter", version: "Versione", publisher: "Editore",
    engine: "Motore di conversione", filesCount: "{n} file", doneCount: "{done}/{total} completati",
    pickFolder: "Scegli la cartella di destinazione", errMissing: "Motore FFmpeg non trovato.", errFailed: "Conversione non riuscita.",
    menuPrefs: "Impostazioni…", menuFile: "File", menuEdit: "Modifica", menuWindow: "Finestra",
    hide: "Nascondi", hideOthers: "Nascondi altre", showAll: "Mostra tutto", quit: "Esci",
    undo: "Annulla", redo: "Ripeti", cut: "Taglia", copy: "Copia", paste: "Incolla", selectAll: "Seleziona tutto",
    minimize: "Riduci", closeWin: "Chiudi finestra"
  }
};

export function detectLang() {
  const code = (navigator.language || "en").slice(0, 2).toLowerCase();
  return LANGS.some((l) => l.code === code) ? code : "en";
}
