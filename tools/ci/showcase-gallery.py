"""Create a standalone HTML gallery from the actual showcase PNGs."""

import html
import sys
from pathlib import Path


def main():
    root = Path(sys.argv[1])
    root.mkdir(parents=True, exist_ok=True)
    sections = []
    for directory in sorted({path.parent for path in root.rglob("*.png")}):
        title = html.escape(directory.relative_to(root).as_posix().replace("_", " "))
        images = []
        for image in sorted(directory.glob("*.png")):
            url = html.escape(image.relative_to(root).as_posix(), quote=True)
            label = html.escape(image.stem.replace("_", " "))
            images.append(
                f'<figure><a href="{url}"><img loading="lazy" src="{url}" alt="{label}"></a>'
                f'<figcaption>{label}</figcaption></figure>'
            )
        sections.append(f"<section><h2>{title}</h2><div class='grid'>{''.join(images)}</div></section>")
    if not sections:
        raise SystemExit("No showcase screenshots were produced")
    root.joinpath("index.html").write_text(
        """<!doctype html><html lang="en"><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Sparkle — Biome showcase</title><style>
body{font:16px system-ui;background:#171b20;color:#eee;margin:32px}
h1,h2{font-weight:600}.grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(min(100%,360px),1fr));gap:16px}
figure{margin:0;background:#252a31;border-radius:8px;overflow:hidden}
img{display:block;width:100%;height:auto}figcaption{padding:10px;text-transform:capitalize}
section{margin:32px 0}
</style><h1>Sparkle — Biome showcase</h1>
<p>Actual engine captures · Full HD · Click any image for the original.</p>"""
        + "".join(sections)
        + "</html>",
        encoding="utf-8",
    )


if __name__ == "__main__":
    main()
