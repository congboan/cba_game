#!/usr/bin/env bash
# Dump every DMC motion's real name from its motlist into one JSON table.
#
# Usage: dump_motion_names.sh [out.json]        (default ./motion_names.json)
#
# All inputs are machine-specific, so none of them are hardcoded -- ask the user and export:
#   DMC5_CLI        ReExtractor.Cli.exe / .dll            (required)
#   DMC5_EXTRACTED  folder of extracted pak files         (required)
#   DMC5_MOTLISTS   txt, one pak-internal motlist path per line  (required)
#
# Why a shell script and not Python: `dotnet` launched from Python's subprocess resolves an
# older runtime here (System.IO.FileNotFoundException: System.Runtime 10.0.0.0), while the same
# command from bash works. So the CLI calls stay in bash.
#
# Only redirection is used below: this Git Bash PATH lacks usr/bin, so grep/sed/sort are unsafe.
# The motlist list file is usually CRLF, hence the ${path%$'\r'} strip -- without it the CLI
# reports "Entry not found in any loaded PAK" because the path keeps a trailing carriage return.
set -u

CLI="${DMC5_CLI:-}"
EXTRACTED="${DMC5_EXTRACTED:-}"
MOTLISTS="${DMC5_MOTLISTS:-}"
OUT="${1:-./motion_names.json}"

missing=""
[ -z "$CLI" ] && missing="$missing DMC5_CLI"
[ -z "$EXTRACTED" ] && missing="$missing DMC5_EXTRACTED"
[ -z "$MOTLISTS" ] && missing="$missing DMC5_MOTLISTS"
if [ -n "$missing" ]; then
  echo "缺机器相关输入，必须先向用户确认:$missing" >&2
  echo "  DMC5_CLI       ReExtractor CLI (src/ReExtractor.Cli/bin/Release/net10.0/...)" >&2
  echo "  DMC5_EXTRACTED 已解包的 pak 目录" >&2
  echo "  DMC5_MOTLISTS  motlist 路径清单（每行一个 pak 内路径）" >&2
  exit 2
fi

SCRIPT_DIR="${BASH_SOURCE[0]%/*}"
RAW="${OUT%/*}/motion_names_raw"

# 必须先清空 RAW：parse_motion_names.py 会把目录里**所有** .txt 都吃掉，
# 而不同角色共用同一个 RAW 目录。不清的话给 Vergil 生成的表里会混进 Dante 的
# motlist（实测 vergil.txt 只有 12 行，结果报 39 个 motlist / 1290 个动作）。
mkdir -p "$RAW"
rm -f "$RAW"/*.txt
while IFS= read -r path; do
  path=${path%$'\r'}
  [ -z "$path" ] && continue
  stem=$(basename "$path")
  stem=${stem%%.motlist*}
  dotnet "$CLI" --folder "$EXTRACTED" motnames "$path" > "$RAW/$stem.txt" 2>&1
done < "$MOTLISTS"

python "$SCRIPT_DIR/parse_motion_names.py" "$RAW" "$OUT"
