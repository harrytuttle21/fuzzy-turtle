// RC4b2i (17/12) : bit 71 = le doigt pose sur la molette 4D (avant : pris pour le bouton 8 des ecrans)
#include "harness.h"
#include "fuzzy_control/calibration.h"
#include "fuzzy_control/decoder.h"

namespace fc2 = fuzzy::control;

namespace
{
// Un rapport de la Maschine avec un seul bit de bouton, passe a la fenetre comme le fait MaschineLink
void sendBits (MainWindow& w, fc2::Mk3Decoder& dec, std::initializer_list<int> bits)
{
    std::array<uint8_t, 42> r {};
    r[0] = 0x01;
    for (const int b : bits)
        r[(size_t) (1 + b / 8)] |= (uint8_t) (1 << (b % 8));
    std::vector<fc2::Event> events;
    dec.parse (r, events);
    for (const fc2::Event& e : events)
        if (e.type == fc2::Event::Type::ButtonDown || e.type == fc2::Event::Type::ButtonUp)
            w.onMaschineButton (e.name, e.type == fc2::Event::Type::ButtonDown);
    ft::wait (30);
}
void touch (MainWindow& w, fc2::Mk3Decoder& dec)
{
    sendBits (w, dec, { 71 });
    sendBits (w, dec, {});
}
}

int main (int argc, char** argv)
{
    QApplication app (argc, argv);
    ft::resetSettings();
    ft::FakeEngine fake;
    QTemporaryDir tmp;
    auto w = ft::makeWindow();
    QStringList folders;
    for (const char* name : { "ONE", "TWO" })
    {
        Project p;
        p.name = name;
        p.fromApp (w->sequencer, w->state, folders.isEmpty() ? 101 : 102);
        QString error;
        p.save (tmp.path(), error);
        folders << QFileInfo (p.file).absolutePath();
    }
    w->openProjectFile (folders[0] + "/project.json", true);
    ft::giveInstruments (*w, 0);

    for (const bool calibrated : { false, true })
    {
        ft::section (calibrated ? "2. Avec un fichier de calibration d'avant (bouton 8 = 7 et 71)" : "1. Reglages de l'appli");
        fc2::Mk3Decoder dec (0.5);
        if (calibrated)
        {
            fc2::Calibration c = fc2::Calibration::mk3Defaults();
            c.buttons["screen_8"] = { 7, 71 };
            c.buttons.erase ("nav_touch");
            dec.applyCalibration (c);
        }
        sendBits (*w, dec, {});
        w->bpmBox->setValue (calibrated ? 91 : 90);          // changement pas enregistre
        w->fileDir = tmp.path();
        ft::press (*w, "file");
        for (int k = 0; k < w->fileItems.size(); ++k)
            if (w->fileItems[k].label == "TWO")
                w->fileMove (k - w->fileSel);
        sendBits (*w, dec, { 71 });                           // le doigt se pose...
        sendBits (*w, dec, { 71, 0 });                        // ... et clique
        sendBits (*w, dec, { 71 });
        sendBits (*w, dec, {});
        ft::check (! w->fileAsk.isEmpty(), "projet pas enregistre, clic 4D : question");
        touch (*w, dec);
        ft::check (! w->fileAsk.isEmpty() && w->bpmBox->value() == (calibrated ? 91 : 90), "toucher la molette ne repond pas DON'T SAVE");
        sendBits (*w, dec, { 7 });                            // le vrai bouton 8
        sendBits (*w, dec, {});
        ft::wait (200);
        ft::check (w->bpmBox->value() == 102, "le vrai bouton 8 : DON'T SAVE");
        w->openProjectFile (folders[0] + "/project.json", true);
        if (w->maschineMode != MainWindow::ModeNone)
            w->setMaschineMode (MainWindow::ModeNone, true);

        ft::press (*w, "pattern");
        touch (*w, dec);
        ft::check (w->nameEdit == MainWindow::NameNone, "mode PATTERN : toucher la molette n'ouvre pas NAME");
        sendBits (*w, dec, { 7 });
        sendBits (*w, dec, {});
        ft::check (w->nameEdit == MainWindow::NamePattern, "le vrai bouton 8 : NAME");
        ft::press (*w, "pattern");
        ft::press (*w, "file");
        ft::press (*w, "file");
    }
    return ft::finish ("rc4b2i_test");
}
