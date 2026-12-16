"""Convert the example docs (docs/*.md) to standalone HTML.

Usage: python md2html.py school_pl.md store.md

Supports only the Markdown used in these docs: headings, paragraphs, lists (with continuation lines),
tables, fenced code, images, links, **bold**, *italic*, `code`. Standard library only.
Links to other converted docs (name.md) point to their HTML versions; other links are kept.
"""
import html
import os
import re
import sys

CSS = """
body { font-family: Segoe UI, Arial, sans-serif; max-width: 1000px; margin: 2em auto; padding: 0 1em;
       line-height: 1.5; color: #222; }
h1 { border-bottom: 2px solid #ccc; padding-bottom: .2em; }
h2 { border-bottom: 1px solid #ddd; padding-bottom: .1em; margin-top: 1.6em; }
code { background: #f2f2f2; padding: 0 .25em; border-radius: 3px; font-family: Consolas, monospace; }
pre { background: #f6f6f6; border: 1px solid #ddd; padding: .8em; overflow-x: auto; }
pre code { background: none; padding: 0; }
table { border-collapse: collapse; margin: 1em 0; }
th, td { border: 1px solid #ccc; padding: .3em .6em; text-align: left; vertical-align: top; }
th { background: #f0f0f0; }
img { max-width: 100%; border: 1px solid #ccc; }
a { color: #0563c1; }
"""

CONVERTED = set()   # names of the docs being converted


def slug(text):
    """Anchor like GitHub: lower case, punctuation removed, spaces to dashes."""
    s = re.sub(r"[^\w\- ]", "", text.lower(), flags=re.UNICODE)
    return s.replace(" ", "-")


def link_target(url):
    m = re.match(r"^([\w\-]+)\.md(#.*)?$", url)
    if m and m.group(1) in CONVERTED:
        return m.group(1) + ".html" + (m.group(2) or "")
    return url


def inline(text):
    parts = re.split(r"(`[^`]+`)", text)
    out = []
    for p in parts:
        if p.startswith("`") and p.endswith("`") and len(p) > 1:
            out.append("<code>" + html.escape(p[1:-1]) + "</code>")
            continue
        p = html.escape(p, quote=False)
        p = re.sub(r"!\[([^\]]*)\]\(([^)]+)\)",
                   lambda m: '<img src="%s" alt="%s">' % (link_target(m.group(2)), m.group(1)), p)
        p = re.sub(r"\[([^\]]+)\]\(([^)]+)\)",
                   lambda m: '<a href="%s">%s</a>' % (link_target(m.group(2)), m.group(1)), p)
        p = re.sub(r"\*\*(.+?)\*\*", r"<strong>\1</strong>", p)
        p = re.sub(r"(?<![\w*])\*(?!\s)(.+?)(?<!\s)\*(?![\w*])", r"<em>\1</em>", p)
        out.append(p)
    return "".join(out)


def cells(line):
    return [c.strip() for c in line.strip().strip("|").split("|")]


LIST_RE = re.compile(r"^(\s*)([-*]|\d+\.)\s+(.*)$")


def convert(lines):
    out, i, n = [], 0, len(lines)
    title = None
    while i < n:
        line = lines[i]
        s = line.strip()
        if not s:
            i += 1
            continue
        if s.startswith("```"):
            i += 1
            code = []
            while i < n and not lines[i].strip().startswith("```"):
                code.append(lines[i])
                i += 1
            i += 1
            out.append("<pre><code>" + html.escape("\n".join(code)) + "</code></pre>")
            continue
        m = re.match(r"^(#{1,6})\s+(.*)$", s)
        if m:
            lvl, text = len(m.group(1)), m.group(2)
            if title is None:
                title = text
            out.append('<h%d id="%s">%s</h%d>' % (lvl, slug(text), inline(text), lvl))
            i += 1
            continue
        if s.startswith("|"):
            rows = []
            while i < n and lines[i].strip().startswith("|"):
                rows.append(cells(lines[i]))
                i += 1
            t = ["<table>", "<tr>" + "".join("<th>%s</th>" % inline(c) for c in rows[0]) + "</tr>"]
            for r in rows[2:]:
                t.append("<tr>" + "".join("<td>%s</td>" % inline(c) for c in r) + "</tr>")
            t.append("</table>")
            out.append("\n".join(t))
            continue
        m = LIST_RE.match(line)
        if m:
            tag = "ol" if m.group(2)[0].isdigit() else "ul"
            items = []
            while i < n:
                m2 = LIST_RE.match(lines[i])
                if m2:
                    items.append([m2.group(3)])
                    i += 1
                elif lines[i].startswith((" ", "\t")) and lines[i].strip() and items:
                    items[-1].append(lines[i].strip())   # continuation line
                    i += 1
                else:
                    break
            lis = "\n".join("<li>%s</li>" % inline(" ".join(it)) for it in items)
            out.append("<%s>\n%s\n</%s>" % (tag, lis, tag))
            continue
        para = []
        while i < n and lines[i].strip() and not re.match(r"^(#|\||```)", lines[i].strip()) \
                and not LIST_RE.match(lines[i]):
            para.append(lines[i].strip())
            i += 1
        out.append("<p>" + inline(" ".join(para)) + "</p>")
    return title or "", "\n".join(out)


def main():
    CONVERTED.update(os.path.splitext(os.path.basename(a))[0] for a in sys.argv[1:])
    for src in sys.argv[1:]:
        with open(src, encoding="utf-8") as f:
            lines = f.read().splitlines()
        title, body = convert(lines)
        dst = os.path.splitext(src)[0] + ".html"
        with open(dst, "w", encoding="utf-8", newline="\n") as f:
            f.write('<!DOCTYPE html>\n<html lang="en">\n<head>\n<meta charset="utf-8">\n<title>%s</title>\n'
                    '<style>%s</style>\n</head>\n<body>\n%s\n<hr>\n<p><small>Generated from %s by md2html.py.'
                    '</small></p>\n</body>\n</html>\n' % (html.escape(title), CSS, body, os.path.basename(src)))
        print(dst)


if __name__ == "__main__":
    main()
