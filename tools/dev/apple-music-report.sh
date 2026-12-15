#!/bin/bash
# Read-only macOS Apple Music compatibility report.
# Usage: bash tools/dev/apple-music-report.sh [stock.app] [platendoos.app]
# Prints no account data, tokens, track titles, or raw log lines.
set -u
if [[ "$(uname -s)" != Darwin ]]; then
    printf '%s\n' 'This diagnostic requires macOS.' >&2
    exit 2
fi
if [[ $# -gt 2 ]]; then
    printf '%s\n' 'Usage: apple-music-report.sh [stock.app] [platendoos.app]' >&2
    exit 2
fi
stock=${1:-/Applications/rekordbox 7/rekordbox.app}
modded=${2:-$HOME/Applications/platendoos.app}
logfile="$HOME/Library/Logs/rekordbox-mods.log"

report_app() {
    local label="$1" app="$2" info signature version build
    printf '\n[%s]\n' "$label"
    if [[ ! -d "$app" ]]; then
        printf '%s\n' 'App not found; supply its path as an argument.'
        return
    fi
    info="$app/Contents/Info.plist"
    version=$(/usr/libexec/PlistBuddy -c 'Print :CFBundleShortVersionString' "$info" 2>/dev/null) || version=unknown
    build=$(/usr/libexec/PlistBuddy -c 'Print :CFBundleVersion' "$info" 2>/dev/null) || build=unknown
    printf 'Version: %s\nBuild: %s\n' "$version" "$build"
    if signature=$(/usr/bin/codesign -dv --verbose=4 "$app" 2>&1); then
        printf '%s\n' "$signature" | /usr/bin/grep -E '^(Identifier|Format|Signature|TeamIdentifier|Authority)=' || true
    else
        printf '%s\n' 'Signature metadata unavailable.'
    fi
    if /usr/bin/codesign --verify --strict "$app" >/dev/null 2>&1; then
        printf '%s\n' 'Strict signature verification: PASS'
    else
        printf '%s\n' 'Strict signature verification: FAIL'
    fi
    if [[ -f "$app/Contents/MacOS/librbmods.dylib" ]]; then
        printf '%s\n' 'Platendoos library present: yes'
    else
        printf '%s\n' 'Platendoos library present: no'
    fi
}

printf '%s\n' 'Apple Music compatibility report (read-only)'
printf 'macOS: %s\nArchitecture: %s\n' "$(sw_vers -productVersion)" "$(uname -m)"
report_app 'Original rekordbox' "$stock"
report_app 'Platendoos' "$modded"
printf '\n[Platendoos log]\n'
if [[ -r "$logfile" ]]; then
    count=$(/usr/bin/grep -ic 'widevine: not started' "$logfile" || true)
    printf 'Widevine disabled marker count (whole log): %s\n' "${count:-unknown}"
    printf '%s\n' 'A historical marker is not proof of the currently running build.'
else
    printf '%s\n' 'Mods log absent or unreadable.'
fi
printf '\n%s\n' 'Signature verification alone does not establish DRM authorization.'
printf '%s\n' 'No settings, binaries, signatures or music databases were changed.'
printf '%s\n' 'Review this report before sharing.'
