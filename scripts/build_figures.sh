#!/usr/bin/env bash
# Builds every figure source in docs/firmware/figures/src/ into
# docs/firmware/figures/<name>.svg.
# Both kinds go through PDF and pdftocairo, so each SVG carries its glyphs as
# outlines in Latin Modern and looks the same wherever it is viewed:
#
#   <name>.tex  TikZ, built with pdflatex (TeX Live with tikz)
#   <name>.mmd  Mermaid, built with mmdc (mermaid-cli) and mermaid.json, which
#               needs the Latin Modern Roman font installed
#
# pdftocairo comes from poppler-utils. Intermediates go to a temporary
# directory.
#
#   scripts/build_figures.sh          build every figure
#   scripts/build_figures.sh <name>   build docs/firmware/figures/src/<name>.* only
set -euo pipefail
cd "$(dirname "$0")/.."

src=docs/firmware/figures/src
out=docs/firmware/figures
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

if [ $# -gt 0 ]; then
    names=("$@")
else
    names=()
    for f in "$src"/*.tex "$src"/*.mmd; do
        [ -e "$f" ] || continue
        names+=("$(basename "${f%.*}")")
    done
fi

for name in "${names[@]}"; do
    if [ -z "$name" ] || [[ $name == */* ]]; then
        echo "build_figures: give a figure name, not a path: '$name'" >&2
        exit 1
    fi
    if [ -f "$src/$name.tex" ]; then
        if ! TEXINPUTS="$src:" pdflatex -interaction=nonstopmode -halt-on-error \
            -output-directory "$tmp" "$src/$name.tex" >"$tmp/$name.stdout"; then
            cat "$tmp/$name.stdout" >&2
            echo "build_figures: $name.tex failed" >&2
            exit 1
        fi
        # TikZ draws in points; twice the points in px reads at the size of
        # the page's text.
        scale=2
    elif [ -f "$src/$name.mmd" ]; then
        if ! mmdc -q -i "$src/$name.mmd" -o "$tmp/$name.pdf" -c "$src/mermaid.json" \
            >"$tmp/$name.stdout" 2>&1; then
            cat "$tmp/$name.stdout" >&2
            echo "build_figures: $name.mmd failed" >&2
            exit 1
        fi
        # mmdc's PDF is in points at 3/4 of its CSS px; this scale gives its
        # 16 px labels the size of the TikZ figures' 10 pt ones.
        scale=1.6
    else
        echo "build_figures: no $src/$name.tex or $src/$name.mmd" >&2
        exit 1
    fi
    pdftocairo -svg "$tmp/$name.pdf" "$tmp/$name.svg"
    # pdftocairo versions write the root's width and height differently
    # (poppler 25.03 writes unitless points). Set both from the viewBox, so
    # every poppler gives the same size; a page narrower than the figure
    # scales it down.
    python3 -I - "$tmp/$name.svg" "$out/$name.svg" "$scale" <<'EOF'
import re
import sys

src, dst, scale = sys.argv[1], sys.argv[2], float(sys.argv[3])
svg = open(src, encoding="utf-8").read()
root = re.search(r"<svg\b[^>]*>", svg)
box = re.search(r'\bviewBox="[-0-9.]+ [-0-9.]+ ([0-9.]+) ([0-9.]+)"', root.group(0))
if box is None:
    sys.exit(f"build_figures: no viewBox in {src}: {root.group(0)}")
size = {"width": float(box.group(1)) * scale, "height": float(box.group(2)) * scale}
new_root, n = re.subn(
    r'\b(width|height)="[^"]*"', lambda m: f'{m.group(1)}="{size[m.group(1)]:g}"', root.group(0)
)
if n != 2:
    sys.exit(f"build_figures: no width and height in {src}: {root.group(0)}")
open(dst, "w", encoding="utf-8").write(svg[: root.start()] + new_root + svg[root.end() :])
EOF
    echo "build_figures: $out/$name.svg"
done
