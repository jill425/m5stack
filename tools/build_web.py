"""把遊戲的 web/ 網頁壓縮成 src/web_files.h。

PlatformIO 編譯前會自動執行（platformio.ini 的 extra_scripts），不用手動執行。
網頁可以使用 /three.module.min.js（Three.js r170，MIT 授權，見 THREE_LICENSE.txt）。
"""
import gzip
import pathlib

MIME = {".html": "text/html; charset=utf-8", ".js": "text/javascript; charset=utf-8", ".css": "text/css; charset=utf-8"}


def build(project, tools):
    web, target = project / "web", project / "src" / "web_files.h"
    files = [(f.name, MIME[f.suffix], gzip.compress(f.read_bytes(), 9, mtime=0), False)
             for f in sorted(web.iterdir()) if f.suffix in MIME]
    files.append(("three.module.min.js", MIME[".js"], (tools / "three.module.min.js.gz").read_bytes(), True))
    out = ["// 由 tools/build_web.py 自動產生，請勿手改。請修改 web/ 的檔案。\n"
           "// 內含 Three.js r170，MIT License，Copyright (c) 2010-2024 three.js authors\n"
           "#pragma once\n#include <Arduino.h>\n\n"
           "struct WebFile { const char *path, *mime; const uint8_t *data; size_t len; bool cache; };\n\n"]
    table = []
    for i, (name, mime, gz, cache) in enumerate(files):
        rows = "\n".join(",".join(map(str, gz[k:k + 40])) + "," for k in range(0, len(gz), 40))
        out.append(f"// {name}\nstatic const uint8_t WEB_{i}[] PROGMEM = {{\n{rows}\n}};\n\n")
        path = "/" if name == "index.html" else "/" + name
        table.append(f'  {{"{path}", "{mime}", WEB_{i}, sizeof(WEB_{i}), {str(cache).lower()}}},')
    out.append("static const WebFile WEB_FILES[] = {\n" + "\n".join(table) + "\n};\n"
               "static const int WEB_FILE_COUNT = sizeof(WEB_FILES) / sizeof(WEB_FILES[0]);\n")
    text = "".join(out)
    if not target.exists() or target.read_text(encoding="utf-8") != text:   # 沒有修改時不重寫，編譯比較快
        target.write_text(text, encoding="utf-8")
        print(f"web_files.h: {len(files)} 個檔案，{sum(len(f[2]) for f in files):,} bytes")


Import("env")  # noqa: F821  由 PlatformIO 提供
_project = pathlib.Path(env.subst("$PROJECT_DIR"))  # noqa: F821
build(_project, _project.parent.parent / "tools")
