"""Fetch only public academic notices. Retain last good snapshot per school on failure."""
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import json, re, time, datetime
from urllib.parse import urljoin,urlsplit
from bs4 import BeautifulSoup
import requests

out=Path(__file__).resolve().parents[1]/'build/live'
out.mkdir(parents=True,exist_ok=True)
schools={'jlu':('吉林大学','本科生院','/'),'sjtu':('上海交通大学','教务处','/'),'neepu':('东北电力大学','教务处','/tzgg.htm')}

def fetch(url):
    r=requests.get(url,timeout=(7,12),allow_redirects=False)
    if r.status_code!=200: raise ValueError('HTTP '+str(r.status_code))
    return BeautifulSoup(r.content,'html.parser',from_encoding='utf-8')

def date(text):
    for match in re.findall(r'(20\d\d)[年./-](\d{1,2})[月./-](\d{1,2})',text):
        try: return datetime.date(*map(int,match)).isoformat()
        except ValueError: pass
    return ''

def run(code):
    school,source,path=schools[code]
    host=f'jwc.{code}.edu.cn'
    root=f'https://{host}{path}'
    rows=[];errors=[];seen=set()
    try:
        page=fetch(root)
        for a in page.select('a[href]'):
            url=urljoin(root,a['href'])
            if not re.fullmatch(r'https://'+re.escape(host)+r'/info/\d+/\d+\.htm',url) or url in seen: continue
            title=(a.get('title') or a.get_text(strip=True)).strip()
            if not re.search('考试|报名|选课|竞赛|缴费|重修|校内选拔|评教',title): continue
            seen.add(url)
            stamp=date((a.find_parent('li') or a.parent.parent).get_text(' ',strip=True))
            time.sleep(3)
            try:
                article=fetch(url)
                content=article.select_one('#vsb_content,.v_news_content,.v_news_content_new,.wp_articlecontent,.article-content,.content-info')
                if not content: raise ValueError('missing article')
                body=content.get_text('\n',strip=True)
                if len(body)<35: raise ValueError('empty article')
                rows.append(dict(school=school,source=source,title=title,url=url,date=stamp,body=body))
            except Exception as e: errors.append([url,str(e)[:230]])
            if len(rows)>=5 or len(seen)>=7: break
    except Exception as e: errors.append([root,str(e)[:230]])
    if rows:
        tmp=out/(code+'.tmp')
        tmp.write_text(json.dumps(rows,ensure_ascii=False,indent=2),encoding='utf8')
        tmp.replace(out/(code+'.json'))
    report=dict(school=school,at=datetime.datetime.now().astimezone().isoformat(),urls=[n['url'] for n in rows],errors=errors)
    (out/(code+'-status.json')).write_text(json.dumps(report,ensure_ascii=False,indent=2),encoding='utf8')
    print(code,len(rows),len(errors),flush=True)
    return len(rows)

if __name__=='__main__':
    with ThreadPoolExecutor(max_workers=3) as pool:
        counts=list(pool.map(run,schools))
    if not all(counts): raise SystemExit(1)
