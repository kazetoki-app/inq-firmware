#!/usr/bin/env bash
# InQ端末ファームウェアの配布用UF2ファイルを生成する。
#
# 使い方:
#   firmware/build_uf2.sh            # firmware/VERSION のバージョンで生成
#   firmware/build_uf2.sh 1.0.1      # バージョンを指定して生成
#   EPD_PROFILE=1 firmware/build_uf2.sh   # 電子ペーパーの更新方式を従来互換(高速フル更新)にして生成
#
# EPD_PROFILE(電子ペーパーの更新方式。詳細は docs/EPAPER_DRIVER.md):
#   2 = 標準(既定): データシート標準の更新(0xF7)
#   1 = 従来互換: 高速フル更新 + 起動後最初の1枚は白クリア付き。ファイル名に -baseline が付く
#
# 出力(firmware/dist/):
#   InQ_v<VERSION>[-baseline].uf2            配布用ファイル
#   InQ_v<VERSION>[-baseline].uf2.sha256     SHA-256チェックサム
#   InQ_v<VERSION>[-baseline].buildinfo.txt  ビルド条件の記録(コミット、ツールのバージョン等)
#   InQ_v<VERSION>[-baseline].build-commands.txt  実際のコンパイル/リンクのコマンド(パスは記号化)
#
# 詳細: firmware/docs/DEVELOPER_GUIDE.md
set -euo pipefail

cd "$(dirname "$0")"
FW_DIR="$PWD"
SKETCH="$FW_DIR/xiao_epaper_ble"
VERSION="${1:-$(tr -d '[:space:]' < VERSION)}"

# ---- ビルド条件(ここを変えるとバイナリが変わる。変更時はDEVELOPER_GUIDE.mdも更新) ----
FQBN="Seeeduino:nrf52:xiaonRF52840Plus"
EXPECTED_CORE_VERSION="1.1.13"          # Seeed nRF52 Boards
EPD_PROFILE="${EPD_PROFILE:-2}"
case "$EPD_PROFILE" in
  1) NAME_SUFFIX="-baseline" ;;
  2) NAME_SUFFIX="" ;;
  *) echo "エラー: EPD_PROFILE は 1 か 2 を指定してください" >&2; exit 1 ;;
esac
UF2_FAMILY="0xADA52840"                  # nRF52840
UF2_MIN_ADDR=$((0x27000))                # S140 7.3.0の直後(アプリ領域の先頭)
UF2_MAX_ADDR=$((0xED000))                # ブートローダー領域(0xF4000〜)の手前

fail() { echo "エラー: $*" >&2; exit 1; }

# ---- arduino-cli の場所 ----
if command -v arduino-cli >/dev/null 2>&1; then
  CLI="arduino-cli"
elif [[ -x "/Applications/Arduino IDE.app/Contents/Resources/app/lib/backend/resources/arduino-cli" ]]; then
  CLI="/Applications/Arduino IDE.app/Contents/Resources/app/lib/backend/resources/arduino-cli"
else
  fail "arduino-cliが見つかりません。Arduino IDE 2をインストールするか、arduino-cliをPATHに通してください。"
fi

DATA_DIR="$("$CLI" config get directories.data 2>/dev/null || true)"
[[ -n "$DATA_DIR" ]] || DATA_DIR="$HOME/Library/Arduino15"
CORE_DIR="$DATA_DIR/packages/Seeeduino/hardware/nrf52/$EXPECTED_CORE_VERSION"

# ---- ボードパッケージ/ライブラリのバージョン確認 ----
[[ -d "$CORE_DIR" ]] || fail "Seeed nRF52 Boards $EXPECTED_CORE_VERSION が見つかりません($CORE_DIR)。ボードマネージャでこのバージョンをインストールしてください。"

# ---- Arduinoコアが「公式の無改変」かどうかの確認(LGPL対応の記録のため。ビルドは止めない) ----
# ビルドに使うコアのソース(cores/ variants/ 使用ライブラリ boards.txt platform.txt tools/uf2conv)から指紋(SHA-256)を計算し、
# firmware/CORE_FINGERPRINT と比べる。一致 = 公式の無改変コア。不一致 = 改変されたコア(LGPL対象部分を改変して再リンクした場合など)。
# 指紋の計算方法は tool/make_core_source_bundle.sh(内部ツール)と同じ。docs/LGPL_RELINKING.md 参照。
core_fingerprint() {
  ( cd "$1" && LC_ALL=C find cores variants libraries/Bluefruit52Lib libraries/Adafruit_TinyUSB_Arduino \
        libraries/Adafruit_LittleFS libraries/InternalFileSytem libraries/SPI tools/uf2conv boards.txt platform.txt LICENSE \
        -type f ! -name '.DS_Store' ! -path '*/__pycache__/*' -print0 \
      | LC_ALL=C sort -z | xargs -0 shasum -a 256 | shasum -a 256 | cut -d' ' -f1 )
}
CORE_FP="$(core_fingerprint "$CORE_DIR")"
EXPECTED_CORE_FP="$(tr -d '[:space:]' < "$FW_DIR/CORE_FINGERPRINT" 2>/dev/null || true)"
if [[ -n "$EXPECTED_CORE_FP" && "$CORE_FP" == "$EXPECTED_CORE_FP" ]]; then
  CORE_STATE="unmodified (matches CORE_FINGERPRINT)"
else
  CORE_STATE="MODIFIED or unknown (does not match CORE_FINGERPRINT; not an official build)"
  echo "注意: Arduinoコアの内容が公式の無改変版と一致しません(改変したコアでのビルド)。公式配布物にはしないでください。" >&2
fi

# このファームウェアは外部のArduinoライブラリを使わない(ボードパッケージ同梱のものだけ)。
# ビルド時は空のライブラリフォルダを指定し、ユーザーのライブラリ(GxEPD2等)が紛れ込まないようにする。
# ソースが外部ライブラリを #include していれば、ここでビルドが失敗する。
if grep -rEn '^[[:space:]]*#[[:space:]]*include[[:space:]]*[<"](GxEPD2|Adafruit_GFX|Adafruit_BusIO|gdey/|epd/)' "$SKETCH" >/dev/null 2>&1; then
  fail "ソースが GxEPD2 / Adafruit_GFX / Adafruit_BusIO を参照しています。このファームウェアはこれらを使いません。"
fi

# ---- ソースが未コミットの変更を含んでいないか ----
GIT_COMMIT="$(git -C "$FW_DIR" rev-parse --short HEAD 2>/dev/null || echo unknown)"
if [[ -n "$(git -C "$FW_DIR" status --porcelain -- "$SKETCH" 2>/dev/null)" ]]; then
  if [[ "${ALLOW_DIRTY:-0}" != "1" ]]; then
    fail "ファームウェアのソースに未コミットの変更があります。コミットしてから実行するか、ALLOW_DIRTY=1 を付けてください(配布物には非推奨)。"
  fi
  GIT_COMMIT="$GIT_COMMIT (未コミットの変更あり)"
fi

# ---- ソースのハッシュ(コミットされているかに関わらず、ソースそのものを特定できるようにする) ----
SOURCE_HASH="$(cd "$SKETCH" && LC_ALL=C find . -type f \( -name '*.ino' -o -name '*.cpp' -o -name '*.c' -o -name '*.h' \) | LC_ALL=C sort | xargs shasum -a 256 | shasum -a 256 | cut -d' ' -f1)"

# ---- ビルド(毎回クリーンなディレクトリで行い、キャッシュの影響を避ける) ----
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT
echo "==> ビルド中 ($FQBN)"
mkdir -p "$WORK/no_user_libraries"
# ビルド環境の絶対パス(ユーザー名を含む)が、アサート用の __FILE__ 文字列などとしてバイナリへ埋め込まれるのを防ぐ。
# 別のPCや別のユーザーでビルドしても同じバイナリになる(再現性)ための指定。ライブラリやコアのソースは変更しない。
PREFIX_MAP="-ffile-prefix-map=${DATA_DIR}=/arduino15 -ffile-prefix-map=${FW_DIR}=/inq-firmware -ffile-prefix-map=${WORK}=/build"
# ARM CryptoCell CC310 を最終バイナリに含めない(全てのC/C++翻訳単位の先頭で NRF_CRYPTOCELL を未定義にする)。
# コアやライブラリのソースは変更しない。詳細は build_support/inq_no_cryptocell.h と docs/DEVELOPER_GUIDE.md。
NO_CC="-include ${FW_DIR}/build_support/inq_no_cryptocell.h"
[[ -f "$FW_DIR/build_support/inq_no_cryptocell.h" ]] || fail "build_support/inq_no_cryptocell.h が見つかりません。"
case "$FW_DIR" in *" "*) fail "ファームウェアのフォルダのパスに空白が含まれています。空白のないパスで実行してください。" ;; esac
# -v: 実際のコンパイル/リンクのコマンドを記録する(あとで整形して dist/ に保存する)
if ! "$CLI" compile -v --fqbn "$FQBN" --libraries "$WORK/no_user_libraries" \
  --build-property "compiler.c.extra_flags=${NO_CC} ${PREFIX_MAP}" \
  --build-property "compiler.S.extra_flags=${PREFIX_MAP}" \
  --build-property "compiler.cpp.extra_flags=-DINQ_EPD_PROFILE=${EPD_PROFILE} ${NO_CC} ${PREFIX_MAP}" \
  --build-path "$WORK/build" --output-dir "$WORK/out" "$SKETCH" > "$WORK/compile.log" 2>&1; then
  tail -40 "$WORK/compile.log" >&2
  fail "ビルドに失敗しました。"
fi
sed 's/\x1b\[[0-9;]*m//g' "$WORK/compile.log" | grep -E '^(最大|Sketch uses|Global variables)' || true
HEX="$WORK/out/xiao_epaper_ble.ino.hex"
[[ -s "$HEX" ]] || fail "HEXが生成されませんでした。"

# ---- 最終バイナリに GxEPD2 / Adafruit GFX が含まれていないことの確認 ----
ELF="$WORK/out/xiao_epaper_ble.ino.elf"
NM="$(ls "$DATA_DIR"/packages/Seeeduino/tools/arm-none-eabi-gcc/*/bin/arm-none-eabi-nm | head -1)"
if "$NM" -C "$ELF" | grep -Ei 'GxEPD2|Adafruit_GFX|Adafruit_BusIO|GFXfont' >/dev/null; then
  fail "最終バイナリに GxEPD2 / Adafruit GFX 由来のシンボルが含まれています。"
fi
if strings -a "$ELF" | grep -Ei 'GxEPD2|Adafruit_GFX' >/dev/null; then
  fail "最終バイナリの文字列に GxEPD2 / Adafruit GFX が含まれています。"
fi
find "$WORK/build" -name '*.o' | grep -Ei 'GxEPD2|Adafruit_GFX|Adafruit_BusIO' >/dev/null && fail "GxEPD2 / Adafruit GFX のオブジェクトがビルドされています。"
echo "==> GxEPD2 / Adafruit GFX / BusIO は最終バイナリに含まれていません(シンボル・文字列・オブジェクトを確認)"

# ---- 最終バイナリに CryptoCell CC310 が含まれていないことの確認 ----
# (シンボル・文字列・オブジェクト・リンクマップ・割り込みハンドラの参照を確認する)
if "$NM" -C "$ELF" | grep -Ei 'cc310|nRFCrypto|Adafruit_nRFCrypto|\bCRYS_|\bSaSi|SaSi_|LLF_|CC_PAL|lesc_dhkey' >/dev/null; then
  fail "最終バイナリに CryptoCell CC310 / nRFCrypto / LESC 由来のシンボルが含まれています。"
fi
if strings -a "$ELF" | grep -Ei 'cc310|nRFCrypto|SaSi_|CRYS_' >/dev/null; then
  fail "最終バイナリの文字列に CryptoCell CC310 / nRFCrypto が含まれています。"
fi
if find "$WORK/build" -name '*.o' | grep -Ei 'nRFCrypto' >/dev/null; then
  fail "nRFCrypto のオブジェクトがビルドされています。"
fi
MAP="$(ls "$WORK"/out/*.map 2>/dev/null | head -1 || true)"
if [[ -n "$MAP" ]] && grep -Ei 'cc310|nRFCrypto' "$MAP" >/dev/null; then
  fail "リンクマップに CryptoCell CC310 / nRFCrypto が含まれています。"
fi
echo "==> CryptoCell CC310 / nRFCrypto は最終バイナリに含まれていません(シンボル・文字列・オブジェクト・リンクマップを確認)"

# 調査用: KEEP_BUILD_OUTPUT=<絶対パスのフォルダ> を指定すると、ELF / HEX / リンクマップをそこへコピーする(配布物には含めない)
if [[ -n "${KEEP_BUILD_OUTPUT:-}" ]]; then
  mkdir -p "$KEEP_BUILD_OUTPUT" && cp -p "$WORK"/out/xiao_epaper_ble.ino.{elf,hex,map} "$KEEP_BUILD_OUTPUT"/ 2>/dev/null || true
fi


# ---- HEX -> UF2 ----
mkdir -p "$FW_DIR/dist"
OUT="$FW_DIR/dist/InQ_v${VERSION}${NAME_SUFFIX}.uf2"
echo "==> UF2へ変換 (family $UF2_FAMILY)"
python3 -W ignore "$CORE_DIR/tools/uf2conv/uf2conv.py" -f "$UF2_FAMILY" -c -o "$OUT" "$HEX"

# ---- UF2の検証(ブートローダー領域を壊さないこと、ファミリID等) ----
python3 - "$OUT" "$UF2_MIN_ADDR" "$UF2_MAX_ADDR" "$UF2_FAMILY" <<'PY'
import struct, sys
path, lo, hi, fam = sys.argv[1], int(sys.argv[2]), int(sys.argv[3]), int(sys.argv[4], 16)
data = open(path, 'rb').read()
if len(data) % 512 or not data:
    sys.exit("UF2のサイズが512バイトの倍数ではありません")
n = len(data) // 512
addrs = []
for i in range(n):
    b = data[i*512:(i+1)*512]
    m0, m1, flags, addr, size, blk, total, fid = struct.unpack('<IIIIIIII', b[:32])
    m_end = struct.unpack('<I', b[508:512])[0]
    if (m0, m1, m_end) != (0x0A324655, 0x9E5D5157, 0x0AB16F30):
        sys.exit(f"ブロック{i}: マジックナンバーが不正です")
    if not (flags & 0x2000) or fid != fam:
        sys.exit(f"ブロック{i}: ファミリIDが不正です(0x{fid:X})")
    if blk != i or total != n:
        sys.exit(f"ブロック{i}: 通し番号が不正です")
    if addr < lo or addr + size > hi:
        sys.exit(f"ブロック{i}: 書き込み先0x{addr:X}がアプリ領域(0x{lo:X}-0x{hi:X})の外です")
    addrs.append((addr, size))
print(f"UF2検証OK: {n}ブロック, 書き込み範囲 0x{min(a for a,_ in addrs):X}-0x{max(a+s for a,s in addrs):X}, family 0x{fam:X}")
PY

# ---- 配布するUF2の中身に、ビルド環境の絶対パス(ユーザー名・ホームディレクトリ)が含まれていないことの確認 ----
python3 - "$OUT" "$HOME" <<'PY'
import re, struct, sys
data = open(sys.argv[1], 'rb').read()
image = b''.join(data[i+32:i+32+struct.unpack('<I', data[i+16:i+20])[0]] for i in range(0, len(data), 512))
pat = re.compile(rb'/Us' + rb'ers/|/ho' + rb'me/[a-z]|[A-Za-z]:\\Us' + rb'ers|' + re.escape(sys.argv[2].encode()))
hits = [m.group(0) for m in re.finditer(rb'[ -~]{6,}', image) if pat.search(m.group(0))]
if hits:
    for h in hits[:3]:
        print(h[:160].decode(), file=sys.stderr)
    sys.exit("エラー: UF2にビルド環境の絶対パスが含まれています")
print("UF2にビルド環境の絶対パスは含まれていません")
PY

# ---- ビルドのコマンド記録(コンパイルオプション・リンカ設定。LGPL対象部分を改変して再リンクする人のための記録) ----
# ビルド環境のパスは、再現可能な記号($ARDUINO15, $INQ, $BUILD)に置き換える。
python3 - "$WORK/compile.log" "$FW_DIR/dist/InQ_v${VERSION}${NAME_SUFFIX}.build-commands.txt" "$DATA_DIR" "$FW_DIR" "$WORK" "$HOME" <<'PY'
import re, sys
log, out, data, fw, work, home = sys.argv[1:7]
lines = [re.sub(r'\x1b\[[0-9;]*m', '', l.rstrip('\n')) for l in open(log, errors='replace')]
def clean(s):
    for a, b in ((work, '$BUILD'), (fw, '$INQ'), (data, '$ARDUINO15'), (home, '$HOME')):
        s = s.replace(a, b)
    return s
def pick(pred, first_only=False):
    r = [clean(l) for l in lines if 'arm-none-eabi' in l and pred(l)]
    return r[:1] if first_only else r
sec = [
 ('コンパイル(C++) の例: スケッチ ble_service.cpp', pick(lambda l: ' -c ' in l and 'g++' in l and 'sketch/ble_service.cpp' in l and l.rstrip().endswith('ble_service.cpp.o'), True)),
 ('コンパイル(C) の例: コア delay.c', pick(lambda l: ' -c ' in l and 'gcc' in l and 'delay.c' in l and l.rstrip().endswith('delay.c.o'), True)),
 ('コンパイル(アセンブラ) の例: gcc_startup_nrf52840.S', pick(lambda l: ' -c ' in l and 'startup_nrf52840.S' in l and l.rstrip().endswith('.S.o'), True)),
 ('リンク', pick(lambda l: ' -o ' in l and l.rstrip().find('xiao_epaper_ble.ino.elf') >= 0 and 'gcc' in l)),
 ('ELF -> HEX', pick(lambda l: 'objcopy' in l and 'ihex' in l)),
]
with open(out, 'w') as f:
    f.write('# InQ firmware: 実際に実行されたコンパイル/リンクのコマンド(arduino-cli compile -v の出力から抽出。パスは記号に置換)\n')
    f.write('# $ARDUINO15 = Arduino のデータフォルダ(コア/ツールチェーンが入っている)、$INQ = このリポジトリの firmware/、$BUILD = 一時ビルドフォルダ\n')
    f.write('# 全てのコンパイルは、各ファイルについて同じオプションの形で実行される(インクルードのパスとファイル名だけが違う)。\n')
    f.write('# コンパイルオプションの定義は、コアの platform.txt / boards.txt と、build_uf2.sh の extra_flags(-DINQ_EPD_PROFILE、-include、-ffile-prefix-map)にある。\n\n')
    for title, cmds in sec:
        f.write('## ' + title + '\n')
        if not cmds: f.write('(該当なし)\n')
        for c in cmds: f.write(c + '\n')
        f.write('\n')
if not any(c for _, c in sec if c):
    sys.exit('ビルドのコマンドを抽出できませんでした')
PY

# ---- チェックサム/ビルド情報 ----
( cd "$FW_DIR/dist" && shasum -a 256 "InQ_v${VERSION}${NAME_SUFFIX}.uf2" > "InQ_v${VERSION}${NAME_SUFFIX}.uf2.sha256" )
GCC_VERSION="$("$DATA_DIR"/packages/Seeeduino/tools/arm-none-eabi-gcc/*/bin/arm-none-eabi-gcc --version | head -1)"
cat > "$FW_DIR/dist/InQ_v${VERSION}${NAME_SUFFIX}.buildinfo.txt" <<INFO
InQ firmware v${VERSION}
git commit      : ${GIT_COMMIT}
source sha256   : ${SOURCE_HASH}  (xiao_epaper_ble/ の *.ino *.cpp *.c *.h)
board (FQBN)    : ${FQBN}
board package   : Seeed nRF52 Boards ${EXPECTED_CORE_VERSION}
SoftDevice      : S140 7.3.0 (build setting; not included in the UF2)
compiler        : ${GCC_VERSION}
arduino-cli     : $("$CLI" version | head -1)
core sources    : ${CORE_STATE}
core fingerprint: ${CORE_FP}
crypto          : ARM CryptoCell CC310 excluded (build_support/inq_no_cryptocell.h; NRF_CRYPTOCELL undefined for all translation units)
user libraries  : none (built with an empty library folder; GxEPD2 / Adafruit GFX / BusIO are not used)
EPD profile     : ${EPD_PROFILE} ($([[ "$EPD_PROFILE" == 1 ]] && echo "baseline-compatible (optional): fast full update + white pre-clear on first image" || echo "standard: datasheet 0xF7 update"))
BLE protocol    : v$(sed -nE 's/.*kProtocolVersion *= *([0-9]+);.*/\1/p' "$SKETCH/ble_protocol.h" | head -1)
sha256          : $(cut -d' ' -f1 "$FW_DIR/dist/InQ_v${VERSION}${NAME_SUFFIX}.uf2.sha256")
INFO

echo "==> 完了"
ls -l "$FW_DIR/dist/InQ_v${VERSION}${NAME_SUFFIX}".*
cat "$FW_DIR/dist/InQ_v${VERSION}${NAME_SUFFIX}.uf2.sha256"
