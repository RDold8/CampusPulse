#!/usr/bin/env python3
"""Live public official notice collector for two non-Jilin universities:
1. Nanjing University of Posts and Telecommunications (NJUPT, Jiangsu) - Academic Affairs Office
2. Northeastern University (NEU, Liaoning) - Student Guidance & Financial Aid Center

Fetches only public official .edu.cn web pages, preserves official URLs,
extracts verified YYYY-MM-DD publication dates (or "" when unavailable, never
guessed from URLs), extracts clean plain-text article bodies, and writes up to
5 notices per school to build/live/other.json.
"""

from __future__ import annotations

import datetime as dt
import html as htmllib
import json
import re
import ssl
import sys
import urllib.error
import urllib.request
from html.parser import HTMLParser
from pathlib import Path
from urllib.parse import urljoin, urlparse

MAX_PER_SCHOOL = 5
TIMEOUT_SECONDS = 12
USER_AGENT = (
    "Mozilla/5.0 (Windows NT 10.0; Win64; x64) "
    "AppleWebKit/537.36 (KHTML, like Gecko) Chrome/130.0.0.0 Safari/537.36"
)

SCHOOL_TARGETS = [
    {
        "school": "南京邮电大学",
        "source": "教务处通知公告",
        "list_url": "https://jwc.njupt.edu.cn/1594/list.htm",
        "allowed_host": "jwc.njupt.edu.cn",
    },
    {
        "school": "东北大学",
        "source": "学生指导服务中心通知公告",
        "list_url": "https://zdfw.neu.edu.cn/2890/list.htm",
        "allowed_host": "zdfw.neu.edu.cn",
    },
]

BLOCK_TAGS = {
    "p",
    "div",
    "br",
    "li",
    "tr",
    "h1",
    "h2",
    "h3",
    "h4",
    "h5",
    "h6",
    "section",
    "article",
    "table",
}
SKIP_TAGS = {"script", "style", "noscript", "svg"}


class PlainTextExtractor(HTMLParser):
    """Converts an HTML fragment into clean, readable plain text."""

    def __init__(self) -> None:
        super().__init__(convert_charrefs=True)
        self._chunks: list[str] = []
        self._skip_depth = 0

    def handle_starttag(self, tag: str, attrs: list[tuple[str, str | None]]) -> None:
        t = tag.lower()
        if t in SKIP_TAGS:
            self._skip_depth += 1
            return
        if self._skip_depth == 0 and t in BLOCK_TAGS:
            self._chunks.append("\n")
        elif self._skip_depth == 0 and t in {"td", "th"}:
            self._chunks.append("\t")

    def handle_endtag(self, tag: str) -> None:
        t = tag.lower()
        if t in SKIP_TAGS and self._skip_depth > 0:
            self._skip_depth -= 1
            return
        if self._skip_depth == 0 and t in BLOCK_TAGS:
            self._chunks.append("\n")

    def handle_data(self, data: str) -> None:
        if self._skip_depth == 0 and data:
            self._chunks.append(data)

    def get_text(self) -> str:
        raw = htmllib.unescape("".join(self._chunks))
        raw = raw.replace("\r\n", "\n").replace("\r", "\n").replace("\u00a0", " ")
        lines: list[str] = []
        for line in raw.split("\n"):
            cleaned = re.sub(r"[ \t\f\v]+", " ", line).strip()
            if cleaned:
                lines.append(cleaned)
        return "\n".join(lines)


def html_to_plain_text(fragment: str) -> str:
    parser = PlainTextExtractor()
    parser.feed(fragment)
    parser.close()
    return parser.get_text()


def make_ssl_context() -> ssl.SSLContext:
    ctx = ssl.create_default_context()
    ctx.options |= getattr(ssl, "OP_LEGACY_SERVER_CONNECT", 0x4)
    return ctx


def fetch_html(url: str) -> str:
    req = urllib.request.Request(
        url,
        headers={
            "User-Agent": USER_AGENT,
            "Accept": "text/html,application/xhtml+xml,application/xml;q=0.9,*/*;q=0.8",
            "Accept-Language": "zh-CN,zh;q=0.9",
        },
    )
    with urllib.request.urlopen(req, timeout=TIMEOUT_SECONDS, context=make_ssl_context()) as resp:
        raw = resp.read()
        charset = resp.headers.get_content_charset()
        if not charset:
            m = re.search(rb"charset=[\"']?([A-Za-z0-9_-]+)", raw[:4096], re.I)
            charset = m.group(1).decode("ascii", errors="ignore") if m else "utf-8"
        try:
            return raw.decode(charset, errors="replace")
        except LookupError:
            return raw.decode("utf-8", errors="replace")


def validate_iso_date(value: str) -> str:
    value = value.strip()
    m = re.search(r"(20\d{2})[-年/.](\d{1,2})[-月/.](\d{1,2})", value)
    if not m:
        return ""
    iso = f"{int(m.group(1)):04d}-{int(m.group(2)):02d}-{int(m.group(3)):02d}"
    try:
        dt.date.fromisoformat(iso)
        return iso
    except ValueError:
        return ""


def extract_div_by_class(doc: str, class_token: str) -> str:
    """Extracts balanced inner HTML of the first element whose class contains class_token."""
    pattern = re.compile(
        rf"<(div|article|section)\b[^>]*\bclass=[\"'][^\"']*\b{re.escape(class_token)}\b[^\"']*[\"'][^>]*>",
        re.I,
    )
    m = pattern.search(doc)
    if not m:
        return ""
    tag_name = m.group(1).lower()
    open_re = re.compile(rf"<{tag_name}\b[^>]*>", re.I)
    close_re = re.compile(rf"</{tag_name}\s*>", re.I)
    token_re = re.compile(rf"</?{tag_name}\b[^>]*>", re.I)
    depth = 1
    pos = m.end()
    for tok in token_re.finditer(doc, pos):
        text = tok.group(0)
        if close_re.fullmatch(text):
            depth -= 1
            if depth == 0:
                return doc[m.end() : tok.start()]
        elif open_re.fullmatch(text) and not text.endswith("/>"):
            depth += 1
    return doc[m.end() :]


def parse_list_candidates(list_html: str, list_url: str, allowed_host: str) -> list[dict[str, str]]:
    """Extracts candidate official article links from a WebPlus notice list page."""
    candidates: list[dict[str, str]] = []
    seen_urls: set[str] = set()

    link_re = re.compile(
        r"<a\b([^>]*\bhref=[\"']([^\"']*page\.htm)[\"'][^>]*)>(.*?)</a>",
        re.I | re.S,
    )
    for idx, match in enumerate(link_re.finditer(list_html)):
        attrs_raw, href, inner_html = match.group(1), match.group(2), match.group(3)
        full_url = urljoin(list_url, htmllib.unescape(href).strip())
        parsed = urlparse(full_url)
        if parsed.scheme not in {"https", "http"} or parsed.hostname != allowed_host:
            continue
        if full_url in seen_urls:
            continue

        title_attr_m = re.search(r"\btitle=[\"']([^\"']+)[\"']", attrs_raw, re.I)
        title_span_m = re.search(
            r"class=[\"'][^\"']*news_title[^\"']*[\"'][^>]*>(.*?)</",
            inner_html,
            re.I | re.S,
        )
        if title_attr_m:
            raw_title = html_to_plain_text(title_attr_m.group(1))
        elif title_span_m:
            raw_title = html_to_plain_text(title_span_m.group(1))
        else:
            raw_title = html_to_plain_text(inner_html)
            raw_title = re.sub(r"\s*20\d{2}-\d{2}-\d{2}\s*$", "", raw_title).strip()

        raw_title = " ".join(raw_title.split())
        if not raw_title or raw_title in {"更多", "更多>>", "详情"}:
            continue

        # Look for an explicit date in the surrounding list item container (never from URL)
        window_start = max(0, match.start() - 100)
        window_end = min(len(list_html), match.end() + 220)
        snippet = re.sub(r"href=[\"'][^\"']+[\"']", "", list_html[window_start:window_end])
        date_m = re.search(r"20\d{2}-\d{2}-\d{2}", snippet)
        list_date = validate_iso_date(date_m.group(0)) if date_m else ""

        seen_urls.add(full_url)
        candidates.append(
            {
                "url": full_url,
                "list_title": raw_title,
                "list_date": list_date,
                "order": str(idx),
            }
        )

    # Prefer newest verified dates first while preserving list order on ties
    candidates.sort(
        key=lambda item: (
            item["list_date"] != "",
            item["list_date"],
            -int(item["order"]),
        ),
        reverse=True,
    )
    return candidates


def parse_detail_page(detail_html: str, fallback_title: str, fallback_date: str) -> tuple[str, str, str]:
    title = ""
    for pat in (
        r"class=[\"'][^\"']*arti_title[^\"']*[\"'][^>]*>(.*?)</(?:h[1-6]|div|span|p)>",
        r"class=[\"'][^\"']*article[_-]?title[^\"']*[\"'][^>]*>(.*?)</(?:h[1-6]|div|span|p)>",
    ):
        m = re.search(pat, detail_html, re.I | re.S)
        if m:
            candidate = " ".join(html_to_plain_text(m.group(1)).split())
            if candidate:
                title = candidate
                break
    if not title:
        title = fallback_title

    pub_date = ""
    for pat in (
        r"class=[\"'][^\"']*arti_update[^\"']*[\"'][^>]*>(.*?)</(?:span|div|p)>",
        r"发布(?:时间|日期)[：:\s]*(20\d{2}[-年/.]\d{1,2}[-月/.]\d{1,2})",
    ):
        m = re.search(pat, detail_html, re.I | re.S)
        if m:
            pub_date = validate_iso_date(html_to_plain_text(m.group(1)))
            if pub_date:
                break
    if not pub_date:
        pub_date = fallback_date

    body_html = ""
    for cls in ("wp_articlecontent", "v_news_content", "arti_content", "entry"):
        body_html = extract_div_by_class(detail_html, cls)
        if body_html and html_to_plain_text(body_html):
            break

    body_text = html_to_plain_text(body_html) if body_html else ""
    return title, pub_date, body_text


def collect_school(target: dict[str, str]) -> list[dict[str, str]]:
    list_html = fetch_html(target["list_url"])
    candidates = parse_list_candidates(list_html, target["list_url"], target["allowed_host"])

    collected: list[dict[str, str]] = []
    for cand in candidates:
        if len(collected) >= MAX_PER_SCHOOL:
            break
        try:
            detail_html = fetch_html(cand["url"])
        except (urllib.error.URLError, TimeoutError, OSError) as exc:
            print(f"[WARN] Skip unreachable detail {cand['url']}: {exc}", file=sys.stderr)
            continue

        title, pub_date, body = parse_detail_page(
            detail_html,
            fallback_title=cand["list_title"],
            fallback_date=cand["list_date"],
        )
        if not title or not body:
            continue

        collected.append(
            {
                "school": target["school"],
                "title": title,
                "url": cand["url"],
                "date": pub_date,
                "source": target["source"],
                "body": body,
            }
        )
    return collected


def main() -> int:
    repo_root = Path(__file__).resolve().parent.parent
    out_path = repo_root / "build" / "live" / "other.json"
    out_path.parent.mkdir(parents=True, exist_ok=True)

    all_notices: list[dict[str, str]] = []
    for target in SCHOOL_TARGETS:
        items = collect_school(target)
        print(f"[OK] {target['school']} ({target['source']}): {len(items)} notices")
        all_notices.extend(items)

    out_path.write_text(
        json.dumps(all_notices, ensure_ascii=False, indent=2) + "\n",
        encoding="utf-8",
    )
    print(f"[DONE] Wrote {len(all_notices)} notices -> {out_path}")
    return 0 if all_notices else 1


if __name__ == "__main__":
    raise SystemExit(main())
