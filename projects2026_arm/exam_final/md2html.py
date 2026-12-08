import re
import sys

import markdown

src, dst = sys.argv[1], sys.argv[2]
text = open(src, encoding="utf-8").read()

# python-markdown needs a blank line before a list that follows a paragraph line
LIST = re.compile(r"^(- |\d+\. )")
lines, out = text.split("\n"), []
for i, l in enumerate(lines):
    prev = lines[i - 1] if i else ""
    if (LIST.match(l) and prev.strip() and not LIST.match(prev.lstrip())
            and not prev.startswith((" ", "|"))):
        out.append("")
    out.append(l)
text = "\n".join(out)

body = markdown.markdown(text, extensions=["tables", "fenced_code", "sane_lists"])

css = """
@page { size: A4; margin: 16mm 15mm 16mm 15mm; }
body { font-family: "Segoe UI", Arial, sans-serif; font-size: 10.5pt; line-height: 1.45; color: #111; }
h1 { font-size: 20pt; margin: 0 0 4pt; }
h2 { font-size: 15pt; border-bottom: 1.5px solid #444; padding-bottom: 2pt; margin-top: 18pt; break-after: avoid; }
h3 { font-size: 12.5pt; margin-top: 14pt; color: #123c6b; break-after: avoid; }
table { border-collapse: collapse; margin: 6pt 0; width: 100%; }
tr { break-inside: avoid; }
th, td { border: 1px solid #999; padding: 3pt 6pt; vertical-align: top; text-align: left; }
th { background: #eef2f7; }
code { font-family: Consolas, monospace; font-size: 9.5pt; background: #f3f3f3; padding: 0 2px; }
pre { background: #f3f3f3; padding: 6pt; font-size: 9pt; white-space: pre-wrap; }
hr { display: none; }
li { margin: 2pt 0; }
ul { list-style-type: "\\2022\\00a0\\00a0"; }
h3 { border-top: 1px solid #ccd; padding-top: 6pt; }
p { margin: 5pt 0; }
"""

# Sections 3, 4 and 6 start a page; each lesson after the first starts a page.
body = re.sub(r"<h2>(3\.|4\.|6\.)", r'<h2 style="break-before: page">\1', body)
# the format table's header row is empty
body = re.sub(r"<thead>\s*<tr>\s*<th></th>\s*<th></th>\s*</tr>\s*</thead>", "", body)

open(dst, "w", encoding="utf-8").write(
    '<!DOCTYPE html><html><head><meta charset="utf-8">'
    "<title>SOC3050 Final - Overview</title>"
    f"<style>{css}</style></head><body>{body}</body></html>")
