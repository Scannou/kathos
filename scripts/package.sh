#!/usr/bin/env bash
# Build the macOS installer: dist/Kathos-Plugins-<version><stamp>.pkg. It has
# four format groups (CLAP, VST3, Audio Unit, standalone app), each with one
# box per plugin, and installs the ticked plugins in the ticked formats.
#
#   scripts/package.sh [--skip-build] [--build-dir DIR]
#
# The stamp, "_2026-12-29_20-33", tells a build from a release. KATHOS_STAMP
# sets another, or none when it is empty, as CI does for a release.
#
# Signing and notarization are optional; without them the bundles are
# ad-hoc signed and the package is unsigned (fine for local testing only).
#
#   KATHOS_SIGN_ID          "Developer ID Application: Name (TEAMID)" for the bundles
#   KATHOS_INSTALLER_ID     "Developer ID Installer: Name (TEAMID)" for the .pkg
#   Notarization, either
#   KATHOS_NOTARY_PROFILE   a notarytool keychain profile (xcrun notarytool store-credentials)
#   or an App Store Connect API key:
#   KATHOS_NOTARY_KEY       path to the .p8 file
#   KATHOS_NOTARY_KEY_ID    key ID
#   KATHOS_NOTARY_ISSUER    issuer ID
set -euo pipefail
cd "$(dirname "$0")/.."

BUILD_DIR=build/release
SKIP_BUILD=0
while [[ $# -gt 0 ]]; do
    case "$1" in
        --skip-build) SKIP_BUILD=1 ;;
        --build-dir) BUILD_DIR="$2"; shift ;;
        *) echo "unknown option: $1" >&2; exit 2 ;;
    esac
    shift
done

SIGN_ID=${KATHOS_SIGN_ID:-}
INSTALLER_ID=${KATHOS_INSTALLER_ID:-}
NOTARIZE=0
if [[ -n "${KATHOS_NOTARY_PROFILE:-}" || -n "${KATHOS_NOTARY_KEY:-}" ]]; then NOTARIZE=1; fi
if [[ $NOTARIZE == 1 && ( -z "$SIGN_ID" || -z "$INSTALLER_ID" ) ]]; then
    echo "notarization needs KATHOS_SIGN_ID and KATHOS_INSTALLER_ID" >&2
    exit 2
fi

VERSION=$(sed -n 's/^project(kathos VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt)
DIST=dist
STAGE=$DIST/stage
PKG=$DIST/Kathos-Plugins-$VERSION${KATHOS_STAMP-$(date +_%Y-%m-%d_%H-%M)}.pkg

# What the installer offers. Each plugin x format is its own component
# package (com.scannou.kathos.<plugin>.<format>).
#   plugin: id | name | description | id and name before the rename to Kathos
PLUGIN_ROWS=(
    "analyzer|Kathos Analyzer|Real-time spectrum analyzer|spectrum|P31 Spectrum"
    "vectorscope|Kathos Vectorscope|Vectorscope with tri-band phase correlation|scope|P31 Scope"
    "spectrogram|Kathos Spectrogram|Scrolling spectrogram|spectrogram|P31 Spectrogram"
    "meter|Kathos Meter|Peak, RMS and loudness meter with an analog VU look|meter|P31 Meter"
    "suite|Kathos Suite|Spectrum analyzer, vectorscope, spectrogram, level meter, tuner, note wheel and waveform in one window|suite|P31 Suite"
    "tuner|Kathos Tuner|Chromatic tuner with a pitch history and settled-pitch readout||"
    "compass|Kathos Compass|The twelve notes on a wheel: how loud each is and how far off pitch||"
    "waveform|Kathos Waveform|Scrolling waveform, in one color or colored by frequency||"
)
#   format: id | box title | bundle extension | install location | what for
FORMAT_ROWS=(
    "clap|Format: CLAP|clap|/Library/Audio/Plug-Ins/CLAP|for Bitwig, Reaper and other CLAP hosts"
    "vst3|Format: VST3|vst3|/Library/Audio/Plug-Ins/VST3|for Live, Cubase, Reaper and most other hosts"
    "au|Format: Audio Unit|component|/Library/Audio/Plug-Ins/Components|for Logic, GarageBand, Live and other AU hosts"
    "app|Format: Standalone app|app|/Applications|to analyse what the Mac plays, or an input device, without a DAW"
)
field() { echo "$1" | cut -d'|' -f"$2"; }

step() { printf '\n== %s\n' "$*"; }

if [[ $SKIP_BUILD == 0 ]]; then
    step "Build (Release, universal)"
    cmake --preset release
    cmake --build --preset release
fi

step "Stage bundles"
rm -rf "$DIST"
mkdir -p "$DIST/pkgs" "$DIST/resources"
for prow in "${PLUGIN_ROWS[@]}"; do
    pid=$(field "$prow" 1); pname=$(field "$prow" 2)
    for frow in "${FORMAT_ROWS[@]}"; do
        fid=$(field "$frow" 1); ext=$(field "$frow" 3)
        mkdir -p "$STAGE/$pid/$fid"
        ditto "$BUILD_DIR/plugins/$pname.$ext" "$STAGE/$pid/$fid/$pname.$ext"
    done
done
# Every bundle carries the licenses.
for b in "$STAGE"/*/*/*.{clap,vst3,component,app}; do
    mkdir -p "$b/Contents/Resources"
    cp LICENSE "$b/Contents/Resources/LICENSE.txt"
    cp THIRD_PARTY_NOTICES.txt "$b/Contents/Resources/"
done

step "Sign bundles (${SIGN_ID:-ad-hoc})"
for b in "$STAGE"/*/*/*.{clap,vst3,component,app}; do
    args=(--force --sign "${SIGN_ID:--}")
    if [[ -n "$SIGN_ID" ]]; then args+=(--timestamp --options runtime); fi
    # The standalone apps record from the input device chosen in them.
    if [[ "$b" == *.app ]]; then args+=(--entitlements scripts/standalone.entitlements); fi
    codesign "${args[@]}" "$b"
    codesign --verify --strict "$b"
done

step "Component packages"
# Each component package removes the bundle it replaces from before the
# rename (0.2.3), "P31 <plugin>.<ext>", and forgets that bundle's receipt, so
# hosts do not list both (plugins added since have nothing to replace). Audio Units also make hosts see the new component.
scripts_dir() {  # plugin id, format id, bundle extension, install location, P31 id, P31 name
    local dir="$DIST/scripts/$1.$2" old="$4/$6.$3"
    mkdir -p "$dir"
    {
        echo '#!/bin/sh'
        if [[ -n "$6" ]]; then
            echo "rm -rf \"$old\""
            echo "pkgutil --forget com.scannou.p31.$5.$2 >/dev/null 2>&1 || true"
        fi
        echo 'exit 0'
    } > "$dir/preinstall"
    chmod +x "$dir/preinstall"
    if [[ "$2" == au ]]; then
        {
            echo '#!/bin/sh'
            echo '# Make hosts see new or updated Audio Units without a log out.'
            echo 'killall -9 AudioComponentRegistrar 2>/dev/null || true'
            echo 'exit 0'
        } > "$dir/postinstall"
        chmod +x "$dir/postinstall"
    fi
}

component() {  # plugin id, format id, install location, scripts dir
    local id="$1.$2" root="$STAGE/$1/$2" location=$3 scripts=$4
    local plist="$DIST/pkgs/$id.plist"
    pkgbuild --analyze --root "$root" "$plist" >/dev/null
    # Installed bundles must land where we say, not "relocate" onto a copy
    # the installer finds elsewhere on the disk (e.g. a build folder).
    local count
    count=$(/usr/libexec/PlistBuddy -c 'Print' "$plist" | grep -c 'RootRelativeBundlePath' || true)
    for ((i = 0; i < count; i++)); do
        /usr/libexec/PlistBuddy -c "Delete :$i:BundleIsRelocatable" "$plist" 2>/dev/null || true
        /usr/libexec/PlistBuddy -c "Add :$i:BundleIsRelocatable bool false" "$plist"
    done
    local args=(--root "$root" --component-plist "$plist" --identifier "com.scannou.kathos.$id"
                --version "$VERSION" --install-location "$location")
    args+=(--compression latest --min-os-version 12.0)
    args+=(--scripts "$scripts")
    pkgbuild "${args[@]}" "$DIST/pkgs/$id.pkg" >/dev/null
    echo "$id -> $location"
}
for prow in "${PLUGIN_ROWS[@]}"; do
    pid=$(field "$prow" 1); old_id=$(field "$prow" 4); old_name=$(field "$prow" 5)
    for frow in "${FORMAT_ROWS[@]}"; do
        fid=$(field "$frow" 1); ext=$(field "$frow" 3); location=$(field "$frow" 4)
        scripts_dir "$pid" "$fid" "$ext" "$location" "$old_id" "$old_name"
        component "$pid" "$fid" "$location" "$DIST/scripts/$pid.$fid"
    done
done

step "Installer"
{
    cat LICENSE
    printf '\n\n'
    cat THIRD_PARTY_NOTICES.txt
} > "$DIST/resources/license.txt"
{
    echo "Kathos Plugins $VERSION"
    echo
    echo "Kathos Analyzer: real-time spectrum analyzer."
    echo "Kathos Vectorscope: vectorscope with tri-band phase correlation."
    echo "Kathos Spectrogram: scrolling spectrogram."
    echo "Kathos Meter: peak, RMS and loudness meter with an analog VU look."
    echo "Kathos Tuner: chromatic tuner with a pitch history and settled-pitch readout."
    echo "Kathos Compass: the twelve notes on a wheel, how loud each is and how far off pitch."
    echo "Kathos Waveform: scrolling waveform, in one color or colored by frequency."
    echo "Kathos Suite: all of them in one window, arranged as you like."
    echo
    echo "All pass audio through untouched."
    echo
    echo "The Installation Type step groups the plugins by format: CLAP, VST3,"
    echo "Audio Unit and standalone app. Each group has a box per plugin."
    echo "Everything is ticked to begin with. Untick what you do not want:"
    echo "the ticked plugins are installed in the ticked formats."
} > "$DIST/resources/welcome.txt"

# Choices: four format groups, each with a box per plugin. Installer shows
# nested choices folded away, so the format is the parent and the plugin is
# the child. The component packages hang on hidden choices, one per plugin
# and format, each selected while both its format's and plugin's box are ticked.
xml=$DIST/distribution.xml
{
    echo '<?xml version="1.0" encoding="utf-8"?>'
    echo '<installer-gui-script minSpecVersion="2">'
    echo "    <title>Kathos Plugins $VERSION</title>"
    echo '    <welcome file="welcome.txt" mime-type="text/plain"/>'
    echo '    <license file="license.txt" mime-type="text/plain"/>'
    echo '    <options customize="always" require-scripts="false" hostArchitectures="arm64,x86_64"/>'
    echo '    <domains enable_localSystem="true"/>'
    echo '    <volume-check>'
    echo '        <allowed-os-versions><os-version min="12.0"/></allowed-os-versions>'
    echo '    </volume-check>'
    echo '    <choices-outline>'
    for frow in "${FORMAT_ROWS[@]}"; do
        fid=$(field "$frow" 1)
        echo "        <line choice=\"format.$fid\">"
        for prow in "${PLUGIN_ROWS[@]}"; do
            pid=$(field "$prow" 1)
            echo "            <line choice=\"format.$fid.$pid\"/>"
        done
        echo '        </line>'
    done
    for prow in "${PLUGIN_ROWS[@]}"; do
        for frow in "${FORMAT_ROWS[@]}"; do
            echo "        <line choice=\"$(field "$prow" 1).$(field "$frow" 1)\"/>"
        done
    done
    echo '    </choices-outline>'
    for frow in "${FORMAT_ROWS[@]}"; do
        fid=$(field "$frow" 1); ftitle=$(field "$frow" 2)
        location=$(field "$frow" 4); purpose=$(field "$frow" 5)
        echo "    <choice id=\"format.$fid\" title=\"$ftitle\" description=\"Installs the plugins ticked below into $location, $purpose.\"/>"
        for prow in "${PLUGIN_ROWS[@]}"; do
            pid=$(field "$prow" 1); pname=$(field "$prow" 2); pdesc=$(field "$prow" 3)
            echo "    <choice id=\"format.$fid.$pid\" title=\"$pname\" description=\"$pdesc. Installs into $location.\"/>"
        done
    done
    for prow in "${PLUGIN_ROWS[@]}"; do
        pid=$(field "$prow" 1)
        for frow in "${FORMAT_ROWS[@]}"; do
            fid=$(field "$frow" 1)
            echo "    <choice id=\"$pid.$fid\" visible=\"false\" selected=\"choices['format.$fid'].selected &amp;&amp; choices['format.$fid.$pid'].selected\">"
            echo "        <pkg-ref id=\"com.scannou.kathos.$pid.$fid\"/>"
            echo '    </choice>'
        done
    done
    for prow in "${PLUGIN_ROWS[@]}"; do
        pid=$(field "$prow" 1)
        for frow in "${FORMAT_ROWS[@]}"; do
            fid=$(field "$frow" 1)
            echo "    <pkg-ref id=\"com.scannou.kathos.$pid.$fid\" version=\"$VERSION\">$pid.$fid.pkg</pkg-ref>"
        done
    done
    echo '</installer-gui-script>'
} > "$xml"

args=(--distribution "$xml" --resources "$DIST/resources" --package-path "$DIST/pkgs")
if [[ -n "$INSTALLER_ID" ]]; then args+=(--sign "$INSTALLER_ID" --timestamp); fi
productbuild "${args[@]}" "$PKG"

if [[ $NOTARIZE == 1 ]]; then
    step "Notarize"
    if [[ -n "${KATHOS_NOTARY_PROFILE:-}" ]]; then
        auth=(--keychain-profile "$KATHOS_NOTARY_PROFILE")
    else
        auth=(--key "$KATHOS_NOTARY_KEY" --key-id "$KATHOS_NOTARY_KEY_ID" --issuer "$KATHOS_NOTARY_ISSUER")
    fi
    xcrun notarytool submit "$PKG" "${auth[@]}" --wait
    xcrun stapler staple "$PKG"
    spctl --assess --type install -v "$PKG"
fi

step "Done"
ls -lh "$PKG"
if [[ -z "$INSTALLER_ID" ]]; then echo "unsigned package: for local testing only"; fi
