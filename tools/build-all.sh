#!/bin/bash
# Copyright (c) 2026 Francis C Bullen. SPDX-License-Identifier: MIT (see LICENSE)
#
# build-all.sh - builds STREX and the programs with STREX ports, gathers each
# into a folder of its own (build/stage/<PROGRAM>), and installs those
# folders on the Atari drives (folders used as GEMDOS drives by Hatari).
#
#   tools/build-all.sh                    build, then install on every drive
#   tools/build-all.sh ST-MTOS Falcon-MTOS   ...on these drives only
#   tools/build-all.sh --dry-run          say what it would do, change nothing
#   tools/build-all.sh --no-build         install what was built last time
#                                         (a dry run doesn't build either)
#   tools/build-all.sh --no-install       build and stage only
#
# On every drive each program goes in a folder at the top of C:, the places
# WORKFLOW.REX and the desktop configurations already use:
#
#   C:\STREX\     RX.TTP, RX030.TTP, REXXD.PRG, WORKFLOW.REX
#   C:\EDWORD\    EdWord (and EdWord Lite), STREX\ its example scripts
#   C:\FBENCH\    Fbench                    STREX\ ...
#   C:\FVIEW\     FView, FConv (030, 030fpu, 040, cf: faster versions)
#   C:\FARCHIVE\  FArchive                  (the same)
#   C:\FPAINT\    FPaint
#   C:\TASKMAN\   TaskMan, FLoad, FPulse
#
# Copies in the old places (APPS\EDWORD, APPS\FBENCH.PRG, APPS\FVIEW,
# APPS\FARC, APPS\FARCHIVE, FLOAD, TASKMAN\FLOAD, TASKMAN\*.C) are moved out
# of the drive into a backup folder beside the drives, never deleted; their
# settings (*.INF) come along to the new place when it has none. Settings
# and documents in the new places are left alone: only the programs' own
# files are copied over. Folders such as BISECT and mshell are not touched.
#
# A drive is a folder in DRIVES with an AUTO folder. Settings, from the
# environment:
#   VIBE     the folder with the projects    (default: the one above STREX)
#   DRIVES   the drives                       (default: ~/bin/emulator/Atari/Drives)
#   BACKUP   where replaced files go          (default: beside DRIVES, dated)
#   CROSS    the cross compiler's prefix      (default: m68k-atari-mint-)
#   MAKE     make                             (default: make)

set -euo pipefail

STREX=$(cd "$(dirname "$0")/.." && pwd)
VIBE=${VIBE:-$(dirname "$STREX")}
DRIVES=${DRIVES:-$HOME/bin/emulator/Atari/Drives}
STAGE=${STAGE:-$STREX/build/stage}
CROSS=${CROSS:-m68k-atari-mint-}
MAKE=${MAKE:-make}
BACKUP=${BACKUP:-$(dirname "$DRIVES")/Drives-replaced-$(date +%Y%m%d-%H%M%S)}
export CROSS

# the projects' folders in VIBE
P_EDWORD=${P_EDWORD:-$VIBE/edword}
P_FBENCH=${P_FBENCH:-$VIBE/fbench}
P_FVIEW=${P_FVIEW:-$VIBE/fview}
P_FARCHIVE=${P_FARCHIVE:-$VIBE/farchive-main}
P_FPAINT=${P_FPAINT:-$VIBE/fpaint}
P_TASKMAN=${P_TASKMAN:-$VIBE/TASKMAN}

APPS="STREX EDWORD FBENCH FVIEW FARCHIVE FPAINT TASKMAN"

build=1 install=1 dry=0
only=()
for a in "$@"; do
    case $a in
    --no-build)   build=0 ;;
    --no-install) install=0 ;;
    --dry-run|-n) dry=1 ;;
    -h|--help)    sed -n '3,39p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
    -*)           echo "build-all.sh: unknown option $a" >&2; exit 2 ;;
    *)            only+=("$a") ;;
    esac
done

say()  { printf '%s\n' "$*"; }
step() { printf '\n== %s\n' "$*"; }
die()  { printf 'build-all.sh: %s\n' "$*" >&2; exit 1; }
# a command that changes something: shown, and only shown with --dry-run
run()  { if [ $dry = 1 ]; then say "   [dry run] $*"; else "$@"; fi; }

# the entry NAME in folder DIR whatever its case (drives are FAT-style,
# and the Mac's disk doesn't care about case either), or nothing
ci() { find "$1" -mindepth 1 -maxdepth 1 -iname "$2" -print -quit 2>/dev/null; }

# ---- building ------------------------------------------------------------

build_all() {
    command -v "${CROSS}gcc" >/dev/null || die "${CROSS}gcc not found: is the Atari cross compiler on the PATH?"
    step "STREX";    $MAKE -C "$STREX" atari atari030 rexxd
    step "EdWord";   $MAKE -C "$P_EDWORD"                  # every CPU, Lite, DIST
    step "Fbench";   $MAKE -C "$P_FBENCH"
    step "FView";    $MAKE -C "$P_FVIEW" release
    step "FArchive"; $MAKE -C "$P_FARCHIVE" release
    step "FPaint";   $MAKE -C "$P_FPAINT"
    step "TaskMan";  $MAKE -C "$P_TASKMAN"
}

# ---- staging: build/stage/<PROGRAM>, as it goes on the Atari --------------

scripts() {   # scripts FROM-FOLDER TO-FOLDER: the example .REX scripts
    mkdir -p "$2"
    find "$1" -maxdepth 1 -type f \( -iname '*.rex' -o -iname 'strex.txt' \) -exec cp {} "$2/" \;
}

stage_all() {
    step "Staging in $STAGE"
    rm -rf "$STAGE"
    local s=$STAGE

    mkdir -p "$s/STREX"
    cp "$STREX"/build/RX.TTP "$STREX"/build/RX030.TTP "$STREX"/build/REXXD.PRG "$s/STREX/"
    cp "$STREX"/examples/WORKFLOW.REX "$s/STREX/"
    cp "$STREX"/examples/README.md "$s/STREX/WORKFLOW.TXT"
    cp "$STREX"/README.md "$s/STREX/README.TXT"
    cp "$STREX"/LICENSE "$s/STREX/LICENSE.TXT"

    [ -d "$P_EDWORD/DIST/EDWORD" ] || die "EdWord's DIST is missing: build it first"
    mkdir -p "$s/EDWORD"
    cp -R "$P_EDWORD"/DIST/EDWORD/. "$s/EDWORD/"
    scripts "$P_EDWORD/DIST/EXTRA/STREX" "$s/EDWORD/STREX"

    mkdir -p "$s/FBENCH"
    cp "$P_FBENCH"/release/FBENCH.PRG "$P_FBENCH"/README.TXT "$s/FBENCH/"
    cp "$P_FBENCH"/LICENSE "$s/FBENCH/LICENSE.TXT"
    scripts "$P_FBENCH/strex" "$s/FBENCH/STREX"

    mkdir -p "$s/FVIEW"
    cp -R "$P_FVIEW"/release/. "$s/FVIEW/"
    cp "$P_FVIEW"/LICENSE "$s/FVIEW/LICENSE.TXT"
    cp "$P_FVIEW"/README.md "$s/FVIEW/README.TXT"
    scripts "$P_FVIEW/strex" "$s/FVIEW/STREX"

    mkdir -p "$s/FARCHIVE"
    cp -R "$P_FARCHIVE"/release/. "$s/FARCHIVE/"
    cp "$P_FARCHIVE"/LICENSE "$s/FARCHIVE/LICENSE.TXT"
    cp "$P_FARCHIVE"/README.md "$s/FARCHIVE/README.TXT"
    scripts "$P_FARCHIVE/strex" "$s/FARCHIVE/STREX"

    mkdir -p "$s/FPAINT"
    cp "$P_FPAINT"/FPAINT.PRG "$P_FPAINT"/README.TXT "$s/FPAINT/"
    cp "$P_FPAINT"/LICENSE "$s/FPAINT/LICENSE.TXT"
    scripts "$P_FPAINT/STREX" "$s/FPAINT/STREX"

    mkdir -p "$s/TASKMAN"
    cp "$P_TASKMAN"/taskman.app "$P_TASKMAN"/FLOAD/fload.app "$P_TASKMAN"/FPULSE/fpulse.app "$s/TASKMAN/"
    cp "$P_TASKMAN"/README.md "$s/TASKMAN/README.TXT"
    cp "$P_TASKMAN"/LICENSE "$s/TASKMAN/LICENSE.TXT"
    # built with libcmini: its licence goes along
    [ -f "$P_TASKMAN/bin/LICENSE.libcmini" ] && cp "$P_TASKMAN/bin/LICENSE.libcmini" "$s/TASKMAN/LIBCMINI.TXT"
    [ -f "$P_TASKMAN/bin/THIRD-PARTY.txt" ] && cp "$P_TASKMAN/bin/THIRD-PARTY.txt" "$s/TASKMAN/THIRDPTY.TXT"
    scripts "$P_TASKMAN/strex" "$s/TASKMAN/STREX"

    # no Mac Finder files in what goes to the Atari
    find "$s" -name .DS_Store -delete
    for a in $APPS; do say "   $a: $(find "$s/$a" -type f | wc -l | tr -d ' ') files"; done
}

# ---- installing on the drives ----------------------------------------------

# the old places of each program, from the drive's top (any case)
old_places() {
    case $1 in
    EDWORD)   echo "APPS/EDWORD" ;;
    FBENCH)   echo "APPS/FBENCH.PRG APPS/FBENCH.INF" ;;
    FVIEW)    echo "APPS/FVIEW" ;;
    FARCHIVE) echo "APPS/FARC APPS/FARCHIVE" ;;
    TASKMAN)  echo "FLOAD TASKMAN/FLOAD TASKMAN/FPULSE" ;;
    esac
}

# move DRIVE-ROOT/REL out to the backup (keeping its path)
retire() {
    local root=$1 rel=$2 name=$3
    local to="$BACKUP/$name/$(dirname "$rel")"
    say "   moving $rel out (to the backup)"
    run mkdir -p "$to"
    run mv "$root/$rel" "$to/"
}

# path REL (a/b/c) inside ROOT with each part's real case, or nothing
ci_path() {
    local p=$1 part
    local IFS=/
    for part in $2; do
        p=$(ci "$p" "$part")
        [ -n "$p" ] || return 0
    done
    printf '%s\n' "$p"
}

install_drive() {
    local d=$1 name
    name=$(basename "$d")
    step "Drive $name"
    for a in $APPS; do
        # the program's folder, renamed to upper case if it was in another
        local dest cur
        cur=$(ci "$d" "$a")
        dest="$d/$a"
        if [ -n "$cur" ] && [ "$(basename "$cur")" != "$a" ]; then
            say "   renaming $(basename "$cur") to $a"
            run mv "$cur" "$d/$a.renaming"
            run mv "$d/$a.renaming" "$dest"
        fi
        run mkdir -p "$dest"

        # copies in old places: their settings come along, then they go
        for rel in $(old_places "$a"); do
            local old
            old=$(ci_path "$d" "$rel")
            [ -n "$old" ] || continue
            [ "$old" = "$dest" ] && continue
            if [ -d "$old" ]; then
                ( cd "$old" && find . -type f -iname '*.inf' ) | while read -r inf; do
                    inf=${inf#./}
                    if [ -z "$(ci_path "$dest" "$inf")" ]; then
                        say "   keeping the settings $rel/$inf"
                        run mkdir -p "$dest/$(dirname "$inf")"
                        run cp "$old/$inf" "$dest/$inf"
                    fi
                done
            elif [[ $(basename "$old") == [Ff][Bb][Ee][Nn][Cc][Hh].[Ii][Nn][Ff] ]]; then
                if [ -z "$(ci "$dest" FBENCH.INF)" ]; then
                    say "   keeping the settings $rel"
                    run cp "$old" "$dest/FBENCH.INF"
                fi
            fi
            retire "$d" "${old#"$d"/}" "$name"
        done
        # TaskMan's sources were copied in with it on some drives
        if [ "$a" = TASKMAN ]; then
            for c in "$dest"/*.c "$dest"/*.C; do
                [ -f "$c" ] && retire "$d" "${c#"$d"/}" "$name"
            done
        fi

        # the program itself: an old file of the same name in another case
        # is moved out first, so that the new one's name is the one kept
        ( cd "$STAGE/$a" && find . -type f ) | while read -r f; do
            f=${f#./}
            local have
            have=$(ci_path "$dest" "$f")
            if [ -n "$have" ] && [ "${have#"$dest"/}" != "$f" ]; then
                run rm -f "$have"
            fi
        done
        say "   $a -> C:\\$a"
        run cp -R "$STAGE/$a/." "$dest/"
    done
}

drives() {
    if [ ${#only[@]} -gt 0 ]; then
        for n in "${only[@]}"; do
            [ -d "$DRIVES/$n" ] || die "no drive $n in $DRIVES"
            printf '%s\n' "$DRIVES/$n"
        done
    else
        for d in "$DRIVES"/*/; do
            d=${d%/}
            [ -n "$(ci "$d" AUTO)" ] && printf '%s\n' "$d"
        done
    fi
    return 0
}

# ---- main --------------------------------------------------------------------

if [ $build = 1 ]; then
    if [ $dry = 1 ]; then step "Build"; say "   [dry run] make in STREX, edword, fbench, fview, farchive-main, fpaint, TASKMAN"
    else build_all; fi
fi
# staging only writes in STREX/build, so a dry run does it too (from what
# was built last), to show exactly what would be installed
stage_all

if [ $install = 1 ]; then
    [ -d "$DRIVES" ] || die "no drives folder $DRIVES"
    list=$(drives)
    [ -n "$list" ] || die "no drives (folders with an AUTO folder) in $DRIVES"
    while IFS= read -r d; do install_drive "$d"; done <<< "$list"
    if [ -d "$BACKUP" ]; then
        step "Done. The replaced copies are in $BACKUP (delete it when you're happy)"
    else
        step "Done"
    fi
fi
