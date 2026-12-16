#!/usr/bin/env python3
"""Checks that every text in the panel exists in each app/idiomas/*.json, and that
no translation is left over. usage: translations.py"""
import ast
import json
import re
import sys
from pathlib import Path

APP = Path(__file__).resolve().parent.parent / "app"
usados = set()
for f in (APP / "qml").glob("*.qml"):
    usados |= {ast.literal_eval(t) for t in re.findall(r'qsTr\(("(?:[^"\\]|\\.)*")\)', f.read_text("utf-8"))}
for f in (APP / "app.py", APP / "nucleo.py", APP / "trailbrake"):
    for no in ast.walk(ast.parse(f.read_text("utf-8"))):
        if isinstance(no, ast.Call) and getattr(no.func, "id", "") == "_" and isinstance(no.args[0], ast.Constant):
            usados.add(no.args[0].value)
        # the driver descriptions, translated when shown
        if isinstance(no, ast.Dict):
            usados |= {v.value for k, v in zip(no.keys, no.values) if isinstance(k, ast.Constant)
                       and k.value == "volantes" and isinstance(v, ast.Constant)}

mau = 0
for f in sorted((APP / "idiomas").glob("*.json")):
    t = json.loads(f.read_text("utf-8"))
    if not t.pop("_language", ""):
        print(f"{f.name}: missing _language, the name of the language in that language")
        mau = 1
    # names of brands and models alone are the same in every language
    faltam = sorted(u for u in usados - set(t) if not re.match(r"(Thrustmaster|Fanatec|Logitech G PRO|Simagic)\b", u))
    sobram = sorted(set(t) - usados)
    for k, v in t.items():
        if sorted(re.findall(r"%\d|\{\}", k)) != sorted(re.findall(r"%\d|\{\}", v)):
            print(f"{f.name}: placeholders differ: {k}")
            mau = 1
    for titulo, lista in (("missing", faltam), ("unused", sobram)):
        for x in lista:
            print(f"{f.name}: {titulo}: {x}")
            mau = 1
print(f"{len(usados)} texts checked")
sys.exit(mau)
