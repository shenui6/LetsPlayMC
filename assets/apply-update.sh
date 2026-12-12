#!/bin/sh
set -eu
pid=$1 archive=$2 target=$3 log=$4 platform=$5
while kill -0 "$pid" 2>/dev/null; do sleep 1; done
case "$platform" in
    mac) entry=Contents/MacOS/LetsPlayMC ;;
    linux) entry=LetsPlayMC.sh ;;
    *) exit 1 ;;
esac
[ -x "$target/$entry" ] || exit 1
parent=$(dirname "$target")
stage=$(mktemp -d "$parent/.letsplaymc-update.XXXXXXXX")
next=$stage/next
backup=$stage/previous
unpacked=$stage/archive
exec >>"$log" 2>&1
launch() {
    if [ "$platform" = mac ]; then open "$target"; else (cd "$target" && "$target/$entry") </dev/null >/dev/null 2>&1 & fi
}
new_moved=0 complete=0
finish() {
    rc=$?
    trap - EXIT HUP INT TERM
    if [ "$complete" = 0 ]; then
        echo "Could not apply update (status $rc); restoring the previous version."
        if [ "$new_moved" = 1 ]; then mv "$target" "$next" || exit 1; fi
        if [ -d "$backup" ]; then mv "$backup" "$target" || exit 1; fi
        launch || :
    fi
    rm -rf -- "$stage"
    if [ "$complete" = 1 ]; then rm -f -- "$log"; fi
    exit "$rc"
}
trap finish EXIT
trap 'exit 1' HUP INT TERM
mkdir "$unpacked"
if [ "$platform" = mac ]; then unzip -q "$archive" -d "$unpacked"; else tar -xzf "$archive" -C "$unpacked"; fi
set -- "$unpacked"/*
[ "$#" = 1 ] && [ -x "$1/$entry" ]
if [ "$platform" = mac ]; then ditto "$1" "$next"; else cp -a "$target" "$next" && cp -a "$1/." "$next"; fi
"$next/$entry" --screenshot "$stage/preview.png"
[ -s "$stage/preview.png" ]
mv "$target" "$backup"
mv "$next" "$target"
new_moved=1
launch
complete=1
