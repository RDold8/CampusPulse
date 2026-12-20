"""Build a self-contained mobile file plus installable static app from local public notices."""
import datetime as dt
import sqlite3
import json, re, shutil, hashlib
from pathlib import Path
from urllib.parse import urlsplit
here=Path(__file__).resolve().parent
base=here.parent
live=base/'build/live'
dst=base/'build/mobile'
dst.mkdir(exist_ok=True,parents=True)
items={}
for file in [here/'verified.json',*(live/(k+'.json') for k in ['neepu','jlu','sjtu','north','other']),*sorted(live.glob('*-details.json'))]:
    if not file.exists():continue
    for raw in json.loads(file.read_text(encoding='utf-8-sig')):
        n={k:(raw.get(k) or '').strip() for k in ['school','source','title','body','url','date','tag','kind']}
        u=urlsplit(n['url'])
        if u.hostname=='jwc.jlu.edu.cn' and u.path.startswith('/info/1049/'):continue
        if not (u.scheme in ('https','http') and (u.hostname or '').endswith('.edu.cn') and not u.username and n['school'] and n['title']):continue
        m=re.match(r'^(\d\d)(20\d\d-\d\d)(?=关于)',n['title'])
        if m:
            n['date']=m[2]+'-'+m[1]
            n['title']=n['title'][m.end():]
        if n['date']:dt.date.fromisoformat(n['date'])
        n['body']=re.sub(r'\s*\n\s*','\n',n['body'])
        n['body']=re.sub(r'(?<![。！？：；])\n(?![一二三四五六七八九十]+、)','',n['body'])
        old=items.get(n['url'])
        if old and not old['kind'].endswith('摘要'):continue
        if old and old['school']==n['school']:
            n['title']=old['title']
            n['date']=n['date'] or old['date']
        n['kind']=n['kind'] or ('缓存正文' if n['body'] else '仅标题')
        n['tag']=n['tag'] or next((label for label,pattern in [('考试','考试|考生|重修'),('竞赛','竞赛|大赛'),('选课','选课'),('报名','报名|申报'),('评教','评教')] if re.search(pattern,n['title'])),'综合')
        items[n['url']]=n
for code in ['jlu','sjtu','neu','njupt','neepu']:
    db=live/(code+'.sqlite')
    if not db.exists():continue
    cfg=json.loads((base/'configs/schools'/('neepu.example.json' if code=='neepu' else code+'.json')).read_text(encoding='utf8'))
    con=sqlite3.connect(db.as_uri()+'?mode=ro',uri=True)
    try:
        for url,title,date,source,body in con.execute('SELECT url,title,published_date,source_name,body FROM notices WHERE school_id=?',(cfg['school']['key'],)):
            if urlsplit(url).hostname not in {h for source_cfg in cfg['sources'] for h in source_cfg['allowed_hosts']} or urlsplit(url).scheme!='https':continue
            if url in items and (not body or items[url]['body']):continue
            tag=next((label for label,pattern in [('考试','考试|考生|重修'),('竞赛','竞赛|大赛'),('选课','选课'),('报名','报名|申报'),('评教','评教')] if re.search(pattern,title)),'综合')
            items[url]=dict(school=cfg['school']['name'],title=title,date=date,source=source,body=body,url=url,kind='缓存正文' if body else '仅标题',tag=tag)
    finally:con.close()
for n in items.values():
    if n['url']=='https://jwc.njupt.edu.cn/2026/1215/c1594a313694/page.htm' and not n['body']:
        n['kind']='原文含 PDF'
rows=sorted(items.values(),key=lambda n:n['date'],reverse=True)
payload=json.dumps(rows,ensure_ascii=False).replace('<',r'\u003c')
html=(here/'index.html').read_text(encoding='utf8').replace('>[]</script>','>'+payload+'</script>')
assert payload in html
(dst/'index.html').write_text(html,encoding='utf8')
(dst.parent/'CampusPulse-mobile.html').write_text(html.replace('<link rel="manifest" href="app.webmanifest">',''),encoding='utf8')
shutil.copyfile(base/'assets/icons/campuspulse-256.png',dst/'icon.png')
(dst/'app.webmanifest').write_text(json.dumps(dict(name='CampusPulse 校园通知',short_name='CampusPulse',start_url='./',display='standalone',theme_color='#153fba',background_color='#f1f4fa',icons=[dict(src='icon.png',sizes='256x256',type='image/png')])),encoding='utf8')
(dst/'sw.js').write_text("const cache='cp-"+hashlib.sha256(html.encode()).hexdigest()[:16]+"';\n"+(here/'sw.js').read_text(encoding='utf8'),encoding='utf8')
from collections import Counter
print(Counter(n['school'] for n in rows),Counter(n['kind'] for n in rows))
