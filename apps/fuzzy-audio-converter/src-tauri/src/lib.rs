use std::path::Path;

/// Renvoie un chemin libre : si `path` existe déjà, ajoute « (1) », « (2) »…
/// avant l'extension. Ainsi une conversion n'écrase jamais un fichier existant
/// (ni le fichier source).
#[tauri::command]
fn unique_path(path: String) -> String {
    let p = Path::new(&path);
    if !p.exists() {
        return path;
    }
    let parent = p.parent().map(|d| d.to_path_buf()).unwrap_or_default();
    let stem = p
        .file_stem()
        .map(|s| s.to_string_lossy().to_string())
        .unwrap_or_default();
    let ext = p.extension().map(|s| s.to_string_lossy().to_string());
    let mut i = 1;
    loop {
        let name = match &ext {
            Some(e) => format!("{stem} ({i}).{e}"),
            None => format!("{stem} ({i})"),
        };
        let candidate = parent.join(name);
        if !candidate.exists() {
            return candidate.to_string_lossy().to_string();
        }
        i += 1;
    }
}

#[cfg_attr(mobile, tauri::mobile_entry_point)]
pub fn run() {
    tauri::Builder::default()
        .plugin(tauri_plugin_shell::init())
        .plugin(tauri_plugin_dialog::init())
        .invoke_handler(tauri::generate_handler![unique_path])
        .run(tauri::generate_context!())
        .expect("erreur au lancement de Fuzzy Audio Converter");
}
