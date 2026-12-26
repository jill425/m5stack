# m5stack

這個專案有 M5Stack Core2 v1.3 的遊戲和程式。全部使用 PlatformIO。

| 選單 | 打檔賽車 | 打雪人 |
|---|---|---|
| ![選單](docs/screens/menu.png) | ![打檔賽車](docs/screens/race.png) | ![打雪人](docs/screens/snow.png) |

這些是 `games/console` 的畫面。更多畫面在 `games/console/README.md`。

## 內容

| 資料夾 | 內容 | 需要 |
|---|---|---|
| `games/console` | **從這裡開始。** 遊戲選單：賽車、太空射擊、打雪人、跑酷。iPad 可以顯示 3D 畫面。 | 沒有。Joystick2 和 iPad 可以選擇 |
| `games/swarm` | SWARM：射擊遊戲。 | Joystick2 |
| `games/arcade` | 6 款 Core2 小遊戲和 5 款 iPad 遊戲。 | 沒有 |
| `apps/showcase` | 商品展示機。顯示 microSD 卡的照片。 | microSD 卡 |
| `lib/Joystick2` | 讀取搖桿和校正方向。遊戲共用。 | |
| `tools` | 編譯時自動使用的工具。 | |

每個遊戲的說明在它的 `README.md`。

## 上傳

1. 在 VS Code 安裝擴充功能 **PlatformIO IDE**。
2. 選「File → Open Folder」，打開一個遊戲的資料夾，例如 `games/console`。注意：不要打開專案的根目錄。
3. 用 USB 連接 Core2。
4. 按下方的 **→**（Upload）。

注意：上傳會取代 Core2 現在的遊戲。

## 加一個新遊戲

1. 建立 `games/名稱/src/main.cpp`。
2. 複製 `games/swarm/platformio.ini`。
3. 需要 iPad 網頁時，複製 `games/console/platformio.ini`，把網頁放在 `web/`。編譯時會自動產生 `src/web_files.h`。
4. 要讀取搖桿時，使用 `#include <joystick2.h>`。

## 寫作規則

這個專案的說明文字使用 ASD-STE100 的規則，用繁體中文寫。`games/console` 的選單是繁體中文。其他遊戲的螢幕文字是英文。都使用 STE100 的規則。

- 一個句子只說一件事。
- 步驟用命令句。一個步驟只有一個動作。
- 句子要短。步驟最多 20 個字，說明最多 25 個字。
- 用主動句。
- 同一件事只用同一個詞。請看下面的表。
- 步驟要編號。
- 「注意」放在步驟的前面。

| 詞 | 意思 |
|---|---|
| 點 | 用手指碰螢幕一次，然後放開。 |
| 按住 | 用手指碰螢幕，不放開。 |
| 按 | 按 Core2 螢幕下方的 A、B、C 鍵。 |
| 傾斜 | 讓 Core2 的一邊比另一邊低。 |
| 搖 | 快速移動 Core2 一次。方向不重要。 |
| 甩 | 向一個方向快速移動 Core2 一次。 |
| 指向 | 把 Core2 的上緣對準一個位置。 |
| 設為水平 | 把 Core2 現在的角度當成中間。 |
| 校正方向 | 讓 Core2 學會哪一邊是右邊，哪一邊是前面。 |

## 授權

這個專案使用 MIT 授權。請看 `LICENSE`。

Three.js 是其他人的作品，也使用 MIT 授權。請看 `tools/THREE_LICENSE.txt`。

選單的字型是 Noto Sans TC，使用 OFL 授權。請看 `tools/ui_art/NOTO_SANS_TC_LICENSE.txt`。
