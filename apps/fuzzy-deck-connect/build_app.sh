#!/bin/bash
# Compile et assemble « Fuzzy Deck Connect.app »
set -e
cd "$(dirname "$0")"

# Variables d'environnement qui perturbent la chaîne d'outils
unset SDKROOT LIBRARY_PATH CPATH

if ! xcrun --find xctest >/dev/null 2>&1; then
  cat <<MSG
Chaîne d'outils Swift incomplète : « xcrun » ne trouve pas xctest.
Solution (au choix) :
  A) Installer Xcode depuis l'App Store, puis :
       sudo xcode-select -s /Applications/Xcode.app/Contents/Developer
       sudo xcodebuild -license accept
  B) Réinstaller les Command Line Tools :
       sudo rm -rf /Library/Developer/CommandLineTools
       xcode-select --install
Puis relancez ./build_app.sh
MSG
  exit 1
fi

swift build -c release
BIN="$(swift build -c release --show-bin-path)/ConnectDeck"

APP="Fuzzy Deck Connect.app"
rm -rf "$APP"
mkdir -p "$APP/Contents/MacOS"
cp "$BIN" "$APP/Contents/MacOS/"

# Icône de l'application : générée avec sips/iconutil, sinon Resources/AppIcon.icns fourni
mkdir -p "$APP/Contents/Resources"
ICONSET="$(mktemp -d)/AppIcon.iconset"
mkdir -p "$ICONSET"
for s in 16 32 128 256 512; do
  # petites tailles : le dessin sans texte
  SRC=Resources/AppIcon.png; [ $s -le 32 ] && SRC=Resources/AppIconSmall.png
  sips -z $s $s $SRC --out "$ICONSET/icon_${s}x${s}.png" >/dev/null
  sips -z $((s*2)) $((s*2)) $SRC --out "$ICONSET/icon_${s}x${s}@2x.png" >/dev/null
done
if ! iconutil -c icns "$ICONSET" -o "$APP/Contents/Resources/AppIcon.icns" 2>/dev/null; then
  cp Resources/AppIcon.icns "$APP/Contents/Resources/AppIcon.icns"
fi
cat > "$APP/Contents/Info.plist" <<PLIST
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
  <key>CFBundleExecutable</key><string>ConnectDeck</string>
  <key>CFBundleIdentifier</key><string>com.fuzzyturtle.connectdeck</string>
  <key>CFBundleIconFile</key><string>AppIcon</string>
  <key>CFBundleName</key><string>Fuzzy Deck Connect</string>
  <key>CFBundleDisplayName</key><string>Fuzzy Deck Connect</string>
  <key>NSHumanReadableCopyright</key><string>© 2026 Fuzzy Turtle Software</string>
  <key>CFBundlePackageType</key><string>APPL</string>
  <key>CFBundleVersion</key><string>8</string>
  <key>CFBundleShortVersionString</key><string>1.7.1</string>
  <key>LSMinimumSystemVersion</key><string>14.0</string>
  <key>NSHighResolutionCapable</key><true/>
  <key>NSPrincipalClass</key><string>NSApplication</string>
  <key>NSAppleEventsUsageDescription</key><string>Fuzzy Deck Connect peut ouvrir Terminal.app pour vos sessions SSH/SFTP.</string>
</dict></plist>
PLIST
codesign --force --sign - "$APP"

# Rafraîchit le cache d'icônes du Finder
touch "$APP"
/System/Library/Frameworks/CoreServices.framework/Frameworks/LaunchServices.framework/Support/lsregister -f "$APP" >/dev/null 2>&1 || true
echo "OK -> open \"$APP\""
