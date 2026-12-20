import Foundation

/// Langues disponibles (la langue source des textes de l'interface est le français).
enum Lang: String, CaseIterable, Identifiable {
    case en, de, es, fr, it, pt
    var id: String { rawValue }
    var label: String {
        switch self {
        case .en: return "English"
        case .de: return "Deutsch"
        case .es: return "Español"
        case .fr: return "Français"
        case .it: return "Italiano"
        case .pt: return "Português"
        }
    }
}

enum L10n {
    /// Ordre des traductions dans `table`.
    static let order = ["en", "de", "es", "it", "pt"]
    static let supported = ["en", "de", "es", "fr", "it", "pt"]

    /// Langue effective : choix de l'utilisateur, sinon langue du système (anglais par défaut).
    static var current: String {
        let pref = UserDefaults.standard.string(forKey: "language") ?? "auto"
        if supported.contains(pref) { return pref }
        for l in Locale.preferredLanguages {
            let code = String(l.prefix(2))
            if supported.contains(code) { return code }
        }
        return "en"
    }

    static let table: [String: [String]] = [
        "Réglages": ["Settings", "Einstellungen", "Ajustes", "Impostazioni", "Ajustes"],
        "Type": ["Type", "Typ", "Tipo", "Tipo", "Tipo"],
        "Masquer les fichiers cachés": ["Hide hidden files", "Versteckte Dateien ausblenden", "Ocultar archivos ocultos", "Nascondi file nascosti", "Ocultar arquivos ocultos"],
        "Format de liste non reconnu : %@": ["Unrecognized listing format: %@", "Listenformat nicht erkannt: %@", "Formato de lista no reconocido: %@", "Formato dell'elenco non riconosciuto: %@", "Formato de lista não reconhecido: %@"],
        "Sécurité": ["Security", "Sicherheit", "Seguridad", "Sicurezza", "Segurança"],
        "Verrouillage automatique": ["Auto-lock", "Automatische Sperre", "Bloqueo automático", "Blocco automatico", "Bloqueio automático"],
        "Jamais": ["Never", "Nie", "Nunca", "Mai", "Nunca"],
        "Après %d min d'inactivité": ["After %d min of inactivity", "Nach %d Min. Inaktivität", "Tras %d min de inactividad", "Dopo %d min di inattività", "Após %d min de inatividade"],
        "Le coffre se verrouille après ce délai sans clavier ni souris ; les sessions ouvertes restent actives.": ["The vault locks after this delay without keyboard or mouse activity; open sessions stay active.", "Der Tresor wird nach dieser Zeit ohne Tastatur- oder Mausaktivität gesperrt; offene Sitzungen bleiben aktiv.", "La bóveda se bloquea tras este tiempo sin actividad de teclado o ratón; las sesiones abiertas siguen activas.", "La cassaforte si blocca dopo questo tempo senza attività di tastiera o mouse; le sessioni aperte restano attive.", "O cofre é bloqueado após esse tempo sem atividade de teclado ou mouse; as sessões abertas continuam ativas."],
        "À propos de Fuzzy Deck Connect": ["About Fuzzy Deck Connect", "Über Fuzzy Deck Connect", "Acerca de Fuzzy Deck Connect", "Informazioni su Fuzzy Deck Connect", "Sobre o Fuzzy Deck Connect"],
        "Coffre": ["Vault", "Tresor", "Bóveda", "Cassaforte", "Cofre"],
        "Verrouiller": ["Lock", "Sperren", "Bloquear", "Blocca", "Bloquear"],
        "Onglets": ["Tabs", "Tabs", "Pestañas", "Schede", "Abas"],
        "Fermer l'onglet": ["Close Tab", "Tab schließen", "Cerrar pestaña", "Chiudi scheda", "Fechar aba"],
        "Onglet suivant": ["Next Tab", "Nächster Tab", "Pestaña siguiente", "Scheda successiva", "Próxima aba"],
        "Onglet précédent": ["Previous Tab", "Vorheriger Tab", "Pestaña anterior", "Scheda precedente", "Aba anterior"],
        "Liste des connexions": ["Connection List", "Verbindungsliste", "Lista de conexiones", "Elenco connessioni", "Lista de conexões"],
        "Gestionnaire de connexions SSH, SFTP, FTP, VNC et RDP.\nCoffre local chiffré (AES-256).": ["Connection manager for SSH, SFTP, FTP, VNC and RDP.\nLocal encrypted vault (AES-256).", "Verbindungsmanager für SSH, SFTP, FTP, VNC und RDP.\nLokaler verschlüsselter Tresor (AES-256).", "Gestor de conexiones SSH, SFTP, FTP, VNC y RDP.\nBóveda local cifrada (AES-256).", "Gestore di connessioni SSH, SFTP, FTP, VNC e RDP.\nCassaforte locale cifrata (AES-256).", "Gestor de conexões SSH, SFTP, FTP, VNC e RDP.\nCofre local criptografado (AES-256)."],
        "Fuzzy Deck Connect : dossier introuvable, répertoire par défaut conservé.": ["Fuzzy Deck Connect: folder not found, staying in the default directory.", "Fuzzy Deck Connect: Ordner nicht gefunden, Standardverzeichnis bleibt aktiv.", "Fuzzy Deck Connect: carpeta no encontrada, se mantiene el directorio predeterminado.", "Fuzzy Deck Connect: cartella non trovata, resta la directory predefinita.", "Fuzzy Deck Connect: pasta não encontrada, mantendo o diretório padrão."],
        "Dossier distant par défaut : tapez cd %@ dans sftp.": ["Default remote folder: type cd %@ in sftp.", "Standard-Remote-Ordner: Geben Sie in sftp cd %@ ein.", "Carpeta remota predeterminada: escriba cd %@ en sftp.", "Cartella remota predefinita: digitare cd %@ in sftp.", "Pasta remota padrão: digite cd %@ no sftp."],
        "Impossible d'ouvrir Terminal": ["Unable to open Terminal", "Terminal kann nicht geöffnet werden", "No se puede abrir Terminal", "Impossibile aprire Terminale", "Não foi possível abrir o Terminal"],
        "Erreur RDP": ["RDP error", "RDP-Fehler", "Error de RDP", "Errore RDP", "Erro de RDP"],
        "Copier": ["Copy", "Kopieren", "Copiar", "Copia", "Copiar"],
        "Coller": ["Paste", "Einfügen", "Pegar", "Incolla", "Colar"],
        "Tout sélectionner": ["Select All", "Alles auswählen", "Seleccionar todo", "Seleziona tutto", "Selecionar tudo"],
        "L'empreinte du serveur a changé": ["The server fingerprint has changed", "Der Fingerabdruck des Servers hat sich geändert", "La huella del servidor ha cambiado", "L'impronta del server è cambiata", "A impressão digital do servidor mudou"],
        "ssh a refusé la connexion à %@ : la clé enregistrée dans known_hosts ne correspond plus. C'est normal si le serveur a été réinstallé ou si son adresse a été réattribuée à un autre appareil. Si vous n'avez rien changé côté serveur, ne continuez pas : cela peut être une interception.": ["ssh refused the connection to %@: the key stored in known_hosts no longer matches. This is normal if the server was reinstalled or its address was reassigned to another device. If you did not change anything on the server, do not continue: this could be an interception.", "ssh hat die Verbindung zu %@ abgelehnt: Der in known_hosts gespeicherte Schlüssel stimmt nicht mehr überein. Das ist normal, wenn der Server neu installiert wurde oder seine Adresse einem anderen Gerät zugewiesen wurde. Wenn Sie serverseitig nichts geändert haben, fahren Sie nicht fort: Es könnte ein Abhörversuch sein.", "ssh ha rechazado la conexión a %@: la clave guardada en known_hosts ya no coincide. Es normal si el servidor se reinstaló o si su dirección se asignó a otro dispositivo. Si no ha cambiado nada en el servidor, no continúe: podría tratarse de una interceptación.", "ssh ha rifiutato la connessione a %@: la chiave salvata in known_hosts non corrisponde più. È normale se il server è stato reinstallato o se il suo indirizzo è stato riassegnato a un altro dispositivo. Se non hai modificato nulla sul server, non proseguire: potrebbe trattarsi di un'intercettazione.", "O ssh recusou a conexão com %@: a chave registrada em known_hosts não corresponde mais. Isso é normal se o servidor foi reinstalado ou se o endereço foi atribuído a outro dispositivo. Se você não alterou nada no servidor, não continue: pode ser uma interceptação."],
        "Nouvelle empreinte : %@": ["New fingerprint: %@", "Neuer Fingerabdruck: %@", "Nueva huella: %@", "Nuova impronta: %@", "Nova impressão digital: %@"],
        "Remplacer l'ancienne clé et reconnecter": ["Replace the old key and reconnect", "Alten Schlüssel ersetzen und neu verbinden", "Reemplazar la clave antigua y reconectar", "Sostituisci la vecchia chiave e riconnetti", "Substituir a chave antiga e reconectar"],
        "Session terminée": ["Session ended", "Sitzung beendet", "Sesión terminada", "Sessione terminata", "Sessão encerrada"],
        "Code de sortie : %d": ["Exit code: %d", "Exit-Code: %d", "Código de salida: %d", "Codice di uscita: %d", "Código de saída: %d"],
        "Reconnecter": ["Reconnect", "Neu verbinden", "Reconectar", "Riconnetti", "Reconectar"],
        "Connexions": ["Connections", "Verbindungen", "Conexiones", "Connessioni", "Conexões"],
        "Apparence": ["Appearance", "Erscheinungsbild", "Apariencia", "Aspetto", "Aparência"],
        "Thème": ["Theme", "Design", "Tema", "Tema", "Tema"],
        "Langue": ["Language", "Sprache", "Idioma", "Lingua", "Idioma"],
        "Automatique (système)": ["Automatic (system)", "Automatisch (System)", "Automático (sistema)", "Automatica (sistema)", "Automático (sistema)"],
        "Souris et presse-papiers": ["Mouse and clipboard", "Maus und Zwischenablage", "Ratón y portapapeles", "Mouse e appunti", "Mouse e área de transferência"],
        "Copier automatiquement le texte sélectionné": ["Automatically copy selected text", "Ausgewählten Text automatisch kopieren", "Copiar automáticamente el texto seleccionado", "Copia automaticamente il testo selezionato", "Copiar automaticamente o texto selecionado"],
        "Sélection à la souris prioritaire (sinon Maj + glisser)": ["Mouse selection takes priority (otherwise Shift + drag)", "Mausauswahl hat Vorrang (sonst Umschalt + Ziehen)", "Selección con el ratón prioritaria (si no, Mayús + arrastrar)", "Selezione con il mouse prioritaria (altrimenti Maiusc + trascina)", "Seleção com o mouse prioritária (senão Shift + arrastar)"],
        "Clic du milieu : coller. Clic droit : menu Copier / Coller.": ["Middle click: paste. Right click: Copy / Paste menu.", "Mittelklick: Einfügen. Rechtsklick: Menü Kopieren / Einfügen.", "Clic central: pegar. Clic derecho: menú Copiar / Pegar.", "Clic centrale: incolla. Clic destro: menu Copia / Incolla.", "Clique do meio: colar. Clique direito: menu Copiar / Colar."],
        "Version": ["Version", "Version", "Versión", "Versione", "Versão"],
        "Mot de passe maître incorrect.": ["Incorrect master password.", "Falsches Master-Passwort.", "Contraseña maestra incorrecta.", "Password principale errata.", "Senha mestra incorreta."],
        "Fichier de coffre illisible ou corrompu.": ["Vault file unreadable or corrupted.", "Tresordatei nicht lesbar oder beschädigt.", "Archivo de bóveda ilegible o dañado.", "File della cassaforte illeggibile o danneggiato.", "Arquivo do cofre ilegível ou corrompido."],
        "Un coffre existe déjà à cet emplacement.": ["A vault already exists at this location.", "An diesem Ort existiert bereits ein Tresor.", "Ya existe una bóveda en esta ubicación.", "Esiste già una cassaforte in questa posizione.", "Já existe um cofre neste local."],
        "Écriture du coffre impossible : %@": ["Unable to write the vault: %@", "Tresor kann nicht geschrieben werden: %@", "No se puede escribir la bóveda: %@", "Impossibile scrivere la cassaforte: %@", "Não foi possível gravar o cofre: %@"],
        "Système": ["System", "System", "Sistema", "Sistema", "Sistema"],
        "Clair": ["Light", "Hell", "Claro", "Chiaro", "Claro"],
        "Sombre": ["Dark", "Dunkel", "Oscuro", "Scuro", "Escuro"],
        "Choisir": ["Choose", "Auswählen", "Elegir", "Scegli", "Escolher"],
        "Choisissez un fichier de coffre Fuzzy Deck Connect (.vault)": ["Choose a Fuzzy Deck Connect vault file (.vault)", "Wählen Sie eine Fuzzy Deck Connect-Tresordatei (.vault)", "Elija un archivo de bóveda de Fuzzy Deck Connect (.vault)", "Scegli un file di cassaforte Fuzzy Deck Connect (.vault)", "Escolha um arquivo de cofre do Fuzzy Deck Connect (.vault)"],
        "Nouveau dossier pour le coffre": ["New folder for the vault", "Neuer Ordner für den Tresor", "Nueva carpeta para la bóveda", "Nuova cartella per la cassaforte", "Nova pasta para o cofre"],
        "Déplacement impossible": ["Unable to move", "Verschieben nicht möglich", "No se puede mover", "Impossibile spostare", "Não foi possível mover"],
        "Créer votre coffre Fuzzy Deck Connect": ["Create your Fuzzy Deck Connect vault", "Fuzzy Deck Connect-Tresor erstellen", "Cree su bóveda de Fuzzy Deck Connect", "Crea la tua cassaforte Fuzzy Deck Connect", "Crie o seu cofre do Fuzzy Deck Connect"],
        "Vos connexions et mots de passe sont chiffrés (AES-256) dans un fichier local protégé par un mot de passe maître. Sans ce mot de passe, il est impossible de les récupérer.": ["Your connections and passwords are encrypted (AES-256) in a local file protected by a master password. Without this password, they cannot be recovered.", "Ihre Verbindungen und Passwörter werden (AES-256) in einer lokalen Datei verschlüsselt, die durch ein Master-Passwort geschützt ist. Ohne dieses Passwort ist eine Wiederherstellung unmöglich.", "Sus conexiones y contraseñas se cifran (AES-256) en un archivo local protegido por una contraseña maestra. Sin esta contraseña, es imposible recuperarlas.", "Le tue connessioni e password sono cifrate (AES-256) in un file locale protetto da una password principale. Senza questa password è impossibile recuperarle.", "Suas conexões e senhas são criptografadas (AES-256) em um arquivo local protegido por uma senha mestra. Sem essa senha, é impossível recuperá-las."],
        "Dossier du coffre": ["Vault folder", "Tresor-Ordner", "Carpeta de la bóveda", "Cartella della cassaforte", "Pasta do cofre"],
        "Choisir…": ["Choose…", "Auswählen …", "Elegir…", "Scegli…", "Escolher…"],
        "Où stocker le fichier ConnectDeck.vault ?": ["Where should ConnectDeck.vault be stored?", "Wo soll die Datei ConnectDeck.vault gespeichert werden?", "¿Dónde guardar el archivo ConnectDeck.vault?", "Dove salvare il file ConnectDeck.vault?", "Onde armazenar o arquivo ConnectDeck.vault?"],
        "Mot de passe maître (8 caractères min.)": ["Master password (8 characters min.)", "Master-Passwort (mind. 8 Zeichen)", "Contraseña maestra (mín. 8 caracteres)", "Password principale (min. 8 caratteri)", "Senha mestra (mín. 8 caracteres)"],
        "Confirmation": ["Confirmation", "Bestätigung", "Confirmación", "Conferma", "Confirmação"],
        "Importer mes connexions existantes (lecture unique du Trousseau)": ["Import my existing connections (one-time Keychain read)", "Vorhandene Verbindungen importieren (einmaliges Lesen des Schlüsselbunds)", "Importar mis conexiones existentes (lectura única del Llavero)", "Importa le mie connessioni esistenti (lettura unica del Portachiavi)", "Importar minhas conexões existentes (leitura única do Chaveiro)"],
        "Ouvrir un coffre existant…": ["Open an existing vault…", "Vorhandenen Tresor öffnen …", "Abrir una bóveda existente…", "Apri una cassaforte esistente…", "Abrir um cofre existente…"],
        "Créer le coffre": ["Create vault", "Tresor erstellen", "Crear bóveda", "Crea cassaforte", "Criar cofre"],
        "Coffre verrouillé": ["Vault locked", "Tresor gesperrt", "Bóveda bloqueada", "Cassaforte bloccata", "Cofre bloqueado"],
        "Mot de passe maître": ["Master password", "Master-Passwort", "Contraseña maestra", "Password principale", "Senha mestra"],
        "Déverrouiller": ["Unlock", "Entsperren", "Desbloquear", "Sblocca", "Desbloquear"],
        "Ouvrir un autre coffre…": ["Open another vault…", "Anderen Tresor öffnen …", "Abrir otra bóveda…", "Apri un'altra cassaforte…", "Abrir outro cofre…"],
        "Créer un nouveau coffre…": ["Create a new vault…", "Neuen Tresor erstellen …", "Crear una bóveda nueva…", "Crea una nuova cassaforte…", "Criar um novo cofre…"],
        "Mot de passe actuel": ["Current password", "Aktuelles Passwort", "Contraseña actual", "Password attuale", "Senha atual"],
        "Nouveau mot de passe (8 caractères min.)": ["New password (8 characters min.)", "Neues Passwort (mind. 8 Zeichen)", "Nueva contraseña (mín. 8 caracteres)", "Nuova password (min. 8 caratteri)", "Nova senha (mín. 8 caracteres)"],
        "Annuler": ["Cancel", "Abbrechen", "Cancelar", "Annulla", "Cancelar"],
        "Changer": ["Change", "Ändern", "Cambiar", "Cambia", "Alterar"],
        "Sans groupe": ["No group", "Keine Gruppe", "Sin grupo", "Nessun gruppo", "Sem grupo"],
        "Connecter": ["Connect", "Verbinden", "Conectar", "Connetti", "Conectar"],
        "Ouvrir dans Terminal.app": ["Open in Terminal.app", "In Terminal.app öffnen", "Abrir en Terminal.app", "Apri in Terminal.app", "Abrir no Terminal.app"],
        "Modifier…": ["Edit…", "Bearbeiten …", "Editar…", "Modifica…", "Editar…"],
        "Dupliquer": ["Duplicate", "Duplizieren", "Duplicar", "Duplica", "Duplicar"],
        "(copie)": ["(copy)", "(Kopie)", "(copia)", "(copia)", "(cópia)"],
        "Déplacer vers": ["Move to", "Verschieben nach", "Mover a", "Sposta in", "Mover para"],
        "Supprimer": ["Delete", "Löschen", "Eliminar", "Elimina", "Excluir"],
        "Rechercher": ["Search", "Suchen", "Buscar", "Cerca", "Pesquisar"],
        "Verrouiller le coffre": ["Lock the vault", "Tresor sperren", "Bloquear la bóveda", "Blocca la cassaforte", "Bloquear o cofre"],
        "Changer le mot de passe maître…": ["Change master password…", "Master-Passwort ändern …", "Cambiar la contraseña maestra…", "Cambia la password principale…", "Alterar a senha mestra…"],
        "Changer l'emplacement du coffre…": ["Change vault location…", "Tresor-Speicherort ändern …", "Cambiar la ubicación de la bóveda…", "Cambia la posizione della cassaforte…", "Alterar o local do cofre…"],
        "Afficher le coffre dans le Finder": ["Show vault in Finder", "Tresor im Finder anzeigen", "Mostrar la bóveda en el Finder", "Mostra la cassaforte nel Finder", "Mostrar o cofre no Finder"],
        "Coffre chiffré : verrouillage, mot de passe maître, emplacement": ["Encrypted vault: lock, master password, location", "Verschlüsselter Tresor: Sperren, Master-Passwort, Speicherort", "Bóveda cifrada: bloqueo, contraseña maestra, ubicación", "Cassaforte cifrata: blocco, password principale, posizione", "Cofre criptografado: bloqueio, senha mestra, local"],
        "Comptes": ["Accounts", "Konten", "Cuentas", "Account", "Contas"],
        "Gérer les comptes (utilisateurs et mots de passe)": ["Manage accounts (users and passwords)", "Konten verwalten (Benutzer und Passwörter)", "Gestionar cuentas (usuarios y contraseñas)", "Gestisci gli account (utenti e password)", "Gerenciar contas (usuários e senhas)"],
        "Nouvelle connexion": ["New connection", "Neue Verbindung", "Nueva conexión", "Nuova connessione", "Nova conexão"],
        "Aucune connexion sélectionnée": ["No connection selected", "Keine Verbindung ausgewählt", "Ninguna conexión seleccionada", "Nessuna connessione selezionata", "Nenhuma conexão selecionada"],
        "Choisissez une connexion ou créez-en une avec +": ["Choose a connection or create one with +", "Wählen Sie eine Verbindung oder erstellen Sie mit + eine neue", "Elija una conexión o cree una con +", "Scegli una connessione o creane una con +", "Escolha uma conexão ou crie uma com +"],
        "Hôte": ["Host", "Host", "Host", "Host", "Host"],
        "Port": ["Port", "Port", "Puerto", "Porta", "Porta"],
        "Utilisateur": ["User", "Benutzer", "Usuario", "Utente", "Usuário"],
        "Compte": ["Account", "Konto", "Cuenta", "Account", "Conta"],
        "Groupe": ["Group", "Gruppe", "Grupo", "Gruppo", "Grupo"],
        "Dossier distant": ["Remote folder", "Remote-Ordner", "Carpeta remota", "Cartella remota", "Pasta remota"],
        "Clé": ["Key", "Schlüssel", "Clave", "Chiave", "Chave"],
        "Notes": ["Notes", "Notizen", "Notas", "Note", "Notas"],
        "Copier le mot de passe": ["Copy password", "Passwort kopieren", "Copiar contraseña", "Copia password", "Copiar senha"],
        "Nom": ["Name", "Name", "Nombre", "Nome", "Nome"],
        "Protocole": ["Protocol", "Protokoll", "Protocolo", "Protocollo", "Protocolo"],
        "Identifiants propres": ["Own credentials", "Eigene Zugangsdaten", "Credenciales propias", "Credenziali proprie", "Credenciais próprias"],
        "Mot de passe": ["Password", "Passwort", "Contraseña", "Password", "Senha"],
        "Clé privée (optionnel)": ["Private key (optional)", "Privater Schlüssel (optional)", "Clave privada (opcional)", "Chiave privata (opzionale)", "Chave privada (opcional)"],
        "Dossier distant par défaut": ["Default remote folder", "Standard-Remote-Ordner", "Carpeta remota predeterminada", "Cartella remota predefinita", "Pasta remota padrão"],
        "Si ce dossier n'existe pas, la connexion s'ouvre dans le dossier par défaut du serveur.": ["If this folder does not exist, the connection opens in the server's default folder.", "Falls dieser Ordner nicht existiert, wird die Verbindung im Standardordner des Servers geöffnet.", "Si esta carpeta no existe, la conexión se abre en la carpeta predeterminada del servidor.", "Se questa cartella non esiste, la connessione si apre nella cartella predefinita del server.", "Se esta pasta não existir, a conexão abre na pasta padrão do servidor."],
        "Nouveau groupe…": ["New group…", "Neue Gruppe …", "Nuevo grupo…", "Nuovo gruppo…", "Novo grupo…"],
        "Nom du nouveau groupe": ["New group name", "Name der neuen Gruppe", "Nombre del nuevo grupo", "Nome del nuovo gruppo", "Nome do novo grupo"],
        "Enregistrer": ["Save", "Speichern", "Guardar", "Salva", "Salvar"],
        "Nouveau compte": ["New account", "Neues Konto", "Nueva cuenta", "Nuovo account", "Nova conta"],
        "Un compte regroupe un nom d'utilisateur et un mot de passe réutilisables par plusieurs connexions.": ["An account groups a username and password that can be reused by several connections.", "Ein Konto fasst einen Benutzernamen und ein Passwort zusammen, die von mehreren Verbindungen verwendet werden können.", "Una cuenta agrupa un nombre de usuario y una contraseña reutilizables en varias conexiones.", "Un account raggruppa un nome utente e una password riutilizzabili da più connessioni.", "Uma conta reúne um nome de usuário e uma senha reutilizáveis por várias conexões."],
        "Aucun compte pour l'instant.": ["No accounts yet.", "Noch keine Konten.", "Aún no hay cuentas.", "Nessun account per ora.", "Nenhuma conta por enquanto."],
        "%@ · %d connexion(s)": ["%@ · %d connection(s)", "%@ · %d Verbindung(en)", "%@ · %d conexión(es)", "%@ · %d connessione/i", "%@ · %d conexão(ões)"],
        "Modifier": ["Edit", "Bearbeiten", "Editar", "Modifica", "Editar"],
        "Fermer": ["Close", "Schließen", "Cerrar", "Chiudi", "Fechar"],
        "Supprimer ce compte ?": ["Delete this account?", "Dieses Konto löschen?", "¿Eliminar esta cuenta?", "Eliminare questo account?", "Excluir esta conta?"],
        "Les connexions qui l'utilisent conservent son nom d'utilisateur et son mot de passe.": ["Connections using it keep its username and password.", "Verbindungen, die es verwenden, behalten Benutzername und Passwort.", "Las conexiones que lo usan conservan su nombre de usuario y su contraseña.", "Le connessioni che lo usano conservano nome utente e password.", "As conexões que o usam mantêm seu nome de usuário e senha."],
        "Libellé": ["Label", "Bezeichnung", "Etiqueta", "Etichetta", "Rótulo"],
        "ex. Admin serveurs": ["e.g. Server admin", "z. B. Server-Admin", "p. ej. Admin servidores", "es. Admin server", "ex.: Admin servidores"],
        "Personnalisé": ["Custom", "Benutzerdefiniert", "Personalizado", "Personalizzato", "Personalizado"],
        "Défaut (thème de l'appli)": ["Default (app theme)", "Standard (App-Design)", "Predeterminado (tema de la app)", "Predefinito (tema dell'app)", "Padrão (tema do app)"],
        "Clé d'hôte modifiée pour %@ : supprimez l'ancienne entrée (ssh-keygen -R) ou utilisez l'onglet terminal.": ["Host key changed for %@: remove the old entry (ssh-keygen -R) or use the terminal tab.", "Hostschlüssel für %@ geändert: Entfernen Sie den alten Eintrag (ssh-keygen -R) oder nutzen Sie den Terminal-Tab.", "Clave de host modificada para %@: elimine la entrada antigua (ssh-keygen -R) o use la pestaña de terminal.", "Chiave host modificata per %@: rimuovi la vecchia voce (ssh-keygen -R) o usa la scheda terminale.", "Chave de host alterada para %@: remova a entrada antiga (ssh-keygen -R) ou use a aba de terminal."],
        "Connexion impossible": ["Connection failed", "Verbindung fehlgeschlagen", "No se pudo conectar", "Connessione impossibile", "Não foi possível conectar"],
        "Opération SFTP échouée": ["SFTP operation failed", "SFTP-Vorgang fehlgeschlagen", "Operación SFTP fallida", "Operazione SFTP non riuscita", "Operação SFTP falhou"],
        "Opération FTP échouée": ["FTP operation failed", "FTP-Vorgang fehlgeschlagen", "Operación FTP fallida", "Operazione FTP non riuscita", "Operação FTP falhou"],
        "Local": ["Local", "Lokal", "Local", "Locale", "Local"],
        "Connecté à %@": ["Connected to %@", "Verbunden mit %@", "Conectado a %@", "Connesso a %@", "Conectado a %@"],
        "Erreur : %@": ["Error: %@", "Fehler: %@", "Error: %@", "Errore: %@", "Erro: %@"],
        "Dossier %@ introuvable, dossier par défaut conservé.": ["Folder %@ not found, staying in the default folder.", "Ordner %@ nicht gefunden, Standardordner bleibt aktiv.", "Carpeta %@ no encontrada, se mantiene la carpeta predeterminada.", "Cartella %@ non trovata, resta la cartella predefinita.", "Pasta %@ não encontrada, mantendo a pasta padrão."],
        "Déplacement : %@": ["Moving: %@", "Verschieben: %@", "Moviendo: %@", "Spostamento: %@", "Movendo: %@"],
        "Copie : %@": ["Copying: %@", "Kopieren: %@", "Copiando: %@", "Copia: %@", "Copiando: %@"],
        "Dossier parent": ["Parent folder", "Übergeordneter Ordner", "Carpeta superior", "Cartella superiore", "Pasta superior"],
        "Chemin": ["Path", "Pfad", "Ruta", "Percorso", "Caminho"],
        "Actualiser": ["Refresh", "Aktualisieren", "Actualizar", "Aggiorna", "Atualizar"],
        "Afficher les fichiers cachés": ["Show hidden files", "Versteckte Dateien anzeigen", "Mostrar archivos ocultos", "Mostra file nascosti", "Mostrar arquivos ocultos"],
        "Taille": ["Size", "Größe", "Tamaño", "Dimensione", "Tamanho"],
        "Date": ["Date", "Datum", "Fecha", "Data", "Data"],
        "Déplacer": ["Move", "Verschieben", "Mover", "Sposta", "Mover"],
        "Nouveau dossier": ["New folder", "Neuer Ordner", "Nueva carpeta", "Nuova cartella", "Nova pasta"],
        "Renommer": ["Rename", "Umbenennen", "Renombrar", "Rinomina", "Renomear"],
        "Mot de passe requis pour %@": ["Password required for %@", "Passwort erforderlich für %@", "Se requiere contraseña para %@", "Password richiesta per %@", "Senha necessária para %@"],
        "Se connecter": ["Connect", "Anmelden", "Iniciar sesión", "Accedi", "Entrar"],
        "%d élément(s) · %d sélectionné(s) · %@": ["%d item(s) · %d selected · %@", "%d Element(e) · %d ausgewählt · %@", "%d elemento(s) · %d seleccionado(s) · %@", "%d elemento/i · %d selezionato/i · %@", "%d item(ns) · %d selecionado(s) · %@"],
        "Transferts": ["Transfers", "Übertragungen", "Transferencias", "Trasferimenti", "Transferências"],
        "Effacer les terminés": ["Clear finished", "Abgeschlossene entfernen", "Borrar terminadas", "Rimuovi completati", "Limpar concluídas"],
        "En attente": ["Waiting", "Wartet", "En espera", "In attesa", "Em espera"],
        "Terminé": ["Done", "Fertig", "Terminado", "Completato", "Concluído"],
        "Annulé": ["Cancelled", "Abgebrochen", "Cancelado", "Annullato", "Cancelado"],
        "Échec : %@": ["Failed: %@", "Fehlgeschlagen: %@", "Error: %@", "Non riuscito: %@", "Falhou: %@"],
        "Dossier": ["Folder", "Ordner", "Carpeta", "Cartella", "Pasta"],
        "Changer de panneau": ["Switch pane", "Bereich wechseln", "Cambiar de panel", "Cambia pannello", "Alternar painel"],
        "Nom du dossier": ["Folder name", "Ordnername", "Nombre de la carpeta", "Nome della cartella", "Nome da pasta"],
        "Nouveau nom": ["New name", "Neuer Name", "Nuevo nombre", "Nuovo nome", "Novo nome"],
        "Supprimer %d élément(s) ?": ["Delete %d item(s)?", "%d Element(e) löschen?", "¿Eliminar %d elemento(s)?", "Eliminare %d elemento/i?", "Excluir %d item(ns)?"],
        "Cette action est irréversible.": ["This action cannot be undone.", "Diese Aktion kann nicht rückgängig gemacht werden.", "Esta acción no se puede deshacer.", "Questa azione non può essere annullata.", "Esta ação não pode ser desfeita."],
        "Créer": ["Create", "Erstellen", "Crear", "Crea", "Criar"],
        "Fichiers": ["Files", "Dateien", "Archivos", "File", "Arquivos"],
        "Global (Réglages)": ["Global (Settings)", "Global (Einstellungen)", "Global (Ajustes)", "Globale (Impostazioni)", "Global (Ajustes)"],
        "Thème de console": ["Console theme", "Konsolen-Design", "Tema de consola", "Tema della console", "Tema do console"],
        "Console (SSH et fichiers)": ["Console (SSH and files)", "Konsole (SSH und Dateien)", "Consola (SSH y archivos)", "Console (SSH e file)", "Console (SSH e arquivos)"],
        "Modèle de couleurs": ["Color scheme", "Farbschema", "Esquema de colores", "Schema di colori", "Esquema de cores"],
        "Texte": ["Text", "Text", "Texto", "Testo", "Texto"],
        "Fond": ["Background", "Hintergrund", "Fondo", "Sfondo", "Fundo"],
        "Curseur": ["Cursor", "Cursor", "Cursor", "Cursore", "Cursor"],
        "Sélection": ["Selection", "Auswahl", "Selección", "Selezione", "Seleção"],
        "Chaque connexion ou onglet peut choisir son propre modèle.": ["Each connection or tab can use its own scheme.", "Jede Verbindung oder jeder Tab kann ein eigenes Schema wählen.", "Cada conexión o pestaña puede elegir su propio esquema.", "Ogni connessione o scheda può scegliere il proprio schema.", "Cada conexão ou aba pode escolher seu próprio esquema."],
        "Gestionnaire de fichiers (SFTP)": ["File manager (SFTP)", "Dateimanager (SFTP)", "Gestor de archivos (SFTP)", "Gestore di file (SFTP)", "Gerenciador de arquivos (SFTP)"],
        "Ouvrir un terminal sftp": ["Open an sftp terminal", "sftp-Terminal öffnen", "Abrir un terminal sftp", "Apri un terminale sftp", "Abrir um terminal sftp"],
    ]
}

/// Traduit une chaîne de l'interface (clé = texte français).
func tr(_ key: String) -> String {
    let lang = L10n.current
    guard lang != "fr",
          let row = L10n.table[key],
          let i = L10n.order.firstIndex(of: lang), i < row.count else { return key }
    return row[i]
}
