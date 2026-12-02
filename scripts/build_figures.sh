#!/usr/bin/env bash
# Builds every figure source in docs/figures/src/ into docs/figures/<name>.svg:
# a .tex with pdflatex, then pdftocairo -svg (needs a TeX Live with tikz and
# poppler-utils); a .mmd with mmdc (mermaid-cli) and mermaid.json. Build
# intermediates go to a temporary directory.
#
#   scripts/build_figures.sh             build every figure
#   scripts/build_figures.sh motor-control  build docs/figures/src/motor-control.* only
set -euo pipefail
cd "$(dirname "$0")/.."

src=docs/figures/src
out=docs/figures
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
    if [ -z "$name" ] || [[ $name == */* ]] || { [ ! -f "$src/$name.tex" ] && [ ! -f "$src/$name.mmd" ]; }; then
        echo "build_figures: no $src/$name.tex or .mmd (give a name such as motor-control, not a path)" >&2
        exit 1
    fi
    if [ -f "$src/$name.mmd" ]; then
        if ! mmdc -q -i "$src/$name.mmd" -o "$out/$name.svg" -c "$src/mermaid.json" -b white >"$tmp/$name.stdout" 2>&1; then
            cat "$tmp/$name.stdout" >&2
            echo "build_figures: $name.mmd failed" >&2
            exit 1
        fi
        # mermaid splits a label into one tspan per word, the space leading
        # the next word. Some renderers strip that space; a no-break space
        # survives all of them. Drop shadows go too, for a plain figure.
        python3 -I - "$out/$name.svg" <<'EOF'
import re
import sys

path = sys.argv[1]
svg = open(path, encoding="utf-8").read()
svg = re.sub(r'(<tspan[^>]*class="text-inner-tspan"[^>]*>) ', "\\1\u00a0", svg)
svg = re.sub(r"filter:\s*drop-shadow\([^;}]*\)\s*;?", "", svg)
# A fixed size from the viewBox, not width="100%": a page would otherwise
# stretch a small diagram to the column and its text with it.
root = re.search(r"<svg\b[^>]*>", svg)
box = re.search(r'viewBox="[-0-9.]+ [-0-9.]+ ([0-9.]+) ([0-9.]+)"', root.group(0))
if box is None:
    sys.exit(f"build_figures: no viewBox in {path}")
new = re.sub(r'\swidth="[^"]*"', "", root.group(0))
new = re.sub(r'\sstyle="[^"]*"', "", new)
new = new.replace("<svg", f'<svg width="{float(box.group(1)):g}" height="{float(box.group(2)):g}"', 1)
svg = svg[: root.start()] + new + svg[root.end() :]
open(path, "w", encoding="utf-8").write(svg)
EOF
        echo "build_figures: $out/$name.svg"
        continue
    fi
    if ! TEXINPUTS="$src:" pdflatex -interaction=nonstopmode -halt-on-error \
        -output-directory "$tmp" "$src/$name.tex" >"$tmp/$name.stdout"; then
        cat "$tmp/$name.stdout" >&2
        echo "build_figures: $name.tex failed" >&2
        exit 1
    fi
    pdftocairo -svg "$tmp/$name.pdf" "$tmp/$name.svg"
    # The SVG's viewBox is the figure in points. pdftocairo versions write
    # the root's width and height differently (poppler 25.03 writes unitless
    # points, which a browser draws as 1 px per pt, with labels at 7-9 px).
    # Set both to twice the viewBox, in px, so every poppler gives the same
    # size; a page narrower than the figure scales it down.
    python3 -I - "$tmp/$name.svg" "$out/$name.svg" <<'EOF'
import re
import sys

src, dst = sys.argv[1], sys.argv[2]
svg = open(src, encoding="utf-8").read()
root = re.search(r"<svg\b[^>]*>", svg)
box = re.search(r'\bviewBox="[-0-9.]+ [-0-9.]+ ([0-9.]+) ([0-9.]+)"', root.group(0))
if box is None:
    sys.exit(f"build_figures: no viewBox in {src}: {root.group(0)}")
size = {"width": float(box.group(1)) * 2, "height": float(box.group(2)) * 2}
new_root, n = re.subn(
    r'\b(width|height)="[^"]*"', lambda m: f'{m.group(1)}="{size[m.group(1)]:g}"', root.group(0)
)
if n != 2:
    sys.exit(f"build_figures: no width and height in {src}: {root.group(0)}")
open(dst, "w", encoding="utf-8").write(svg[: root.start()] + new_root + svg[root.end() :])
EOF
    echo "build_figures: $out/$name.svg"
done
