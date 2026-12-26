#!/bin/bash
# 把一個資料夾裡的圖片整理成 Core2 相簿能讀的格式（macOS 內建 sips，不需另外安裝）
#
# 用法：
#   bash prepare_photos.sh <原始照片資料夾> <輸出資料夾> [長邊像素，預設 800]
#
# 例：
#   bash prepare_photos.sh ~/Desktop/raw ~/Desktop/photos
#
# 做的事：
#   - 轉成一般（baseline）JPG，品質 85
#   - 長邊縮到 800 像素（Core2 放得下，放大時也還算清楚）
#   - 檔名改成 01_xxx.jpg、02_xxx.jpg…（照原檔名排序，只留英文數字，避免中文檔名讀不到）
# 做完把輸出資料夾裡的檔案複製到 SD 卡的 /photos 資料夾即可。
set -euo pipefail

SRC="${1:-}"
DST="${2:-}"
MAXPX="${3:-800}"

if [ -z "$SRC" ] || [ -z "$DST" ] || [ ! -d "$SRC" ]; then
  echo "用法：bash $0 <原始照片資料夾> <輸出資料夾> [長邊像素，預設 800]" >&2
  exit 1
fi
if ! command -v sips >/dev/null 2>&1; then
  echo "找不到 sips，這支腳本只能在 macOS 上跑。" >&2
  exit 1
fi

mkdir -p "$DST"
n=0
# 依檔名排序處理；找 jpg/jpeg/png/heic/webp/tif/tiff/bmp/gif（不分大小寫）
while IFS= read -r -d '' f; do
  base="$(basename "$f")"
  stem="${base%.*}"
  # 只留英文數字，其他字元換成底線；全是中文的檔名會變成空字串，就用 photo 代替
  safe="$(printf '%s' "$stem" | LC_ALL=C tr -c 'A-Za-z0-9' '_' | sed 's/__*/_/g; s/^_//; s/_$//')"
  [ -z "$safe" ] && safe="photo"
  n=$((n + 1))
  out="$(printf '%s/%02d_%s.jpg' "$DST" "$n" "$safe")"
  if sips -s format jpeg -s formatOptions 85 -Z "$MAXPX" "$f" --out "$out" >/dev/null 2>&1; then
    echo "OK   $base -> $(basename "$out")"
  else
    echo "FAIL $base（格式不支援？）" >&2
    n=$((n - 1))
  fi
done < <(find "$SRC" -maxdepth 1 -type f \( -iname '*.jpg' -o -iname '*.jpeg' -o -iname '*.png' -o -iname '*.heic' \
          -o -iname '*.webp' -o -iname '*.tif' -o -iname '*.tiff' -o -iname '*.bmp' -o -iname '*.gif' \) -print0 | sort -z)

echo "完成：$n 張，輸出在 $DST"
