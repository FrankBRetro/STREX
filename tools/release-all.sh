#!/bin/bash
# Copyright (c) 2026 Francis C Bullen. SPDX-License-Identifier: MIT (see LICENSE)
#
# release-all.sh - release zips of STREX and the programs with STREX ports,
# and, with --publish, their releases on GitHub.
#
#   tools/release-all.sh                build everything and make the zips
#   tools/release-all.sh --no-build     zip what build-all.sh built last
#   tools/release-all.sh --publish      ...and publish them on GitHub
#   tools/release-all.sh --publish fview fpaint      only these
#   tools/release-all.sh --publish --draft           as drafts, to look at
#                                                    on GitHub first
#
# The zips go in build/release (RELEASE to change it), one for each program,
# holding its folder as it goes on C: (see build-all.sh):
#
#   strex-0.10.zip  edword-3.4.1.zip  fbench-1.4.0.zip  fview-1.11.0.zip
#   farchive-1.7.0.zip  fpaint-0.3.zip  taskman-1.1.0.zip
#
# and strex-suite-<date>.zip with all seven, for trying the STREX workflow
# (examples/WORKFLOW.REX) in one go; it goes with the STREX release.
#
# Publishing needs GitHub's gh command, signed in (gh auth login). Each
# program becomes a release of its own repository, tagged with its version
# the way that repository already does (EdWord 3.4.1, the others v1.11.0).
# Before anything is published it checks, for each project that is a git
# checkout here, that everything is committed and pushed, and the release is
# made from that commit; for one that isn't, from the newest commit on
# GitHub (main). A version that already has a release is left alone. It lists
# what it will publish and asks first (--yes to skip that). The notes are the
# project's RELEASE-<version>.md if it has one, else GitHub's own list of
# the changes since the last release.

set -euo pipefail

STREX=$(cd "$(dirname "$0")/.." && pwd)
VIBE=${VIBE:-$(dirname "$STREX")}
STAGE=${STAGE:-$STREX/build/stage}
RELEASE=${RELEASE:-$STREX/build/release}
OWNER=${OWNER:-FrankBRetro}
export VIBE STAGE

P_STREX=$STREX
P_EDWORD=${P_EDWORD:-$VIBE/edword}
P_FBENCH=${P_FBENCH:-$VIBE/fbench}
P_FVIEW=${P_FVIEW:-$VIBE/fview}
P_FARCHIVE=${P_FARCHIVE:-$VIBE/farchive-main}
P_FPAINT=${P_FPAINT:-$VIBE/fpaint}
P_TASKMAN=${P_TASKMAN:-$VIBE/TASKMAN}
export P_EDWORD P_FBENCH P_FVIEW P_FARCHIVE P_FPAINT P_TASKMAN

APPS="STREX EDWORD FBENCH FVIEW FARCHIVE FPAINT TASKMAN"

build=1 publish=0 yes=0 draft=0
only=""
for a in "$@"; do
    case $a in
    --no-build) build=0 ;;
    --publish)  publish=1 ;;
    --yes|-y)   yes=1 ;;
    --draft)    draft=1 ;;
    -h|--help)  sed -n '3,33p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
    -*)         echo "release-all.sh: unknown option $a" >&2; exit 2 ;;
    *)          only="$only $(printf '%s' "$a" | tr '[:lower:]' '[:upper:]')" ;;
    esac
done
[ -n "$only" ] && APPS=$only

die() { printf 'release-all.sh: %s\n' "$*" >&2; exit 1; }
lower() { printf '%s' "$1" | tr '[:upper:]' '[:lower:]'; }

# each program's project folder, repository, version and tag
dir_of() { eval "printf '%s' \"\$P_$1\""; }
repo_of() {
    case $1 in
    FARCHIVE) echo "$OWNER/farchive" ;;
    STREX)    echo "$OWNER/STREX" ;;
    *)        echo "$OWNER/$(lower "$1")" ;;
    esac
}
define() {   # define FILE NAME: the string a #define NAME "..." gives
    sed -n "s/^#define $2 *\"\\([^\"]*\\)\".*/\\1/p" "$1" | head -1
}
version_of() {
    local p
    p=$(dir_of "$1")
    case $1 in
    STREX)    define "$p/src/rexx.h" RX_VERSION | sed 's/^V//' ;;
    EDWORD)   define "$p/gemui.h" ED_VERSION ;;
    FBENCH)   echo "$(tr -d ' \r\n' < "$p/VERSION").$(tr -d ' \r\n' < "$p/BUILD")" ;;
    FVIEW)    define "$p/src/fview.h" FV_VERSION ;;
    FARCHIVE) define "$p/src/farchive.c" FA_VERSION ;;
    FPAINT)   define "$p/fpaint.h" FP_VERSION ;;
    TASKMAN)  define "$p/taskman.c" TM_VERSION ;;
    esac
}
tag_of() {   # EdWord's tags have no v
    case $1 in EDWORD) echo "$2" ;; *) echo "v$2" ;; esac
}
title_of() {
    case $1 in
    STREX) echo "STREX $2" ;; EDWORD) echo "EdWord $2" ;; FBENCH) echo "Fbench $2" ;;
    FVIEW) echo "FView $2" ;; FARCHIVE) echo "FArchive $2" ;; FPAINT) echo "FPaint $2" ;;
    TASKMAN) echo "TaskMan $2" ;;
    esac
}

for a in $APPS; do
    case " STREX EDWORD FBENCH FVIEW FARCHIVE FPAINT TASKMAN " in
    *" $a "*) ;; *) die "no program $a (STREX EDWORD FBENCH FVIEW FARCHIVE FPAINT TASKMAN)" ;;
    esac
done

# ---- build and zip -----------------------------------------------------------

if [ $build = 1 ]; then
    "$STREX/tools/build-all.sh" --no-install
else
    "$STREX/tools/build-all.sh" --no-build --no-install
fi

command -v zip >/dev/null || die "zip not found"
mkdir -p "$RELEASE"
printf '\n== Zips in %s\n' "$RELEASE"
for a in $APPS; do
    v=$(version_of "$a")
    [ -n "$v" ] || die "no version found for $a"
    z="$RELEASE/$(lower "$a")-$v.zip"
    rm -f "$z"
    (cd "$STAGE" && zip -q -r -X "$z" "$a")
    printf '   %s\n' "$(basename "$z")"
done
suite="$RELEASE/strex-suite-$(date +%Y%m%d).zip"
rm -f "$suite"
(cd "$STAGE" && zip -q -r -X "$suite" STREX EDWORD FBENCH FVIEW FARCHIVE FPAINT TASKMAN)
printf '   %s (all seven)\n' "$(basename "$suite")"

[ $publish = 1 ] || exit 0

# ---- publish -----------------------------------------------------------------

command -v gh >/dev/null || die "gh (GitHub's command line tool) not found: brew install gh, then gh auth login"
gh auth status >/dev/null 2>&1 || die "gh isn't signed in to GitHub: gh auth login"

printf '\n== Checking\n'
plan=""
problems=0
for a in $APPS; do
    p=$(dir_of "$a") v=$(version_of "$a")
    repo=$(repo_of "$a") tag=$(tag_of "$a" "$v")
    if gh release view "$tag" --repo "$repo" >/dev/null 2>&1; then
        printf '   %-9s %s %s is already released: left alone\n' "$a" "$repo" "$tag"
        continue
    fi
    if git -C "$p" rev-parse --git-dir >/dev/null 2>&1; then
        if [ -n "$(git -C "$p" status --porcelain --untracked-files=no)" ]; then
            printf '   %-9s %s has changes not committed: commit them first\n' "$a" "$p"
            problems=1; continue
        fi
        git -C "$p" fetch -q origin 2>/dev/null || true
        up=$(git -C "$p" rev-parse -q --verify '@{u}' 2>/dev/null || true)
        if [ -z "$up" ]; then
            printf '   %-9s %s has no branch on GitHub to compare with (git push -u)\n' "$a" "$p"
            problems=1; continue
        fi
        if [ -n "$(git -C "$p" rev-list "$up..HEAD" 2>/dev/null)" ]; then
            printf '   %-9s %s has commits not pushed: push them first\n' "$a" "$p"
            problems=1; continue
        fi
        target=$(git -C "$p" rev-parse HEAD)
        where="commit ${target:0:7}"
    else
        target=$(gh api "repos/$repo" --jq .default_branch 2>/dev/null || echo main)
        where="the newest on GitHub's $target (not a git checkout here)"
    fi
    printf '   %-9s %s %s from %s\n' "$a" "$repo" "$tag" "$where"
    plan="$plan$a|$repo|$tag|$target|$v
"
done
[ $problems = 0 ] || die "nothing published: sort out the above first"
[ -n "$plan" ] || { printf '\nNothing to publish.\n'; exit 0; }

if [ $yes = 0 ]; then
    printf '\nPublish these%s on GitHub, with their zips? [y/N] ' "$([ $draft = 1 ] && echo ' as drafts')"
    read -r answer
    case $answer in [Yy]*) ;; *) echo "Nothing published."; exit 0 ;; esac
fi

printf '\n== Publishing\n'
while IFS='|' read -r a repo tag target v; do
    [ -n "$a" ] || continue
    p=$(dir_of "$a")
    files=("$RELEASE/$(lower "$a")-$v.zip")
    [ "$a" = STREX ] && files+=("$suite")
    notes=(--generate-notes)
    [ -f "$p/RELEASE-$v.md" ] && notes=(--notes-file "$p/RELEASE-$v.md")
    flags=()
    [ $draft = 1 ] && flags+=(--draft)
    # versions below 1 are previews
    case $v in 0.*) flags+=(--prerelease) ;; esac
    gh release create "$tag" "${files[@]}" --repo "$repo" --target "$target" \
        --title "$(title_of "$a" "$v")" "${notes[@]}" ${flags[@]+"${flags[@]}"}
done <<< "$plan"
printf '\nDone.\n'
