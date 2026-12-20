#!/usr/bin/env python3
"""Live public notice collector for Jilin University (JLU) and Changchun University of Science and Technology (CUST).

Fetches only public official university web pages, preserves official URLs,
extracts verified YYYY-MM-DD publication dates (or "" when unavailable), and
writes up to 5 notices per school to build/live/north.json.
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
from pathlib import Path
from urllib.parse import urljoin, urlparse

MAX_PER_SCHOOL = 5
TIMEOUT_SECONDS = 8
USER_AGENT = (
    "Mozilla/5.0 (Windows NT 10.0; Win64; x64) "
    "AppleWebKit/537.36 (KHTML, like Gecko) Chrome/130.0.0.0 Safari/537.36"
)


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
        charset = resp.headers.get_content_charset() or "utf-8"
        try:
            return raw.decode(charset, errors="replace")
        except LookupError:
            return raw.decode("utf-8", errors="replace")


def validate_iso_date(value: str) -> str:
    value = value.strip()
    if not re.fullmatch(r"\d{4}-\d{2}-\d{2}", value):
        return ""
    try:
        dt.date.fromisoformat(value)
        return value
    except ValueError:
        return ""


def strip_html_to_text(fragment: str) -> str:
    fragment = re.sub(r"<(script|style|noscript)[^>]*>.*?</\1>", " ", fragment, flags=re.S | re.I)
    fragment = re.sub(r"</(p|div|li|tr|h[1-6]|br)\s*>", "\n", fragment, flags=re.I)
    fragment = re.sub(r"<br\s*/?>", "\n", fragment, flags=re.I)
    fragment = re.sub(r"<[^>]+>", "", fragment)
    text = htmllib.unescape(fragment)
    lines = [re.sub(r"[ \t\u3000]+", " ", line).strip() for line in text.splitlines()]
    cleaned = "\n".join(line for line in lines if line)
    return cleaned.strip()


def extract_vsb_body(page_html: str) -> str:
    for pattern in (
        r'<div[^>]+class="[^"]*v_news_content[^"]*"[^>]*>(.*?)</div>\s*(?:</div>|<div[^>]+id="div_vote_id")',
        r'<div[^>]+id="vsb_content[^"]*"[^>]*>(.*?)</div>\s*</div>',
        r'<div[^>]+class="[^"]*v_news_content[^"]*"[^>]*>(.*?)</div>',
    ):
        match = re.search(pattern, page_html, flags=re.S | re.I)
        if match:
            text = strip_html_to_text(match.group(1))
            if len(text) >= 20:
                return text
    return ""


def extract_publish_date(page_html: str) -> str:
    for pattern in (
        r"(?:发布时间|发布日期|发表时间|日\s*期)[：:\s]*(\d{4}-\d{2}-\d{2})",
        r"(\d{4})年(\d{1,2})月(\d{1,2})日",
    ):
        match = re.search(pattern, page_html)
        if not match:
            continue
        if match.lastindex == 1:
            valid = validate_iso_date(match.group(1))
        else:
            valid = validate_iso_date(
                f"{int(match.group(1)):04d}-{int(match.group(2)):02d}-{int(match.group(3)):02d}"
            )
        if valid:
            return valid
    return ""


def extract_title(page_html: str, fallback: str, site_suffixes: tuple[str, ...]) -> str:
    for pattern in (
        r"<h[1-4][^>]*class=\"[^\"]*(?:title|bt|nr|art)[^\"]*\"[^>]*>(.*?)</h[1-4]>",
        r"<h4[^>]*>(.*?)</h4>",
        r"<title[^>]*>(.*?)</title>",
    ):
        match = re.search(pattern, page_html, flags=re.S | re.I)
        if not match:
            continue
        candidate = re.sub(r"\s+", " ", strip_html_to_text(match.group(1))).strip()
        for suffix in site_suffixes:
            if candidate.endswith(suffix):
                candidate = candidate[: -len(suffix)].strip(" -–—|_")
        if len(candidate) >= 6:
            return candidate
    return fallback.strip()


def collect_jlu(limit: int = MAX_PER_SCHOOL) -> list[dict[str, str]]:
    entry_url = "https://jwc.jlu.edu.cn/"
    school = "吉林大学"
    source = "吉林大学本科生院"
    try:
        index_html = fetch_html(entry_url)
    except Exception as exc:
        print(f"[WARN] {school} 入口访问失败 ({entry_url}): {exc}", file=sys.stderr)
        return []

    candidates: list[tuple[int, str, str, str]] = []
    seen_urls: set[str] = set()
    for href, col_id, raw_text in re.findall(
        r'<a[^>]+href=["\']([^"\']*info/(\d+)/\d+\.htm)["\'][^>]*>(.*?)</a>',
        index_html,
        flags=re.S | re.I,
    ):
        full_url = urljoin(entry_url, href)
        parsed = urlparse(full_url)
        if parsed.scheme not in ("http", "https") or not parsed.netloc.endswith("jlu.edu.cn"):
            continue
        if full_url in seen_urls:
            continue
        seen_urls.add(full_url)
        anchor = re.sub(r"\s+", " ", strip_html_to_text(raw_text)).strip()
        anchor = re.sub(r"^\d{1,2}\s+\d{4}-\d{2}\s+", "", anchor).strip()
        # Prioritize notice & exam columns (1050=通知公告, 1403=考试安排/重修通知) over 1049 news.
        if col_id == "1403":
            priority, col_source = 0, "吉林大学本科生院·考试安排"
        elif col_id == "1050":
            priority, col_source = 1, "吉林大学本科生院·通知公告"
        else:
            priority, col_source = 2, source
        candidates.append((priority, full_url, anchor, col_source))

    # Interleave top notices from 1403 (exam/retake) and 1050 (general notices) for rich coverage.
    exam_list = [c for c in candidates if c[0] == 0]
    notice_list = [c for c in candidates if c[0] == 1]
    other_list = [c for c in candidates if c[0] == 2]
    ordered = exam_list[:3] + notice_list[:3] + exam_list[3:] + notice_list[3:] + other_list

    results: list[dict[str, str]] = []
    for _, url, anchor, col_source in ordered:
        if len(results) >= limit:
            break
        try:
            detail_html = fetch_html(url)
        except Exception as exc:
            print(f"[WARN] {school} 正文访问失败 ({url}): {exc}", file=sys.stderr)
            continue
        body = extract_vsb_body(detail_html)
        if not body:
            continue
        title = extract_title(detail_html, anchor, ("-吉林大学本科生院", "吉林大学本科生院"))
        pub_date = extract_publish_date(detail_html)
        results.append(
            {
                "school": school,
                "title": title,
                "url": url,
                "date": pub_date,
                "source": col_source,
                "body": body,
            }
        )
    return results


def collect_cust(limit: int = MAX_PER_SCHOOL) -> list[dict[str, str]]:
    school = "长春理工大学"
    entries = (
        ("https://www.cust.edu.cn/index/tzgg1.htm", "长春理工大学官网通知公告"),
        ("https://jwc.cust.edu.cn/", "长春理工大学教务处"),
    )
    results: list[dict[str, str]] = []
    seen_urls: set[str] = set()

    for entry_url, source in entries:
        if len(results) >= limit:
            break
        try:
            index_html = fetch_html(entry_url)
        except Exception as exc:
            print(f"[WARN] {school} 入口访问失败 ({entry_url}): {exc}", file=sys.stderr)
            continue

        for href, raw_text in re.findall(
            r'<a[^>]+href=["\']([^"\']+(?:info/\d+/\d+|\d+)\.htm)["\'][^>]*>(.*?)</a>',
            index_html,
            flags=re.S | re.I,
        ):
            if len(results) >= limit:
                break
            full_url = urljoin(entry_url, href)
            parsed = urlparse(full_url)
            if parsed.scheme not in ("http", "https") or not parsed.netloc.endswith("cust.edu.cn"):
                continue
            if full_url in seen_urls:
                continue
            seen_urls.add(full_url)
            anchor = re.sub(r"\s+", " ", strip_html_to_text(raw_text)).strip()
            if len(anchor) < 6:
                continue
            try:
                detail_html = fetch_html(full_url)
            except Exception as exc:
                print(f"[WARN] {school} 正文访问失败 ({full_url}): {exc}", file=sys.stderr)
                continue
            body = extract_vsb_body(detail_html)
            if not body:
                continue
            title = extract_title(
                detail_html,
                anchor,
                ("-长春理工大学", "-长春理工大学教务处", "长春理工大学"),
            )
            pub_date = extract_publish_date(detail_html)
            results.append(
                {
                    "school": school,
                    "title": title,
                    "url": full_url,
                    "date": pub_date,
                    "source": source,
                    "body": body,
                }
            )
    return results


def main() -> int:
    repo_root = Path(__file__).resolve().parent.parent
    out_path = repo_root / "build" / "live" / "north.json"
    out_path.parent.mkdir(parents=True, exist_ok=True)

    notices: list[dict[str, str]] = []
    jlu_notices = collect_jlu(MAX_PER_SCHOOL)
    cust_notices = collect_cust(MAX_PER_SCHOOL)
    notices.extend(jlu_notices)
    notices.extend(cust_notices)

    out_path.write_text(json.dumps(notices, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print(
        f"Wrote {len(notices)} notices to {out_path} "
        f"(吉林大学={len(jlu_notices)}, 长春理工大学={len(cust_notices)})"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
