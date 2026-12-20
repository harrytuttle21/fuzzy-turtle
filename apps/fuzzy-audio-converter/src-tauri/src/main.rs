// Empêche l'ouverture d'une console sous Windows en version release.
#![cfg_attr(not(debug_assertions), windows_subsystem = "windows")]

fn main() {
    fuzzy_audio_converter_lib::run()
}
