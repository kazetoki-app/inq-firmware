#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 kazetoki
#
# 初期画面のPNG(400x300、白黒)を、ファームウェアに埋め込むビットマップ
# (xiao_epaper_ble/welcome_image.cpp)へ変換する。標準ライブラリだけで動く。
#   python3 tools/png_to_welcome.py assets/InQ_startup_final.png xiao_epaper_ble/welcome_image.cpp
# 形式は EpaperDisplay::show() の入力と同じ: 横8px=1byte、MSBが左端、1=黒、0=白、15,000バイト。
import hashlib, struct, sys, zlib

W, H = 400, 300


def read_png_luminance(path):
    d = open(path, 'rb').read()
    assert d[:8] == b'\x89PNG\r\n\x1a\n', 'not a PNG'
    p, idat, plte = 8, b'', None
    while p < len(d):
        n, t = struct.unpack('>I4s', d[p:p + 8]); c = d[p + 8:p + 8 + n]; p += 12 + n
        if t == b'IHDR': w, h, bd, ct, cm, fm, il = struct.unpack('>IIBBBBB', c)
        elif t == b'PLTE': plte = c
        elif t == b'IDAT': idat += c
    assert (w, h) == (W, H) and il == 0 and cm == 0 and ct in (0, 3) and bd in (1, 8), (w, h, bd, ct, il)
    stride = (w * bd + 7) // 8
    raw = zlib.decompress(idat); prev = bytearray(stride); q = 0; rows = []
    for _ in range(h):
        f = raw[q]; line = bytearray(raw[q + 1:q + 1 + stride]); q += 1 + stride
        bpp = 1
        for i in range(stride):
            a = line[i - bpp] if i >= bpp else 0; b = prev[i]; c2 = prev[i - bpp] if i >= bpp else 0
            if f == 1: line[i] = (line[i] + a) & 255
            elif f == 2: line[i] = (line[i] + b) & 255
            elif f == 3: line[i] = (line[i] + ((a + b) >> 1)) & 255
            elif f == 4:
                pa, pb, pc = abs(b - c2), abs(a - c2), abs(a + b - 2 * c2)
                line[i] = (line[i] + (a if pa <= pb and pa <= pc else (b if pb <= pc else c2))) & 255
        rows.append(line); prev = line
    out = []
    for line in rows:
        r = []
        for x in range(w):
            v = (line[x // 8] >> (7 - x % 8)) & 1 if bd == 1 else line[x]
            if ct == 3:
                v = plte[v * 3]                      # パレットの赤成分(白黒画像なので輝度の代わりに使う)
            elif bd == 1:
                v *= 255
            r.append(255 if v > 127 else 0)
        out.append(r)
    return out


def main(src, dst):
    px = read_png_luminance(src)
    data = bytearray()
    for y in range(H):
        for xb in range(W // 8):
            byte = 0
            for k in range(8):
                byte = (byte << 1) | (1 if px[y][xb * 8 + k] == 0 else 0)   # 黒=1
            data.append(byte)
    assert len(data) == 15000
    digest = hashlib.sha256(bytes(data)).hexdigest()
    lines = []
    for i in range(0, len(data), 16):
        lines.append('    ' + ', '.join('0x%02X' % b for b in data[i:i + 16]) + ',')
    open(dst, 'w', encoding='utf-8').write(
        '// SPDX-License-Identifier: MIT\n// Copyright (c) 2026 kazetoki\n//\n'
        '// 自動生成ファイル(手で編集しない)。tools/png_to_welcome.py で assets/InQ_startup_final.png から生成。\n'
        '// 【権利】このファイルのコード部分(宣言)は MIT。配列の中身(InQ のロゴ・キャッチコピー・QRコードを含む画像)は\n'
        '// MIT License の対象外で、kazetoki が権利を留保しています(assets/NOTICE.md)。\n'
        '// 400x300、1bpp(1=黒)、横8px=1byte・MSBが左端、15,000バイト。const なのでフラッシュに置かれ、RAMは使わない。\n'
        '// ビットマップのSHA-256: %s\n#include "welcome_image.h"\n\nnamespace WelcomeImage {\n\n'
        'const uint8_t kBitmap[kSize] = {\n%s\n};\n\n}  // namespace WelcomeImage\n' % (digest, '\n'.join(lines)))
    print('wrote', dst, len(data), 'bytes, sha256', digest)


if __name__ == '__main__':
    main(sys.argv[1], sys.argv[2])
