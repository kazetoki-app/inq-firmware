#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 kazetoki
"""BLE UUID の一致検査。

ファームウェア(ble_service.cpp のバイト配列。文字列の並びを反転したワイヤー順)と、
文書(docs/BLE_PROTOCOL.md の表)、ソース内コメント、(あれば)アプリ側 Dart 定義が、
同じ UUID を指していることを確認する。あわせて、UUID が乱数由来の v4 で、
3つが互いに異なり、旧仮値(連番の UUID)でないことを確認する。

使い方: check_uuid_consistency.py [--dart path/to/ble_transport_service.dart]
"""
import argparse
import re
import sys
import uuid
from pathlib import Path

HERE = Path(__file__).resolve().parent
FW = HERE.parent.parent  # firmware/
CPP = FW / "xiao_epaper_ble" / "ble_service.cpp"
DOC = FW / "docs" / "BLE_PROTOCOL.md"

ARRAYS = {"service": "kServiceUuid", "control": "kControlCharUuid", "data": "kDataCharUuid"}
COMMENT_LABELS = {"service": "Service", "control": "Control", "data": "Data"}
UUID_RE = r"[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}"
# 旧版(v1.0.0 以前)の開発用仮値(連番)の先頭。現行の値がこれで始まらないことを検査する(値そのものはここに書かない)
OLD_PLACEHOLDER_PREFIX = "-".join(("12345678", "1234", "5678", "1234")) + "-5678"


def firmware_uuids():
    text = CPP.read_text(encoding="utf-8")
    out = {}
    for key, name in ARRAYS.items():
        m = re.search(r"uint8_t const %s\[16\]\s*=\s*\{([^}]*)\}" % name, text)
        if not m:
            sys.exit("NG: %s が ble_service.cpp に見つかりません" % name)
        data = bytes(int(x, 16) for x in re.findall(r"0x([0-9a-fA-F]{2})", m.group(1)))
        if len(data) != 16:
            sys.exit("NG: %s が16バイトではありません" % name)
        out[key] = str(uuid.UUID(bytes=data[::-1]))  # ワイヤー順(反転)→ 文字列表記
    comments = {}
    for key, label in COMMENT_LABELS.items():
        m = re.search(r"//\s*%s\s*:\s*(%s)" % (label, UUID_RE), text)
        comments[key] = m.group(1) if m else None
    return out, comments


def doc_uuids():
    text = DOC.read_text(encoding="utf-8")
    out = {}
    for key, label in (("service", "Service"), ("control", "Control"), ("data", "Data")):
        m = re.search(r"\|\s*%s[^|]*\|\s*`(%s)`" % (label, UUID_RE), text)
        out[key] = m.group(1) if m else None
    return out


def dart_uuids(path):
    text = Path(path).read_text(encoding="utf-8")
    out = {}
    for key, name in (("service", "service"), ("control", "controlCharacteristic"), ("data", "dataCharacteristic")):
        m = re.search(r"static final %s\s*=\s*Uuid\.parse\('(%s)'\)" % (name, UUID_RE), text)
        out[key] = m.group(1) if m else None
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--dart", help="アプリ側 lib/ble/ble_transport_service.dart のパス")
    args = ap.parse_args()

    fw, fw_comments = firmware_uuids()
    sources = {"firmware(ble_service.cpp のバイト配列)": fw,
               "firmware(ble_service.cpp のコメント)": fw_comments,
               "docs/BLE_PROTOCOL.md": doc_uuids()}
    if args.dart:
        sources["app(Dart)"] = dart_uuids(args.dart)

    ok = True
    for label, uu in sources.items():
        for key in ARRAYS:
            if uu.get(key) != fw[key]:
                ok = False
                print("NG: %s の %s = %s (ファームウェア: %s)" % (label, key, uu.get(key), fw[key]))
    values = list(fw.values())
    for key, s in fw.items():
        u = uuid.UUID(s)
        if u.version != 4 or u.variant != uuid.RFC_4122:
            ok = False
            print("NG: %s は UUID v4 ではありません: %s" % (key, s))
        if s.endswith("-0000-1000-8000-00805f9b34fb"):
            ok = False
            print("NG: %s が Bluetooth 標準のベースUUIDです: %s" % (key, s))
        if s.startswith(OLD_PLACEHOLDER_PREFIX):
            ok = False
            print("NG: %s が旧仮値です: %s" % (key, s))
    if len(set(values)) != 3:
        ok = False
        print("NG: 3つの UUID が互いに異なっていません")
    if ok:
        print("OK: UUID は一致(%s)" % ", ".join(sources))
        for key in ARRAYS:
            print("  %-8s %s" % (key, fw[key]))
        return 0
    return 1


if __name__ == "__main__":
    sys.exit(main())
