# 取景区域

**照片拍摄菜单 → 取景区域**为后屏（LCD）和电子取景器（EVF）的照片实时取景提供居中遮幅。此功能列入 v0.41.0。

进入菜单时，列表聚焦当前设置。选择 **原厂**（默认）可恢复原厂取景，也可以选择 **1:1、5:4、4:3、16:9、2:1、2.39:1 或 65:24 XPAN**。按 OK 保存。父菜单右侧显示 `--`。返回或取消时保留原设置。

JPEG、NEF 的尺寸和画幅，以及机内预览和回放，都沿用原厂「选择影像区域」的设置。

设置保存在加载 `Z72APP.BIN` 的卡上。exFAT 使用 `EXTENSIONS/XPANVIEW.CFG`，FAT32 使用 `Z72EXT/XPANVIEW.CFG`。同一卡上的旧 XPAN 设置可继续使用。

## 实机截图

### 菜单 / Menus

| 照片拍摄菜单 / Photo Shooting Menu | 取景区域选项 / Viewfinder area options |
| --- | --- |
| <img src="images/viewfinder-area/shooting-menu.png" alt="取景区域菜单项，右侧显示两短横 / Viewfinder area highlighted in the Photo Shooting Menu" width="350"> | <img src="images/viewfinder-area/ratio-menu.png" alt="取景区域的原厂选项及七种画幅 / Viewfinder area list with Original selected and seven ratios" width="350"> |

### 取景画幅 / Framing ratios

| 画幅 / Ratio | 画幅 / Ratio |
| --- | --- |
| **1:1**<br><img src="images/viewfinder-area/1-1.png" alt="1:1 正方形取景遮幅 / 1:1 square framing mask" width="350"> | **5:4**<br><img src="images/viewfinder-area/5-4.png" alt="5:4 取景遮幅 / 5:4 framing mask" width="350"> |
| **4:3**<br><img src="images/viewfinder-area/4-3.png" alt="4:3 取景遮幅 / 4:3 framing mask" width="350"> | **16:9**<br><img src="images/viewfinder-area/16-9.png" alt="16:9 取景遮幅 / 16:9 framing mask" width="350"> |
| **2:1**<br><img src="images/viewfinder-area/2-1.png" alt="2:1 取景遮幅 / 2:1 framing mask" width="350"> | **2.39:1**<br><img src="images/viewfinder-area/2-39-1.png" alt="2.39:1 取景遮幅 / 2.39:1 framing mask" width="350"> |

**65:24 XPAN**

<img src="images/viewfinder-area/65-24-xpan.png" alt="65:24 XPAN 取景遮幅 / 65:24 XPAN framing mask" width="700">

## English

**Photo Shooting Menu → Viewfinder area** adds a centered framing mask to photo live view on the rear monitor and EVF. This feature is part of v0.41.0.

The menu opens on the current selection. Choose **Original** (default) to restore Nikon framing, or select **1:1, 5:4, 4:3, 16:9, 2:1, 2.39:1, or 65:24 XPAN**. Press OK to save. The parent menu displays `--`. Back and Cancel keep the previous selection.

Nikon's **Choose image area** setting continues to control JPEG and NEF dimensions and framing, in-camera previews, and playback.

The camera saves the setting on the card that loaded `Z72APP.BIN`, under `EXTENSIONS/XPANVIEW.CFG` on exFAT or `Z72EXT/XPANVIEW.CFG` on FAT32. Existing XPAN settings on that card carry over.

See the [camera screenshots](#实机截图).
