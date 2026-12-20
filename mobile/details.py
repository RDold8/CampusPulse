"""Fill missing public notice bodies from the desktop verification snapshots."""
import json,time
from concurrent.futures import ThreadPoolExecutor
from urllib.parse import urlsplit
from refresh import fetch,out
from pathlib import Path

def load(path):
    return json.loads(path.read_text(encoding='utf-8-sig'))

def collect(code):
    host={'jlu':'jwc.jlu.edu.cn','sjtu':'jwc.sjtu.edu.cn','neu':'zdfw.neu.edu.cn','njupt':'jwc.njupt.edu.cn'}[code]
    config=load(out.parents[1]/'configs/schools'/(code+'.json'))
    if not (out/(code+'-proof.json')).exists():
        print(code,'missing desktop proof',flush=True)
        return
    proof=load(out/(code+'-proof.json'))
    path=out/(code+'-details.json')
    rows=load(path) if path.exists() else []
    known={n['url'] for n in rows}
    for name in ['north','other','sjtu','jlu']:
        if (out/(name+'.json')).exists():
            known.update(n['url'] for n in load(out/(name+'.json')) if n.get('body'))
    errors=[]
    for n in proof['notices'][:30]:
        url=n['url']
        if n['body_cached'] or url in known or urlsplit(url).scheme!='https' or urlsplit(url).hostname!=host:continue
        time.sleep(3)
        try:
            page=fetch(url)
            node=page.select_one('.v_news_content,.wp_articlecontent,#vsb_content')
            if not node: raise ValueError('no readable body')
            for br in node.select('br'): br.replace_with('\n')
            for p in node.select('p,tr,li'): p.insert_after('\n')
            body=node.get_text().strip()
            if len(body)<25:raise ValueError('short or attachment only')
            rows.append(dict(url=url,school=config['school']['name'],date=n['published_date'],title=n['title'],source=n['source'],body=body))
            known.add(url)
            tmp=path.with_suffix('.tmp')
            tmp.write_text(json.dumps(rows,ensure_ascii=False),encoding='utf8')
            tmp.replace(path)
        except Exception as e:errors.append([url,str(e)[:140]])
    (out/(code+'-errors.json')).write_text(json.dumps(errors,ensure_ascii=False),encoding='utf8')
    print(code,len(rows),len(errors),flush=True)

if __name__=='__main__':
    with ThreadPoolExecutor(max_workers=4) as pool:list(pool.map(collect,['jlu','sjtu','neu','njupt']))
