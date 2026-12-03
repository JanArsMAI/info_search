#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Сборка корпуса документов из публичных дампов.

Два подкорпуса по 15 000 документов:

  * ru.stackoverflow.com --- Stack Exchange Data Dump с archive.org
    (ru.stackoverflow.com.7z, внутри Posts.xml); документ --- вопрос
    (PostTypeId=1) с непустым заголовком;
  * русская Википедия --- дамп ruwiki-latest-pages-articles.xml.bz2
    с dumps.wikimedia.org; документ --- статья основного пространства
    имён (ns=0), не редирект.

Схема каталогов:

  corpus/raw/<source>/        --- скачанные архивы и распакованный XML
  corpus/extracted/<source>/  --- docs.jsonl (готовые документы)
  corpus/analysis/            --- corpus_stats.json (статистика)

Из внешних библиотек нужен только requests (и py7zr либо системный 7z
для распаковки архива Stack Exchange); остальное --- стандартная
библиотека: bz2, xml.etree.ElementTree, html, re.
"""

import bz2
import json
import os
import re
import subprocess
import sys
import time
import xml.etree.ElementTree as ET

import requests

CORPUS_ROOT = "corpus"
TARGET_DOCS = 15000          # документов в каждом подкорпусе
MIN_TEXT_CHARS = 100         # короче --- мусор, пропускаем
CHUNK_SIZE = 1024 * 1024     # блок скачивания --- 1 МБ

STACKEXCHANGE_URL = "https://archive.org/download/stackexchange/ru.stackoverflow.com.7z"
WIKI_DUMP_URL = "https://dumps.wikimedia.org/ruwiki/latest/ruwiki-latest-pages-articles.xml.bz2"

USER_AGENT = "mai-info-search-lab1/1.0 (lab project)"


# ---------------------------------------------------------------------------
# Скачивание и распаковка
# ---------------------------------------------------------------------------

def download_file(url, dest_path, retries=5):
    """Потоковое скачивание большого файла с докачкой (Range) и повторами."""
    os.makedirs(os.path.dirname(dest_path), exist_ok=True)

    for attempt in range(1, retries + 1):
        part_size = os.path.getsize(dest_path) if os.path.exists(dest_path) else 0
        headers = {"User-Agent": USER_AGENT}
        if part_size:
            headers["Range"] = f"bytes={part_size}-"

        try:
            with requests.get(url, headers=headers, stream=True, timeout=60) as r:
                if part_size and r.status_code == 416:
                    return dest_path                      # файл уже скачан целиком
                r.raise_for_status()

                # 206 --- сервер поддержал докачку, 200 --- качаем с нуля
                resume = part_size and r.status_code == 206
                if not resume:
                    part_size = 0
                total = part_size + int(r.headers.get("Content-Length", 0))

                with open(dest_path, "ab" if resume else "wb") as f:
                    done = part_size
                    for chunk in r.iter_content(chunk_size=CHUNK_SIZE):
                        f.write(chunk)
                        done += len(chunk)
                        if done // CHUNK_SIZE % 50 == 0:
                            pct = f"{done / total * 100:.1f}%" if total else "?"
                            print(f"[INFO] {os.path.basename(dest_path)}: "
                                  f"{done / 1048576:.0f} МБ ({pct})", file=sys.stderr)
                return dest_path

        except KeyboardInterrupt:
            raise
        except Exception as e:
            print(f"[WARNING] Скачивание прервано (попытка {attempt}/{retries}): {e}",
                  file=sys.stderr)
            time.sleep(5 * attempt)

    raise RuntimeError(f"Не удалось скачать {url}")


def extract_posts_xml(archive_path, raw_dir):
    """Распаковывает Posts.xml из 7z-архива (py7zr или системный 7z)."""
    posts_path = os.path.join(raw_dir, "Posts.xml")
    if os.path.exists(posts_path):
        return posts_path

    print("[INFO] Распаковываем Posts.xml из архива...", file=sys.stderr)

    try:
        import py7zr
        with py7zr.SevenZipFile(archive_path) as archive:
            targets = [n for n in archive.getnames()
                       if os.path.basename(n) == "Posts.xml"]
            archive.extract(targets=targets, path=raw_dir)
        # архив может хранить файл во вложенном каталоге
        if not os.path.exists(posts_path):
            for root, _, files in os.walk(raw_dir):
                if "Posts.xml" in files:
                    os.replace(os.path.join(root, "Posts.xml"), posts_path)
                    break
        return posts_path
    except ImportError:
        pass

    for tool in ("7z", "7zz", "7za"):
        try:
            subprocess.run([tool, "x", "-y", f"-o{raw_dir}", archive_path, "Posts.xml"],
                           check=True, capture_output=True)
            return posts_path
        except FileNotFoundError:
            continue
        except subprocess.CalledProcessError as e:
            print(f"[WARNING] {tool} завершился с ошибкой: {e.stderr}", file=sys.stderr)

    raise RuntimeError("Не найден ни py7zr, ни системный 7z/7zz/7za")


# ---------------------------------------------------------------------------
# Очистка разметки
# ---------------------------------------------------------------------------

# --- Stack Overflow: Body вопросов --- HTML ---

PRE_RE = re.compile(r"<pre[^>]*>.*?</pre>", re.DOTALL | re.IGNORECASE)
CODE_RE = re.compile(r"<code[^>]*>.*?</code>", re.DOTALL | re.IGNORECASE)
TAG_RE = re.compile(r"<[^>]+>")

# заглушки вместо кода: иначе снятие тегов превращает листинг в кашу
PRE_PLACEHOLDER = " [блок кода] "
CODE_PLACEHOLDER = " [код] "

# числовые мнемоники (&#44;) сознательно не раскрываем: в коде они --- текст
NAMED_ENTITIES = (("&lt;", "<"), ("&gt;", ">"), ("&amp;", "&"),
                  ("&quot;", '"'), ("&#39;", "'"), ("&nbsp;", " "))


def clean_html(body):
    """HTML из Body вопроса -> обычный текст.

    Блоки кода заменяются заглушками, остальное содержимое тегов
    сохраняется.
    """
    text = PRE_RE.sub(PRE_PLACEHOLDER, body)
    text = CODE_RE.sub(CODE_PLACEHOLDER, text)
    text = TAG_RE.sub(" ", text)
    for entity, char in NAMED_ENTITIES:
        text = text.replace(entity, char)
    return " ".join(text.split())


def format_tags(tags_raw):
    """Теги дампа '<python><smtp>' -> '|python|smtp|'."""
    tags = re.findall(r"<([^<>]+)>", tags_raw)
    return "|" + "|".join(tags) + "|" if tags else ""


# --- Википедия --- вики-разметка ---

COMMENT_RE = re.compile(r"<!--.*?-->", re.DOTALL)
REF_RE = re.compile(r"<ref[^>]*?/>|<ref[^>]*?>.*?</ref>", re.DOTALL | re.IGNORECASE)
WIKI_LINK_RE = re.compile(r"\[\[([^[\]]*)\]\]")          # [[целевая|подпись]]
EXT_LINK_RE = re.compile(r"\[https?://\S+\s+([^\]]*)\]")  # [url подпись]
TEMPLATE_RE = re.compile(r"\{\{([^{}]*)\}\}")             # {{имя|параметры}}
WIKI_TAG_RE = re.compile(r"</?[a-zA-Z][^<>]*>")
QUOTE_RE = re.compile(r"''+")                             # '''жирность'', ''курсив''


def _flatten_template(match):
    """Имя шаблона отбрасываем, параметры оставляем; без параметров --- удаляем."""
    content = match.group(1)
    if "|" in content:
        return "|" + content.split("|", 1)[1]
    return " "


def clean_wikitext(raw):
    """Лёгкая очистка вики-разметки.

    Убираются сноски, комментарии, ссылки и скобки шаблонов; заголовки
    (== ... ==), списки и параметры карточек сохраняются как текст.
    Вложенные конструкции (шаблон внутри шаблона) регулярками не берутся
    и остаются в тексте как есть.
    """
    text = COMMENT_RE.sub(" ", raw)
    text = REF_RE.sub(" ", text)
    text = WIKI_LINK_RE.sub(r"\1", text)
    text = EXT_LINK_RE.sub(r"\1", text)
    while TEMPLATE_RE.search(text):                       # изнутри наружу
        text = TEMPLATE_RE.sub(_flatten_template, text)
    text = WIKI_TAG_RE.sub(" ", text)
    text = QUOTE_RE.sub(" ", text)
    return " ".join(text.split())


# ---------------------------------------------------------------------------
# Подкорпус Stack Overflow
# ---------------------------------------------------------------------------

class StackExchangeFetcher:
    SOURCE = "stackoverflow"

    def __init__(self, corpus_root=CORPUS_ROOT):
        self.raw_dir = os.path.join(corpus_root, "raw", "stackexchange")
        self.extracted_dir = os.path.join(corpus_root, "extracted", "stackexchange")
        os.makedirs(self.raw_dir, exist_ok=True)
        os.makedirs(self.extracted_dir, exist_ok=True)

        self.archive_path = os.path.join(self.raw_dir, "ru.stackoverflow.com.7z")
        self.posts_path = os.path.join(self.raw_dir, "Posts.xml")
        self.docs_path = os.path.join(self.extracted_dir, "docs.jsonl")

    def fetch_raw(self):
        """Скачивает архив дампа и распаковывает из него Posts.xml."""
        if not os.path.exists(self.posts_path):
            if not os.path.exists(self.archive_path):
                print(f"[INFO] Скачиваем дамп ru.stackoverflow.com "
                      f"({STACKEXCHANGE_URL})...", file=sys.stderr)
                download_file(STACKEXCHANGE_URL, self.archive_path)
            extract_posts_xml(self.archive_path, self.raw_dir)
        return self.posts_path

    def iter_questions(self):
        """Потоковый разбор Posts.xml: отдаёт вопросы (PostTypeId=1) по одному.

        iterparse + elem.clear(): Posts.xml весит ~2 ГБ, целиком в память
        он не помещается.
        """
        root = None
        for event, elem in ET.iterparse(self.posts_path, events=("start", "end")):
            if event == "start":
                if root is None:
                    root = elem
                continue
            if elem.tag != "row":
                continue

            attrs = elem.attrib
            if attrs.get("PostTypeId") == "1" and attrs.get("Title"):
                yield {
                    "external_id": attrs.get("Id", ""),
                    "title": attrs["Title"],
                    "body_html": attrs.get("Body", ""),
                    "tags": attrs.get("Tags", ""),
                    "score": int(attrs.get("Score", "0") or 0),
                    "views": int(attrs.get("ViewCount", "0") or 0),
                    "timestamp": attrs.get("CreationDate", ""),
                }

            elem.clear()
            root.clear()

    def run(self, target=TARGET_DOCS):
        self.fetch_raw()

        stats = self._empty_stats()
        stats["raw_file_bytes"] = os.path.getsize(self.archive_path)

        print(f"[INFO] Извлекаем вопросы из Posts.xml (цель: {target})...",
              file=sys.stderr)

        with open(self.docs_path, "w", encoding="utf-8") as out:
            doc_id = 0
            for question in self.iter_questions():
                body_text = clean_html(question["body_html"])
                text = f"{question['title']}. {body_text}"
                if len(text) < MIN_TEXT_CHARS:
                    continue

                doc_id += 1
                doc = {
                    "id": doc_id,
                    "external_id": question["external_id"],
                    "source": self.SOURCE,
                    "title": question["title"],
                    "text": text,
                    "meta": {
                        "url": f"https://ru.stackoverflow.com/questions/"
                               f"{question['external_id']}",
                        "timestamp": question["timestamp"],
                        "tags": format_tags(question["tags"]),
                        "score": question["score"],
                        "views": question["views"],
                        "raw_length_bytes": len(question["body_html"].encode("utf-8")),
                        "language": "ru",
                    },
                }
                out.write(json.dumps(doc, ensure_ascii=False) + "\n")
                self._accumulate(stats, doc)

                if doc_id % 1000 == 0:
                    print(f"[INFO] Stack Overflow: {doc_id}/{target} документов",
                          file=sys.stderr)
                if doc_id >= target:
                    break

        stats["jsonl_bytes"] = os.path.getsize(self.docs_path)
        self._finalize(stats)
        print(f"[INFO] Stack Overflow: готово, {stats['documents']} документов",
              file=sys.stderr)
        return stats

    # --- статистика ---

    @staticmethod
    def _empty_stats():
        return {"documents": 0, "text_chars": 0, "text_bytes": 0, "raw_bytes": 0,
                "title_chars": 0, "min_text_len": None, "max_text_len": 0,
                "raw_file_bytes": 0, "jsonl_bytes": 0}

    @staticmethod
    def _accumulate(stats, doc):
        text_len = len(doc["text"])
        stats["documents"] += 1
        stats["text_chars"] += text_len
        stats["text_bytes"] += len(doc["text"].encode("utf-8"))
        stats["raw_bytes"] += doc["meta"]["raw_length_bytes"]
        stats["title_chars"] += len(doc["title"])
        stats["min_text_len"] = text_len if stats["min_text_len"] is None \
            else min(stats["min_text_len"], text_len)
        stats["max_text_len"] = max(stats["max_text_len"], text_len)

    @staticmethod
    def _finalize(stats):
        n = max(stats["documents"], 1)
        ordered = {
            "documents": stats["documents"],
            "text_chars": stats["text_chars"],
            "text_bytes": stats["text_bytes"],
            "raw_bytes": stats["raw_bytes"],
            "title_chars": stats["title_chars"],
            "min_text_len": stats["min_text_len"] or 0,
            "max_text_len": stats["max_text_len"],
            "avg_text_chars": stats["text_chars"] / n,
            "avg_text_bytes": stats["text_bytes"] / n,
            "avg_raw_bytes": stats["raw_bytes"] / n,
            "raw_file_bytes": stats["raw_file_bytes"],
            "jsonl_bytes": stats["jsonl_bytes"],
        }
        stats.clear()
        stats.update(ordered)


# ---------------------------------------------------------------------------
# Подкорпус Википедии
# ---------------------------------------------------------------------------

def _local(tag):
    """'{namespace}page' -> 'page' (пространство имён в дампах меняется)."""
    return tag.rsplit("}", 1)[-1]


class WikiFetcher:
    SOURCE = "wiki"

    def __init__(self, corpus_root=CORPUS_ROOT):
        self.raw_dir = os.path.join(corpus_root, "raw", "wiki")
        self.extracted_dir = os.path.join(corpus_root, "extracted", "wiki")
        os.makedirs(self.raw_dir, exist_ok=True)
        os.makedirs(self.extracted_dir, exist_ok=True)

        self.dump_path = os.path.join(self.raw_dir, "ruwiki-latest-pages-articles.xml.bz2")
        self.docs_path = os.path.join(self.extracted_dir, "docs.jsonl")

    def fetch_raw(self):
        if not os.path.exists(self.dump_path):
            print(f"[INFO] Скачиваем дамп русской Википедии ({WIKI_DUMP_URL})...",
                  file=sys.stderr)
            download_file(WIKI_DUMP_URL, self.dump_path)
        return self.dump_path

    def iter_articles(self):
        """Потоковый разбор bz2-дампа: статьи ns=0, не редиректы.

        Дамп читается через bz2.BZ2File прямо в iterparse --- в распакованном
        виде XML занимает несколько гигабайт.
        """
        root = None
        with bz2.open(self.dump_path, "rb") as dump:
            for event, elem in ET.iterparse(dump, events=("start", "end")):
                if event == "start":
                    if root is None:
                        root = elem
                    continue
                if _local(elem.tag) != "page":
                    continue

                page_id, title, ns, is_redirect = "", "", "", False
                raw_text, timestamp = "", ""
                for child in elem:
                    name = _local(child.tag)
                    if name == "title":
                        title = (child.text or "").strip()
                    elif name == "id":
                        page_id = (child.text or "").strip()
                    elif name == "ns":
                        ns = (child.text or "").strip()
                    elif name == "redirect":
                        is_redirect = True
                    elif name == "revision":
                        for rev_child in child:
                            rname = _local(rev_child.tag)
                            if rname == "text":
                                raw_text = rev_child.text or ""
                            elif rname == "timestamp":
                                timestamp = (rev_child.text or "").strip()

                if ns == "0" and not is_redirect and title and raw_text:
                    yield {"external_id": page_id, "title": title,
                           "raw_text": raw_text, "timestamp": timestamp}

                elem.clear()
                root.clear()

    def run(self, target=TARGET_DOCS):
        self.fetch_raw()

        stats = StackExchangeFetcher._empty_stats()
        stats["raw_file_bytes"] = os.path.getsize(self.dump_path)

        print(f"[INFO] Извлекаем статьи из дампа Википедии (цель: {target})...",
              file=sys.stderr)

        with open(self.docs_path, "w", encoding="utf-8") as out:
            doc_id = 0
            for article in self.iter_articles():
                text = clean_wikitext(article["raw_text"])
                if len(text) < MIN_TEXT_CHARS:
                    continue

                doc_id += 1
                doc = {
                    "id": doc_id,
                    "external_id": article["external_id"],
                    "source": self.SOURCE,
                    "title": article["title"],
                    "text": text,
                    "meta": {
                        "url": f"https://ru.wikipedia.org/wiki/{article['title']}",
                        "timestamp": article["timestamp"],
                        "raw_length_bytes": len(article["raw_text"].encode("utf-8")),
                        "language": "ru",
                    },
                }
                out.write(json.dumps(doc, ensure_ascii=False) + "\n")
                StackExchangeFetcher._accumulate(stats, doc)

                if doc_id % 1000 == 0:
                    print(f"[INFO] Википедия: {doc_id}/{target} документов",
                          file=sys.stderr)
                if doc_id >= target:
                    break

        stats["jsonl_bytes"] = os.path.getsize(self.docs_path)
        StackExchangeFetcher._finalize(stats)
        print(f"[INFO] Википедия: готово, {stats['documents']} документов",
              file=sys.stderr)
        return stats


# ---------------------------------------------------------------------------
# Точка входа
# ---------------------------------------------------------------------------

def main():
    fetchers = [
        ("stackexchange", StackExchangeFetcher()),
        ("wiki", WikiFetcher()),
    ]

    corpus_stats = {}
    for name, fetcher in fetchers:
        try:
            corpus_stats[name] = fetcher.run()
        except KeyboardInterrupt:
            print(f"\n[INFO] Прервано пользователем ({name})", file=sys.stderr)
            break
        except Exception as e:
            print(f"[ERROR] Критическая ошибка ({name}): {e}", file=sys.stderr)
            import traceback
            traceback.print_exc()

    analysis_dir = os.path.join(CORPUS_ROOT, "analysis")
    os.makedirs(analysis_dir, exist_ok=True)
    stats_path = os.path.join(analysis_dir, "corpus_stats.json")
    with open(stats_path, "w", encoding="utf-8") as f:
        json.dump(corpus_stats, f, indent=2, ensure_ascii=False)
    print(f"[INFO] Статистика корпуса: {stats_path}", file=sys.stderr)


if __name__ == "__main__":
    main()
