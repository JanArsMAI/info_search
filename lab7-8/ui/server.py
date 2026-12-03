#!/usr/bin/env python3
import html
import json
import os
import re
import subprocess
import sys
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import parse_qs, urlparse

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BIN = os.path.join(ROOT, "build", "bool_search")
INDEX_PATH = os.path.join(ROOT, "build", "index.bin")
CORPUS_PATH = os.path.join(ROOT, "..", "lab1", "corpus", "extracted", "stackexchange", "docs.jsonl")

DOCS = []
TERMS_RE = re.compile(r"[A-Za-zА-Яа-яЁё][A-Za-zА-Яа-яЁё-]*")


def load_corpus(path):
    global DOCS
    DOCS = []
    with open(path, encoding="utf-8") as f:
        for line in f:
            line = line.strip()
            if not line:
                continue
            try:
                obj = json.loads(line)
            except ValueError:
                continue
            text = obj.get("text")
            if not text:
                continue
            DOCS.append({
                "title": obj.get("title") or "Untitled",
                "text": text,
                "url": (obj.get("meta") or {}).get("url", ""),
            })


def run_query(query):
    proc = subprocess.run(
        [BIN, "search", INDEX_PATH, query],
        capture_output=True, text=True, timeout=30,
    )
    out = proc.stdout

    total = 0
    m = re.search(r"Found (\d+) documents", out)
    if m:
        total = int(m.group(1))

    ids = []
    m = re.search(r"Document IDs: (.*)", out)
    if m:
        ids = [int(x) for x in m.group(1).replace("...", "").split()]

    return total, ids, proc.returncode


def positive_terms(query):
    terms = []
    for phrase in re.findall(r'"([^"]+)"', query):
        terms += TERMS_RE.findall(phrase.lower())

    rest = re.sub(r'"[^"]*"', " ", query)
    negate = False
    for tok in rest.split():
        low = tok.lower()
        if low in ("and", "or"):
            negate = False
        elif low == "not":
            negate = not negate
        elif not negate:
            m = TERMS_RE.search(low)
            if m:
                terms.append(m.group(0))
        else:
            negate = False
    return terms


def make_snippet(text, terms, width=240):
    low = text.lower()
    pos = -1
    for t in terms:
        p = low.find(t)
        if p != -1:
            pos = p
            break

    if pos == -1:
        snippet = text[:width]
    else:
        start = max(0, pos - width // 2)
        end = min(len(text), start + width)
        prefix = "…" if start > 0 else ""
        suffix = "…" if end < len(text) else ""
        snippet = prefix + text[start:end] + suffix

    esc = html.escape(snippet)
    for t in sorted(set(terms), key=len, reverse=True):
        esc = re.sub(
            "(" + re.escape(t) + ")", r"<mark>\1</mark>", esc, flags=re.IGNORECASE
        )
    return esc


PAGE = """<!doctype html>
<html lang="ru">
<head>
<meta charset="utf-8">
<title>Булев поиск</title>
<style>
* {{ box-sizing: border-box; }}
body {{ margin: 0; font-family: -apple-system, 'Segoe UI', 'Helvetica Neue', Arial, sans-serif; color: #1a1a1a; background: #fff; }}
.top {{ padding: 26px 40px 20px; border-bottom: 1px solid #ebebeb; }}
.brand {{ font-size: 24px; font-weight: 600; color: #1a73e8; margin-bottom: 14px; }}
.brand span {{ color: #d93025; }}
form {{ display: flex; gap: 10px; max-width: 720px; }}
input[type=text] {{ flex: 1; font-size: 16px; padding: 10px 18px; border: 1px solid #dfe1e5; border-radius: 24px; outline: none; }}
input[type=text]:focus {{ box-shadow: 0 1px 6px rgba(32,33,36,.28); border-color: transparent; }}
button {{ font-size: 15px; padding: 10px 24px; border: none; border-radius: 24px; background: #1a73e8; color: #fff; cursor: pointer; }}
button:hover {{ background: #1765cc; }}
.hint {{ color: #70757a; font-size: 12.5px; margin-top: 10px; }}
.hint code {{ background: #f1f3f4; padding: 1px 5px; border-radius: 4px; }}
.results {{ max-width: 680px; padding: 22px 40px 60px; }}
.stats {{ color: #70757a; font-size: 13px; margin-bottom: 18px; }}
.res {{ margin-bottom: 24px; }}
.res a.title {{ color: #1a0dab; font-size: 17px; text-decoration: none; line-height: 1.35; }}
.res a.title:hover {{ text-decoration: underline; }}
.res .url {{ color: #006621; font-size: 13px; margin-top: 1px; }}
.res .url .docid {{ color: #70757a; }}
.snippet {{ color: #4d5156; font-size: 14px; line-height: 1.55; margin-top: 4px; }}
mark {{ background: #fff3c4; padding: 0 2px; border-radius: 3px; }}
.empty {{ color: #70757a; font-size: 15px; padding: 30px 0; }}
.error {{ color: #d93025; font-size: 15px; padding: 30px 0; }}
.home {{ padding: 90px 40px 0; text-align: center; }}
.home .big {{ font-size: 44px; font-weight: 600; color: #1a73e8; margin-bottom: 26px; }}
.home .big span {{ color: #d93025; }}
.home form {{ margin: 0 auto; }}
</style>
</head>
<body>
{body}
</body>
</html>
"""

HOME_BODY = """
<div class="home">
  <div class="big">Булев <span>поиск</span></div>
  <form action="/" method="get">
    <input type="text" name="q" placeholder="python AND NOT django" autofocus>
    <button>Найти</button>
  </form>
  <div class="hint" style="margin-top:14px">Операторы: <code>AND</code> <code>OR</code> <code>NOT</code>, фразы в кавычках: <code>"базу данных"</code></div>
</div>
"""

TOP_BODY = """
<div class="top">
  <div class="brand">Булев <span>поиск</span></div>
  <form action="/" method="get">
    <input type="text" name="q" value="{q_attr}">
    <button>Найти</button>
  </form>
  <div class="hint">Операторы: <code>AND</code> <code>OR</code> <code>NOT</code>, фразы в кавычках: <code>"базу данных"</code></div>
</div>
"""


def render_results(query, total, ids, error):
    parts = [TOP_BODY.format(q_attr=html.escape(query, quote=True))]

    if error:
        parts.append('<div class="results"><div class="error">%s</div></div>' % html.escape(error))
        return PAGE.format(body="".join(parts))

    parts.append('<div class="results">')

    if total == 0:
        parts.append('<div class="empty">По запросу «%s» ничего не найдено.</div>' % html.escape(query))
    else:
        shown = min(len(ids), len(DOCS))
        parts.append('<div class="stats">Найдено документов: %d, показаны первые %d</div>' % (total, shown))
        terms = positive_terms(query)
        for doc_id in ids:
            if doc_id < 1 or doc_id > len(DOCS):
                continue
            doc = DOCS[doc_id - 1]
            url = html.escape(doc["url"]) if doc["url"] else "docs.jsonl"
            parts.append(
                '<div class="res">'
                '<a class="title" href="%s" target="_blank">%s</a>'
                '<div class="url">%s <span class="docid">· документ %d</span></div>'
                '<div class="snippet">%s</div>'
                '</div>'
                % (
                    html.escape(doc["url"] or "#", quote=True),
                    html.escape(doc["title"]),
                    url,
                    doc_id,
                    make_snippet(doc["text"], terms),
                )
            )
    parts.append("</div>")
    return PAGE.format(body="".join(parts))


class Handler(BaseHTTPRequestHandler):
    def log_message(self, fmt, *args):
        pass

    def do_GET(self):
        parsed = urlparse(self.path)
        if parsed.path == "/favicon.ico":
            self.send_response(204)
            self.end_headers()
            return
        if parsed.path != "/":
            self.send_error(404)
            return

        query = (parse_qs(parsed.query).get("q") or [""])[0].strip()

        if not query:
            page = PAGE.format(body=HOME_BODY)
        else:
            error = None
            total = ids = 0
            try:
                total, ids, rc = run_query(query)
                if rc != 0:
                    error = "Ошибка поиска (код %d)" % rc
            except subprocess.TimeoutExpired:
                error = "Поиск не успел за 30 секунд"
            page = render_results(query, total, ids, error)

        body = page.encode("utf-8")
        self.send_response(200)
        self.send_header("Content-Type", "text/html; charset=utf-8")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)


def main():
    global CORPUS_PATH, INDEX_PATH
    if len(sys.argv) > 1:
        CORPUS_PATH = sys.argv[1]
    if len(sys.argv) > 2:
        INDEX_PATH = sys.argv[2]
    port = int(sys.argv[3]) if len(sys.argv) > 3 else 8080

    if not os.path.exists(BIN):
        sys.exit("Binary not found: %s\nRun: make" % BIN)
    if not os.path.exists(INDEX_PATH):
        sys.exit("Index not found: %s\nRun: make index" % INDEX_PATH)

    load_corpus(CORPUS_PATH)
    print("Corpus: %s (%d documents)" % (CORPUS_PATH, len(DOCS)))
    print("Search UI: http://127.0.0.1:%d" % port)

    ThreadingHTTPServer(("127.0.0.1", port), Handler).serve_forever()


if __name__ == "__main__":
    main()
