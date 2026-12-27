# assets/ の権利について

| ファイル | 内容 | 権利 |
|---|---|---|
| `InQ_startup_final.png` | 初期画面の画像(400×300、白黒)。**InQ のロゴ、キャッチコピー、Google Play のページへの QR コード**を含みます | © 2026 kazetoki。**このファームウェアの MIT License の対象に含まれません**(すべての権利を留保します) |

- 「InQ」の名称・ロゴ・キャッチコピーなどに関する権利は、[README.md](../README.md) の「ライセンス」に書いたとおり、MIT License の対象外です。
  この画像と、これを変換して埋め込んだデータ(`xiao_epaper_ble/welcome_image.cpp` の配列の中身)も同じです。
- ソースコード(`tools/png_to_welcome.py`、`xiao_epaper_ble/` のコード)は、MIT License のとおり自由に利用・改変・再配布できます。
  ただし、**改変した版や、ご自身の製品・サービスとして配布する場合は、この画像(InQ のロゴを含むもの)をご自身の画像に差し替えてください。**
- 画像を差し替えるときは、400×300・白黒(1bit)の PNG を用意し、次のコマンドで埋め込みデータを作り直します(標準ライブラリだけで動きます)。

```bash
python3 tools/png_to_welcome.py assets/<あなたの画像>.png xiao_epaper_ble/welcome_image.cpp
```
