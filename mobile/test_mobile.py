from pathlib import Path
from playwright.sync_api import sync_playwright
import http.server,threading,functools,os
root=Path(__file__).resolve().parents[1]/'build'
server=http.server.ThreadingHTTPServer(('127.0.0.1',0),functools.partial(http.server.SimpleHTTPRequestHandler,directory=str(root/'mobile')))
threading.Thread(target=server.serve_forever,daemon=True).start()
with sync_playwright() as p:
    browser=p.chromium.launch(executable_path=os.getenv('CP_CHROME'))
    context=browser.new_context(is_mobile=True,has_touch=True,viewport=dict(width=390,height=844),timezone_id='Asia/Shanghai')
    page=context.new_page()
    page.set_default_timeout(4000)
    errors=[]
    page.on('pageerror',lambda e:errors.append(str(e)))
    page.goto('http://127.0.0.1:%s/'%server.server_port)
    assert not errors,errors
    page.evaluate("navigator.serviceWorker.ready.then(()=>true)")
    context.grant_permissions(['notifications'],origin='http://127.0.0.1:%s'%server.server_port)
    page.click('#alerts')
    page.wait_for_function('state.notify===true')
    page.click('#msg button')
    page.evaluate("state.known=state.known.slice(1);save()")
    page.reload()
    assert '新增 1 条通知' in page.inner_text('#msg')
    page.wait_for_function('async()=> (await (await navigator.serviceWorker.ready).getNotifications()).length>0')
    page.evaluate('async()=> (await (await navigator.serviceWorker.ready).getNotifications()).forEach(n=>n.close())')
    page.click('#msg button')
    page.click('#alerts')
    page.screenshot(path=root/'mobile-home.png')
    for width in [320,390,430]:
        page.set_viewport_size(dict(width=width,height=844))
        assert page.evaluate('document.documentElement.scrollWidth<=innerWidth')
    page.set_viewport_size(dict(width=390,height=844))
    page.select_option('#school',label='吉林大学')
    page.fill('#query','工程制图 重修')
    assert page.locator('article').count()>=2
    page.locator('article button').first.click()
    assert 'jwc.jlu.edu.cn' in page.get_attribute('#original','href')
    page.screenshot(path=root/'mobile-article.png')
    page.click('#star')
    page.fill('#when','2035-03-01T09:00')
    page.click('#plan .action')
    with page.expect_download() as download:page.click('#ics')
    cal=Path(download.value.path()).read_text(encoding='utf8').replace('\n ','')
    assert 'DTSTART:20350301T010000Z' in cal and 'BEGIN:VALARM' in cal
    page.screenshot(path=root/'mobile-detail.png')
    page.click('#close')
    context.set_offline(True)
    page.reload()
    page.locator('nav button').nth(1).click()
    assert page.locator('article').count()==1
    page.locator('nav button').nth(2).click()
    assert page.locator('article').count()==1
    page.evaluate("Date.now=()=>Date.parse('2035-03-01T01:00:01Z');tick()")
    assert '提醒时间到了' in page.inner_text('#msg')
    page.click('#msg button');page.evaluate('tick()')
    assert not page.inner_text('#msg')
    page.click('article button');page.click('#remove');page.click('#close')
    assert not page.locator('article').count()
    page.goto((root/'CampusPulse-mobile.html').as_uri())
    assert page.locator('article').count()>=7
    assert not errors,errors
    print('mobile ok',page.locator('article').count())
    browser.close()
server.shutdown()
