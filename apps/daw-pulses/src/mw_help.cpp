// Fuzzy John DAW Pulses — fenetre principale : Help > How To... (RC4b2) : reponses aux questions courantes.
// Licence : GPLv3.
#include "main_window_local.h"

#include <QTextBrowser>

QString MainWindow::howToText() const
{
#ifdef Q_OS_MACOS
    const QString mod = "Cmd", viewKeys = "Ctrl + Option + 1, 2, 3";
#else
    const QString mod = "Ctrl", viewKeys = "Meta + Alt + 1, 2, 3";
#endif
    return QString (
        "<h3>Play a drum kit with a MIDI keyboard</h3>"
        "<ol><li><b>Settings &gt; MIDI</b>: check your keyboard in <b>Inputs</b>.</li>"
        "<li>Set <b>Notes received</b> to <b>Play the pads (like the Maschine)</b>.</li>"
        "<li>Set <b>First pad</b> to <b>36</b> (C2).</li>"
        "<li>Under the pads, keep <b>Pad mode</b> on.</li></ol>"
        "<p>The notes C2 to D#3 (36 to 51) now play the pads 1 to 16 of the selected group.</p>"

        "<h3>Play a drum kit with the computer keyboard</h3>"
        "<ol><li>In the <b>Keyboard</b> tab, turn <b>PC KEYS</b> on and choose <b>Pads</b> next to it "
        "(also in Settings &gt; Keys).</li>"
        "<li>Under the pads, keep <b>Pad mode</b> on.</li></ol>"
        "<table cellspacing=6><tr><td></td><td><b>AZERTY</b></td><td><b>QWERTY</b></td></tr>"
        "<tr><td>Pads 13 to 16</td><td>1 2 3 4</td><td>1 2 3 4</td></tr>"
        "<tr><td>Pads 9 to 12</td><td>A Z E R</td><td>Q W E R</td></tr>"
        "<tr><td>Pads 5 to 8</td><td>Q S D F</td><td>A S D F</td></tr>"
        "<tr><td>Pads 1 to 4</td><td>W X C V</td><td>Z X C V</td></tr></table>"
        "<p>With <b>Pads</b>, these keys no longer change the octave or the velocity: use the boxes of the Keyboard tab. "
        "Choose <b>Notes</b> to play the selected sound like a piano, or to type notes in the Tracker.</p>"

        "<h3>Chords on the pads, notes on the keyboard (or the opposite)</h3>"
        "<ul><li><b>Settings &gt; General &gt; Computer keys chords: Separate</b>. The computer keys, the screen keyboard and a MIDI keyboard "
        "then have their own chords, for each group; KEYBOARD and CHORDS on the Maschine only change the pads.</li>"
        "<li>The <b>Chords</b> menu of the Keyboard tab sets the computer keys; its last line, <b>Pads and Maschine</b>, sets the pads. "
        "Root and Scale stay the same for both.</li></ul>"

        "<h3>Use a plugin again after a crash</h3>"
        "<p><b>⚠ Window crashed</b>: in <b>Settings &gt; Plugins &gt; Manager</b>, check the plugin again. "
        "When you open its window, choose <b>Open and forget the warning</b>.</p>"
        "<p><b>⚠ Crashed while loading</b>: the audio engine crashed while it opened this plugin, or just after. "
        "It is only a warning: the plugin still loads. If the same sound crashes twice, it is <b>set aside</b>: "
        "its pad stays in the project, silent, with its settings, and the other plugins play. Open the project again to try it. "
        "To remove the warning, choose the plugin in <b>Settings &gt; Plugins &gt; Manager</b> and press <b>Clear Warning</b>.</p>"
        "<p><b>The engine restarted without the plugins</b> (two crashes in a minute, plugin unknown): "
        "replace the plugin that causes the problem, then open the project again.</p>"
        "<p><b>⛔ Crashed during scan</b>: Rescan skips this plugin. To test it again, choose it in "
        "<b>Settings &gt; Plugins &gt; Manager</b>, then press <b>Try Again</b>. If it crashes again, it stays off.</p>"

        "<h3>See the plugins of a project</h3>"
        "<p><b>View &gt; Project Plugins...</b>: every instrument and effect plugin of the open project, where it is used, and its status "
        "(not on this computer, did not open, bypassed, last test). Open a line to see each place; double-click a place to go there. "
        "<b>Copy List</b> copies it as text, for example to prepare another computer.</p>"

        "<h3>Plugins that follow the tempo (Sync)</h3>"
        "<ul><li>Every plugin receives the tempo, Play / Stop, the position and the time signature, so its arpeggios, delays and LFOs set to sync follow the music.</li>"
        "<li>With <b>PLAY SONG</b> the position is the one in the song; without it, it counts from Play. The signature is the one of the pattern "
        "of the group (4/4 for the Master and Multi Audio).</li>"
        "<li><b>Sync</b> is on for every plugin. Turn it off if a plugin starts its own sequence with Play: button <b>Sync</b> next to <b>Plugin</b> "
        "(Sound view), right-click on the pad or on the effect in the Mixer &gt; <b>Sync to Tempo and Play</b>, or on the Maschine the <b>PARAMS</b> page, "
        "button 4 <b>SYNC</b>. The choice is saved with the project.</li></ul>"

        "<h3>Check a plugin before a gig</h3>"
        "<ul><li><b>Settings &gt; Plugins &gt; Manager</b>: choose a plugin and press <b>Test Plugin</b>, or press <b>Test Project Plugins</b> to test "
        "every plugin of the open project with its saved settings (about 1 minute each).</li>"
        "<li>The test runs in a separate program, without sound: it opens the plugin, plays it, changes the sample rate, closes it, several times. "
        "If the plugin crashes there, the project and the audio engine go on.</li>"
        "<li>The result stays in the <b>Status</b> column with its date: <b>✓ Test OK</b> and how long the plugin takes to open, or <b>⚠</b> and the moment of the problem. "
        "<b>OK when open for 5 s or more</b>: the plugin crashes if it is closed too soon after opening; the audio engine waits 20 s, so it is safe there. "
        "It is only information: the plugin is not turned off. <b>Test OK</b> means that nothing crashed during the test, not that it never will.</li>"
        "<li><b>Play</b> stops the test. Test again after an update of the plugin or of macOS.</li></ul>"

        "<p><b>Test Separate Processes</b> (same page): a measurement for a future version where each plugin runs in its own process. "
        "It opens the plugins of the project twice, without sound, and writes a report to copy. Nothing changes in the app.</p>"

        "<h3>Read a song at a glance (Songs tab, Columns)</h3>"
        "<ul><li><b>Columns</b>: one column per block, all the same width, with the names in full. <b>Timeline</b>: the blocks at their real length. Both show the same song.</li>"
        "<li><b>Drag the right edge</b> of a column to widen it (only on the screen: its length does not change; kept in the project). <b>Double-click</b> the edge: normal width. <b>Zoom H</b>: all the columns.</li>"
        "<li><b>Click the length</b> (\u00D74 \u00B7 8 bars) to change it. Click a cell to choose its pattern.</li>"
        "<li>Groups without a pattern in the song are hidden, except the chosen one: <b>+ 1 empty group</b>, under the names, shows them.</li>"
        "<li><b>Now / Next</b>: the band with the block that plays, the next one and the time. Stopped, it shows where PLAY will start.</li></ul>"
        "<h3>Write the chords and a reminder for the gig</h3>"
        "<p>Open the <b>Notes</b> tab. <b>Project</b>: the chords of each part, the important point (shown big) and free notes. "
        "<b>Scene</b> and <b>Pattern</b>: a reminder for the scene that plays, or the chosen pattern; it is copied with them.</p>"
        "<p>On the Maschine, press <b>NOTES</b>: chords on the left screen (4D wheel: the part you play), and on the right the "
        "reminder of the scene, else of the pattern, else of the project. <b>Settings &gt; General &gt; Show notes on</b> "
        "chooses the Maschine, the app, or both.</p>"

        "<h3>A plugin of the project does not open</h3>"
        "<p>The message gives the reason: not installed, Intel only, VST2, disk not connected... Its last saved settings stay in the "
        "project, also with <b>Save As</b>. Install the plugin or plug in the disk, then open the project again.</p>"
        "<p>If the same plugin is in another folder, it opens by itself. If only another format is installed (AU instead of VST3), "
        "DAW Pulses asks first: the settings cannot pass from one format to the other.</p>"

        "<h3>Change a volume, the tempo or the swing with the wheel or the touchpad</h3>"
        "<p>Hold <b>%1</b> and scroll over the volume, the BPM or the Swing box. Without %1, scrolling never changes them.</p>"

        "<h3>Open a project from the Maschine</h3>"
        "<ul><li>Press <b>FILE</b>: the left screen lists the recent projects, the Projects folder, the external disks "
        "and your own folders.</li>"
        "<li>Turn the <b>4D wheel</b> (or encoder 1) to choose. Push it <b>right</b> to open a folder, <b>left</b> to go back up.</li>"
        "<li><b>LOAD</b> (button 6), or a <b>click</b> on the 4D wheel, opens the project: the music stops. If the open project is not saved, "
        "the Maschine asks first.</li>"
        "<li><b>Shift + FILE</b> saves the project, from any mode.</li></ul>"
        "<h3>Load a sample or an instrument from the Maschine</h3>"
        "<ul><li>Choose the sound with its pad, then press <b>BROWSER</b>: the right screen lists the Samples Folder, "
        "your favorite folders, the project samples, the external disks, the kits and Music.</li>"
        "<li>Turn the <b>4D wheel</b> (or encoder 5) to choose. Push it <b>right</b> to open a folder; a <b>click</b> opens a folder, "
        "or loads a file like LOAD (Shift + click: drum kit). Push it "
        "<b>left</b> or press <b>&lt;</b> to go back up, <b>Shift + &lt;</b> for the list of roots.</li>"
        "<li><b>PREHEAR</b> (button 5): the chosen file is tried on the sound and played once. Encoder 6: its volume.</li>"
        "<li><b>LOAD</b> (button 6) keeps the file (Undo works). On an instrument (.sfz, .sf2...): one sound played "
        "with the keyboard; <b>Shift + LOAD</b>: a drum kit on the 16 pads.</li>"
        "<li><b>CANCEL</b> (button 7) puts back the sounds you tried. <b>PIN</b> (button 8) adds the open folder to the favorites.</li></ul>"
        "<h3>Choose what plays on a sound from the Maschine (PLUG-IN)</h3>"
        "<ul><li>Press <b>PLUG-IN</b>: the screens show the chosen sound. <b>SELECT + pads</b> chooses several sounds "
        "(the orange frame of the computer).</li>"
        "<li><b>PLUGIN</b> (button 5), <b>KIT</b> (6), <b>SYNTH</b> (8): the first press opens the list, the second press "
        "or a <b>click</b> on the 4D wheel loads (Undo works). A kit goes on the 16 pads of the group.</li>"
        "<li><b>EDIT</b> (button 7) shows the knobs of the plugin on the Maschine screens (PARAMS); <b>Shift + EDIT</b> or "
        "Shift + PLUG-IN opens its window on the computer. In a list, button 7 is <b>CANCEL</b>.</li>"
        "<li>Encoders 1-4: Volume, Pan, Pitch, Cutoff. 5: play mode (One-shot, Gate, Loop...), 6: Release, 7: Poly.</li></ul>"
        "<h3>Turn the knobs of a plugin with the encoders (PARAMS)</h3>"
        "<ul><li>Instrument: in <b>PLUG-IN</b>, press <b>EDIT</b> (button 7). Effect: in <b>MIXER &gt; FX</b>, "
        "choose the effect, then <b>EDIT</b> (button 6). <b>Shift + EDIT</b> opens the plugin window on the computer.</li>"
        "<li>The 8 encoders turn the parameters shown above them (<b>Shift</b>: fine). <b>&lt; &gt;</b> or the 4D wheel: pages. "
        "<b>USER</b> pages hold your own choice, <b>AUTO</b> pages all the parameters of the plugin.</li>"
        "<li>To fill a USER page: hold <b>LEARN</b> (button 5) and turn an encoder on an AUTO page; or touch a control in the "
        "plugin window, then hold LEARN and turn the encoder of a USER page where it should go.</li>"
        "<li>Hold <b>CLEAR</b> (button 7) and turn an encoder to remove its link. <b>WINDOW</b> (6): the plugin window. "
        "<b>BACK</b> (8): back. The links are saved with the sound or the effect.</li></ul>"
        "<h3>Drum machine (Drums tab, MACRO on the Maschine)</h3>"
        "<ul><li>The <b>Drums</b> tab shows the pattern of the chosen group as a drum machine: one row per pad "
        "(Kick, Snare, Closed HH...), one column per step. <b>Click</b>: step on / off. <b>Shift + click</b>: accent.</li>"
        "<li><b>Drag</b> over steps, then <b>%1+C</b> / <b>%1+V</b> to copy and paste (click where they go first), "
        "<b>Delete</b> to clear them. Tempo, Shuffle (the swing) and Length are those of the project; Volume is the group volume.</li>"
        "<li><b>M</b> and <b>S</b> at the end of a name: mute, solo this sound; the steps of a silent sound are grey. "
        "<b>Right-click on a name</b>: load a sample or a plugin, <b>Reset Sound Settings</b> (volume, pan, pitch, cutoff, release, polyphony, play mode, loop, "
        "reverse; a sound of a kit takes the settings of its kit), <b>Empty Sound</b> (keeps the notes), <b>Default Sound</b>, <b>Clear Notes</b> (keeps the sound). "
        "You can also drop an audio file on a row.</li>"
        "<li>On the Maschine: hold <b>MUTE</b> or <b>SOLO</b>: the pads are the sounds, a white pad is already muted / solo; press it to change it. "
        "Hold <b>Shift</b>, then use the buttons <b>above the left screen</b> (not the pads) for the chosen sound: "
        "<b>LOAD</b> (2, opens the BROWSER), <b>RESET</b> (3), <b>EMPTY</b> (4). <b>BROWSER</b> loads on the chosen sound too; press it again to come back to DRUMS.</li>"
        "<li><b>Signature</b>: 2/4, 3/4, 4/4, 5/4, 5/8, 6/8, 7/8, 9/8 or 12/8, for each pattern (Maschine: encoder 2). A step is always a 16th note. The metronome follows the chosen group. Songs still count in 4/4 bars.</li>"
        "<li><b>Drums Pattern</b>: 26 ready-made styles. Each one adds 3 patterns to the group: <b>A</b>, <b>B</b> and <b>Fill</b>; "
        "while playing, a pattern starts at the end of the one that plays. The project tempo does not change (a tempo is suggested). "
        "<b>FILL</b> plays once, right now, then the pattern before comes back; <b>Shift + click</b>: it loops. "
        "The style tried just before is removed if you did not change it or use it in a scene. "
        "The buttons A / B / FILL also find your own patterns, by their names: \"Live A\", \"Live B\", \"Live Fill\".</li>"
        "<li><b>All</b> shows up to 4 bars; otherwise one bar, chosen with the bar buttons (with FOLLOW on, the bar that plays).</li>"
        "<li><b>Right-click</b> a step: Copy, Cut, Paste here, Delete, Fill the row (every step, 2 or 4 steps, in the bars shown), "
        "Clear the row, Accent, Note Options. <b>Edit</b> (the lock) closed: the mouse can only choose and copy; the Maschine pads still write.</li>"
        "<li><b>Kits</b>: a kit is a folder of sounds in <b>Music/Fuzzy Kits</b> (another folder: Settings &gt; General &gt; Kits Folder). Files numbered 01 to 16 go on their own pad. <b>Edit Roles</b> opens <b>roles.txt</b> in that folder: one line per pad (<b>13 Shaker</b>). Save it: the names change in the grid and on the Maschine, and the styles write on the pad that has the role (Kick, Snare, Closed HH...). <b>File &gt; Export Drum Kit</b> (or the menu of a group) makes a kit of the chosen group, with the settings of its sounds; pads played by a plugin, a synth or a SoundFont have no sound file and stay out. "
        "When you load another kit, the notes of the group follow their instrument (Clap stays Clap), even if it is on another pad.</li>"
        "<li><b>Order of the Fuzzy kits</b>: 1 Kick, 2 Snare, 3 Closed HH, 4 Open HH, 5 Rim, 6 Clap, 7 Low Tom, 8 Mid Tom, 9 High Tom, 10 Crash, 11 Ride, 12 Tambourine, 13 Cowbell, 14 Perc, 15 Conga Hi, 16 Conga Lo. "
        "With <b>Drums</b> on (Settings &gt; MIDI), a group sends the General MIDI note of each role: the MC-101 and MC-707 play the same instrument. "
        "The other way: Settings &gt; MIDI, received notes, <b>Play the drums</b>.</li>"
        "<li><b>File &gt; Export Drum Pattern</b> saves the rhythm shown (its A, B and Fill) as a <b>.fzdrum</b> file in <b>Music/Fuzzy Drums</b>: it is then in the Drums Pattern list, after the styles, and on the Maschine. "
        "<b>Import Drum Pattern</b> copies a file there and loads it.</li>"
        "<li><b>File &gt; Export Drums as MIDI</b>: General MIDI drum notes, with the accents, the timing and the Shuffle. For an MC-101 / MC-707: put the file in <b>ROLAND/GROOVEBOX/MIDI</b> on its SD card (128 steps at most). "
        "<b>Import MIDI</b>, choice <b>Drums</b>: a new pattern, each note on the pad that has its role.</li>"
        "<li><b>FOLLOW</b> (top bar, or FOLLOW on the Maschine): one setting for all the views (Tracker, Songs, Drums). "
        "It also turns the page of <b>Pattern select</b> and of the scenes to what plays, when it changes. In PATTERN or SCENE mode on the Maschine, "
        "a page you chose yourself stays until you leave the mode.</li>"
        "<li><b>Roles</b> (above the names): show the drum roles, or the sound names for a grid of samples. Kept per group in the project.</li>"
        "<li>On the Maschine, <b>MACRO</b> opens the DRUMS screens. <b>32 STEPS</b>: 8 sounds over 2 bars on the two screens; "
        "<b>encoder 1</b> shows sounds 1-8 or 9-16. Button <b>1</b> switches to <b>16 SOUNDS</b> (one bar) and back. "
        "The <b>pads</b> are the 16 steps of the chosen row in the framed bar (<b>Shift + pad</b>: accent), the <b>4D wheel</b> "
        "chooses the row, <b>&lt; &gt;</b> the bar. MACRO again: back.</li>"
        "<li>Buttons <b>5 A</b>, <b>6 B</b>, <b>7 FILL</b> (while playing: once, right now, then A or B comes back; again: once more; <b>Shift + FILL</b>: loop); <b>8 STYLE</b> opens the list: turn the 4D wheel to choose, click it to load, 8 to close.</li></ul>"
        "<h3>Play and set an arpeggio on the Maschine</h3>"
        "<ul><li><b>Shift + NOTE REPEAT</b>: the ARP page of the chosen sound (button 1: Arp on / off). Button 4: the <b>STEPS</b> page.</li>"
        "<li>On the STEPS page, the <b>pads play</b>, in KEYBOARD or CHORDS mode: you hear the arpeggio while you change it. "
        "If neither is on, KEYBOARD turns on for this page only, then Pad mode comes back. The pads on the screen and the keys of the computer follow the same mode.</li>"
        "<li>Choose a step with the <b>4D wheel</b> or <b>&lt; &gt;</b>, click the wheel: step on / off. "
        "<b>Encoders 1 to 5</b>: velocity, length, transpose, ratchet and chance of this step.</li>"
        "<li>Hold <b>button 1 (STEPS)</b>: the pads are the 16 steps. Press one: it is chosen, and turned on or off. "
        "<b>Shift + pads 13 to 16</b> (ARP and STEPS pages): root - / +, octave - / +.</li>"
        "<li>The right screen shows a <b>keyboard</b>: the notes you play and the notes of the arpeggio (brighter = louder), "
        "with dots on the notes of the scale. It is also there in KEYBOARD and CHORDS; turn an encoder 5 to 8 (Root, Scale, Chords, Choice): "
        "its list opens, then the keyboard comes back after 2 seconds.</li></ul>"
        "<h3>Make a drum kit by hand</h3>"
        "<ul><li>Make a folder in <b>Music/Fuzzy Kits</b>: its name is the name of the kit. Put up to 16 sounds in it (wav, aif, flac, ogg, mp3, m4a).</li>"
        "<li><b>Numbered sounds</b>: start each file name with the number of its pad, <b>01</b> to <b>16</b> (<b>01 Kick.wav</b>, <b>04 Open HH.wav</b>); "
        "a missing number leaves its pad empty. If one file has no number, or a number is used twice, the files fill the pads in alphabetical order.</li>"
        "<li><b>roles.txt</b> (optional, plain text): one line per pad, the number then the name: <b>13 Shaker</b>. A line that starts with # is a comment.</li>"
        "<li><b>kit.json</b> (optional, plain text): the settings of the pads. Write only what you need, the rest does not change. Example: "
        "pad 1 louder and lower, pad 3 (Closed HH) cuts pad 4 (Open HH):</li></ul>"
        "<pre>{\n  \"format\": \"fuzzy-kit\",\n  \"version\": 1,\n  \"sounds\": {\n"
        "    \"1\": { \"volume\": 110, \"pitch\": 62 },\n    \"3\": { \"cuts\": [4] }\n  }\n}</pre>"
        "<ul><li><b>volume</b> 0-127 (100), <b>pan</b> 0-127 (64 = center), <b>pitch</b> 40-88 (64 = original, 1 = a semitone), <b>cutoff</b> 0-127, "
        "<b>release</b> 5-5000 ms, <b>polyphony</b> 1-16, <b>reverse</b> true / false.</li>"
        "<li><b>mode</b>: 0 One-shot, 1 Gate, 2 Loop, 3 Loop SP, 4 Audio, 5 Audio SP. <b>loop</b>: { \"start\": 0.0, \"end\": 1.0 }, the part of the file that plays.</li>"
        "<li><b>cuts</b>: pads that this pad stops; <b>links</b>: pads that play with it. <b>label</b>: name of the sound; <b>color</b>: \"#ff8800\".</li>"
        "<li><b>pads</b> (next to sounds): the 16 file names in the order of the pads, \"\" for an empty pad. It wins over the numbers of the files.</li>"
        "<li>If kit.json has a mistake, the kit loads without it and the bottom line says where. The easy way: <b>File &gt; Export Drum Kit</b>, then change its files.</li>"
        "<li><b>File &gt; Delete Drum Kit</b> moves one of your kits to the trash.</li></ul>"
        "<h3>Default, Live and Mix views</h3>"
        "<p><b>View</b> menu, or <b>%2</b>.</p>").arg (mod, viewKeys);
}

void MainWindow::showHowTo()
{
    auto* d = new QDialog (this);
    d->setObjectName ("howTo");
    d->setAttribute (Qt::WA_DeleteOnClose);
    d->setWindowTitle (tr ("How To"));
    d->resize (680, 620);
    auto* col = new QVBoxLayout (d);
    auto* text = new QTextBrowser;
    text->setHtml (howToText());
    col->addWidget (text, 1);
    auto* buttons = new QDialogButtonBox (QDialogButtonBox::Close);
    connect (buttons, &QDialogButtonBox::rejected, d, &QDialog::reject);
    col->addWidget (buttons);
    d->open();
}
