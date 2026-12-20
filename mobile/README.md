# CampusPulse 手机端与多校通知

2026-12-20 本机验证。打开 build/CampusPulse-mobile.html 可以离线看通知、收藏、搜索及导出 ICS。将该文件传到手机后，用允许本地 HTML 执行 JavaScript 的浏览器打开。文件预览器可能不支持脚本或持久存储。缓存正文由网页抽取，表格、附件、时间与适用对象请看官网原文。

## 从源码启动

在仓库根目录使用 Python 3.10 或更高版本执行 `python mobile/build.py`，然后打开 `build/CampusPulse-mobile.html`。首次构建使用随附的 7 条公开通知摘要。下表记录本地采集的验证结果，仓库不包含本地数据库和抓取的整篇正文。需要补充数据时，先安装 `python -m pip install requests beautifulsoup4`，再运行下方更新脚本。Windows 用户可通过 `-QtBin` 指定 Qt bin 目录。

## 数据范围

| 高校 | 桌面官网列表 | 手机端去重后 | 手机端内容 |
|---|---:|---:|---|
| 上海交通大学 | 27 | 27 | 24 条正文，3 条仅标题 |
| 南京邮电大学 | 14 | 14 | 13 条正文，1 条需查看原文 PDF |
| 东北大学 | 14 | 14 | 14 条正文 |
| 吉林大学 | 10 | 13 | 13 条正文，含额外教学通知 |
| 东北电力大学 | 0 | 2 | 官网单独核对的摘要，桌面本轮 DNS 失败 |

四个新增配置在 configs/schools，分别按学校公开栏目验证列表与首条正文。build/live/*-proof.json 是桌面结果。其他正文由 Python 读取，按官网链接去重。未能直连长春理工大学，未加入数据。不承诺全校覆盖。原有预览程序的四个学校快捷方式各用自己的本地数据副本。

## 提醒与更新

- build/mobile 是静态站点包。开发机在项目根运行 `py -m http.server 8765 --bind 127.0.0.1 --directory build/mobile`，浏览器打开 http://127.0.0.1:8765/。手机安装网页应用需由可信 HTTPS 站点提供，未发布。直接打开单文件不请求系统通知权限。
- 页面打开时检查个人计划。更新站点后再次加载，按已见链接识别新增通知。允许通知时调用浏览器通知接口。没有服务端推送或后台轮询。离开页面请导出 ICS 到系统日历。浏览器权限、系统投递和手机锁屏需分别验证。
- 运行 mobile/update.ps1 会调用 Release 版逐校更新独立验证库，读公开正文并重新生成静态文件。部分学校失败仍保留已有缓存并以非零状态结束。不会修改日常数据库。单独运行 `py -X utf8 mobile/build.py` 可离线重建。可选采集脚本为 mobile/refresh.py、tools/schools_north.py、tools/schools_other.py。Python 依赖 requests 与 beautifulsoup4。
- `py -X utf8 mobile/test_mobile.py` 使用 Playwright Chromium，可用 CP_CHROME 指定浏览器路径。测试覆盖 320、390、430 像素宽度、筛选、阅读、收藏、断网重开、模拟新增通知、到点提示去重、取消、ICS 时间和离线文件。真实手机尚未验证。桌面静音提醒探针见 build/live/reminder/reminder-native.json。
