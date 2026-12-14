#!/bin/bash
# Makes the Windows tables and signatures of both editions again (docs/windows.md, "Finding things in rekordbox.exe"):
# run it after a change to tools/win/verify/ (a new verified entry), to a .add file, or to an Addr, Offset or hook of a mod.
#   tools/win/regen.sh [--check]      --check: make them in a scratch folder and say what differs from the ones in place
# Steps, per edition (public -> tools/win/{tables,sigs}, full -> private/tools/win/{tables,sigs}):
#   1. tools/win/match/offsets_src.py: the mods' Offset recipes -> <work>/offsets.json (maketable's vt: lines come from it)
#   2. tools/win/maketable.py: the verified build's table (7.2.19) from tools/win/verify/*.out.json
#   3. build/makesigs: its signatures
#   4. per newer build that has a .add file: build/retable (what the scanner finds from the signatures) + its
#      hand-checked lines (tools/win/addtable.py; the public edition's without the .add file's private blocks)
# addtable.py stops when a hand-checked line disagrees with what the scanner finds, and says which lines the scanner
# finds itself now (those can go from the .add file).
# The work dir (RBWIN, default ~/rbwin) holds the matching data and the rekordbox.exe files: x/rekordbox.exe (7.2.19),
# and one per newer build, found by its build id (TimeDateStamp-SizeOfImage) up to three folders deep.
# Needs capstone (brew) for makesigs and pefile (pip) for maketable.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd -P)
root=$(cd "$here/../.." && pwd -P)
work=${RBWIN:-$HOME/rbwin}
check=0; [[ ${1:-} == --check ]] && check=1
cd "$root"
verified=6A97B2E4-6573000
[[ -f $work/x/rekordbox.exe ]] || { echo "no $work/x/rekordbox.exe (rekordbox 7.2.19 for Windows, unpacked)"; exit 1; }
[[ -x build/makesigs && build/makesigs -nt tools/win/makesigs.cpp ]] ||
    clang++ -std=c++17 -O2 -I/opt/homebrew/include -L/opt/homebrew/lib -lcapstone -o build/makesigs tools/win/makesigs.cpp
[[ -x build/retable && build/retable -nt tools/dev/retable.cpp && build/retable -nt patcher/retable.h ]] ||
    clang++ -std=c++17 -O2 -o build/retable tools/dev/retable.cpp
# (a verify file in the work dir replaces the repository's of the same name: a stale copy there would undo a correction)
for f in tools/win/verify/*.out.json; do
    w=$work/verify/$(basename "$f")
    [[ ! -f $w ]] || cmp -s "$f" "$w" || { echo "$w differs from $f: make them the same first (the work dir's wins)"; exit 1; }
done
python3 -I tools/win/match/offsets_src.py "$work/offsets.json" >/dev/null
# the other builds' exes, by build id
exe_of() {
    python3 -I - "$work" "$1" <<'E'
import sys, glob, os, struct
work, want = sys.argv[1], sys.argv[2]
for pat in ('*/rekordbox.exe', '*/*/rekordbox.exe', '*/*/*/rekordbox.exe'):
    for p in sorted(glob.glob(os.path.join(work, pat))):
        with open(p, 'rb') as f:
            d = f.read(0x1000)
        pe = struct.unpack_from('<I', d, 0x3c)[0]
        if '%08X-%X' % (struct.unpack_from('<I', d, pe + 8)[0], struct.unpack_from('<I', d, pe + 24 + 56)[0]) == want:
            print(p); sys.exit(0)
E
}
tmp=$(mktemp -d -t rbm-regen)
trap 'rm -rf "$tmp"' EXIT
for ed in public full; do
    [[ $ed == full && ! -d private ]] && continue
    export RBM_EDITION=$ed
    if [[ $ed == public ]]; then dest=tools/win; else dest=private/tools/win; fi
    out=$tmp/$ed; mkdir -p "$out/tables" "$out/sigs"
    tbl=$out/tables/rekordbox-$verified.tbl sig=$out/sigs/rekordbox-$verified.sig
    echo "== $ed edition"
    python3 -I tools/win/maketable.py "$work/x/rekordbox.exe" "$work" > "$tbl"
    build/makesigs "$work/x/rekordbox.exe" "$tbl" "$work" > "$sig" 2> "$out/makesigs.log" || { tail -5 "$out/makesigs.log"; exit 1; }
    tail -1 "$out/makesigs.log"
    for add in tools/win/verify/rekordbox-*.add; do
        id=$(basename "$add" .add); id=${id#rekordbox-}
        exe=$(exe_of "$id")
        [[ -n $exe ]] || { echo "no rekordbox.exe of build $id under $work: its table can't be made"; exit 1; }
        build/retable "$exe" "$sig" > "$out/scan-$id.tbl" 2> "$out/retable-$id.log" || { tail -5 "$out/retable-$id.log"; exit 1; }
        if [[ $ed == public ]]; then python3 -I tools/build/strip_private.py - < "$add" > "$out/$id.add"; else cp "$add" "$out/$id.add"; fi
        python3 -I tools/win/addtable.py "$out/scan-$id.tbl" "$out/$id.add" > "$out/tables/rekordbox-$id.tbl"
    done
    python3 -I tools/win/checkinputs.py "$root" "$out"/tables/*.tbl "$out"/sigs/*.sig
    if (( check )); then
        for f in "$out"/tables/*.tbl "$out"/sigs/*.sig; do
            cur=$dest/$(basename "$(dirname "$f")")/$(basename "$f")
            if [[ ! -f $cur ]]; then echo "  new: $cur"
            elif cmp -s "$f" "$cur"; then echo "  same: $cur"
            else echo "  differs: $cur ($(diff <(grep -v '^#' "$cur" | sort) <(grep -v '^#' "$f" | sort) | grep -c '^[<>]') lines)"; fi
        done
    else
        mkdir -p "$dest/tables" "$dest/sigs"
        cp "$out"/tables/*.tbl "$dest/tables/"
        cp "$out"/sigs/*.sig "$dest/sigs/"
        echo "  written to $dest/{tables,sigs}"
    fi
done
(( check )) || echo "next: tools/win/build.sh, python3 tools/win/emu/run.py, and release.sh --inputs for the next release"
