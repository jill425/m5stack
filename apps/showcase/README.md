# showcase：商品展示機

把照片放進 microSD 卡。Core2 會顯示照片。沒有人操作時，Core2 自動換下一張。

## 準備照片

1. 把照片轉成 **JPG**，大小 **320x240**。使用基本型 JPEG，不要用 progressive。
2. 檔名只用英文和數字。檔名決定順序，例如 `01_front.jpg`、`02_side.jpg`。
3. 用 FAT32 格式化 microSD 卡。建議使用 32GB 以下的卡。
4. 在根目錄建立 `photos` 資料夾。
5. 把照片放進 `photos`。

在 Mac 把 4:3 的照片縮成 320x240：

```bash
mkdir -p out && for f in *.jpg; do sips -z 240 320 "$f" --out "out/$f"; done
```

注意：照片不是 4:3 時，先裁成 4:3。不然照片會變形。

## 安裝

1. 在 VS Code 選「File → Open Folder」，打開 `apps/showcase` 資料夾。
2. 用 USB 連接 Core2。
3. 按下方的 **→**（Upload）。
4. 關閉 Core2。
5. 插入 microSD 卡。
6. 打開 Core2。

## 操作

| 操作 | 結果 |
|---|---|
| 向左滑 | 下一張。 |
| 向右滑 | 上一張。 |
| 點螢幕左邊 1/3 | 上一張。 |
| 點螢幕右邊 1/3 | 下一張。 |
| 按 A | 上一張。 |
| 按 C | 下一張。 |
| 不操作 | 每 5 秒換下一張。有人操作後，暫停 15 秒。 |

這些參數在 `src/showcase.ino` 的最上面：`AUTO_MS`、`IDLE_MS`、`BRIGHTNESS`、`SHOW_COUNTER`。它們調整換照片的速度、亮度和頁碼。

## 狀態

程式用 PlatformIO 編譯成功。還沒有在實機測試。

## tools/prepare_photos.sh：整理照片

這個指令把一個資料夾的圖片轉成 JPG。長邊是 800 像素。檔名改成 `01_xxx.jpg`。

注意：這個指令只能在 Mac 執行。它使用 Mac 內建的 `sips`。

1. 執行這個指令。

   ```bash
   bash tools/prepare_photos.sh ~/Desktop/raw ~/Desktop/photos
   ```

2. 把 `~/Desktop/photos` 的檔案複製到 SD 卡的 `/photos`。
