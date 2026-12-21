#!/bin/sh
# ============================================================================
#  STLx - the README's screenshots (make screenshots).
# ----------------------------------------------------------------------------
#  Runs bin/stlview through Graphicx's gfx-snap (a pseudo-terminal and a
#  small terminal emulator: each picture is what stlview really drew) and
#  writes docs/img/*.png.
#
#  Models: the *.stl files in $MODELS (default ../STL); without them, the
#  built-in shapes.  Keys are typed into the viewer at the given seconds.
# ============================================================================
set -eu

ROOT=$(cd "$(dirname "$0")/.." && pwd)
SNAP="$ROOT/external/Graphicx/bin/gfx-snap"
VIEW="$ROOT/bin/stlview"
OUT="$ROOT/docs/img"
MODELS=${MODELS:-"$ROOT/../STL"}
mkdir -p "$OUT"

pick() {  # pick <pattern> <fallback shape>: a model file or "--generate shape"
    f=$(ls "$MODELS"/*$1*.stl 2>/dev/null | head -1 || true)
    if [ -n "$f" ]; then echo "$f"; else echo "--generate $2"; fi
}

DRAGON=$(pick Dragon torus)
KING=$(pick King cone)
WARRIOR=$(pick Warrior gear)
RING=$(pick Ring torus)
WRAITH=$(pick Wraith sphere)

snap() {  # snap <name> <cols> <rows> <seconds> [gfx-snap -k options...] -- <stlview args>
    name=$1 cols=$2 rows=$3 secs=$4
    shift 4
    keys=""
    while [ "$1" != "--" ]; do keys="$keys $1"; shift; done
    shift
    echo "  $name"
    # shellcheck disable=SC2086
    (cd "$MODELS" 2>/dev/null || cd "$ROOT"; "$SNAP" -w "$cols" -h "$rows" -t "$secs" $keys -o "$OUT/$name.png" -- "$VIEW" "$@" >/dev/null)
}

snap viewer          160 48 6 -- $DRAGON
snap king-height     120 40 5 -- $KING --view front --color height --colormap turbo --pixels quadrants --no-panel
snap warrior-gold    120 40 6 -- $WARRIOR --material gold --light dramatic --no-browser
snap ring-normals    120 40 5 -- $RING --color normals --pixels braille --no-browser --no-panel
snap wraith-xray     120 40 5 -- $WRAITH --mode xray --material purple --view front --no-browser --no-panel
snap king-hidden     120 40 5 -- $KING --mode hidden-line --view front --pixels braille --no-browser --no-panel
snap gear-overhang   120 36 4 -- --generate gear --material steel --edges --view iso --no-browser
snap torus-wire      120 40 4 -- --generate torus --wire --material jade --view iso --no-browser --no-panel --pixels quadrants
snap orient          160 48 9 -k 4:P -- $WARRIOR --no-browser
snap layers          160 48 6 -- $KING --layer 140 --view front --no-browser
snap objects         140 40 5 -- --generate assembly --objects --no-browser
snap supports-resin  160 48 8 -- $KING --supports resin --view front --no-browser
snap supports-tree   160 48 8 -- $KING --supports tree --view front --no-browser
snap help            140 46 4 -k '3:?' -- $DRAGON
snap menu            120 36 4 -k 3:m -k 3.3:c -k 3.6:c -k 3.9:c -k 4.2:c -k 4.5:c -k 4.8:c -- --generate torus --no-browser
# Printed into the terminal, no interface.
echo "  print"
(cd "$MODELS" 2>/dev/null || cd "$ROOT"; "$SNAP" -w 100 -h 60 -t 4 --trim -o "$OUT/print.png" -- "$VIEW" $KING --print --size 100x34 --view front --material ivory >/dev/null)
