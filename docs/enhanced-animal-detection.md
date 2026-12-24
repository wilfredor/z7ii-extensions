# 增强动物识别 / Enhanced animal detection

[简体中文](#简体中文) · [English](#english)

## 简体中文

v0.42.0 在照片拍摄菜单加入实验性的「增强动物识别」，默认 OFF。使用 `1.70-r5` 宿主，并把同一版本的 `Z72APP.BIN` 和 `Z72SLV.BIN` 放在同一卡根目录。开关使用原厂 ON/OFF 子菜单，设置保存到模块加载卡的 `PETAF.CFG`，目录为 exFAT 卡上的 `EXTENSIONS/` 或 FAT32 卡上的 `Z72EXT/`。

选择照片 AF-S 或 AF-C，再选择「自动区域 AF（动物）」或「宽区域 AF（L－动物）」。原厂已有候选时优先使用。原厂没有候选时，副 E6 的独立 Q9 模型尝试查找猫狗头部。主 E6 在两帧中确认位置与尺寸，再把头框交给原厂跟踪与对焦。头框中心必须在当前对焦区域内，副 E6 不可用时沿用原厂识别。

### 实机截图 / Camera screenshots

<img src="images/enhanced-animal-detection/shooting-menu.png" alt="照片拍摄菜单中的增强动物识别，当前设为 ON / Enhanced animal detection set to ON in the Photo Shooting Menu" width="480">

### 定点回放

在 #28 的 747 张 Oxford-IIIT Pet 头框验证图上，以 Q9 门槛 −616 比较原版回放和机内 ARM 实现。747 个分数逐张一致，过门槛的 251 个框坐标逐一一致。正确框要求 IoU ≥ 0.5。 [PR #28](https://github.com/JKWTCN/z7ii-extensions/pull/28) · [离线试跑](https://github.com/JKWTCN/z7ii-extensions/blob/6070254205f48f8d97e5172b027ec75cd0886025/tools/pet_af/RESULTS.md)

| 样本 | 过门槛 | 正确头框 | 召回率 |
| --- | ---: | ---: | ---: |
| 全部 747 张 | 251 | 151 | 20.21% |
| 猫 228 张 | 88 | 61 | 26.75% |
| 狗 519 张 | 163 | 90 | 17.34% |
| 头框长边 16 至不足 64 px，77 张 | 15 | 0 | 0.00% |
| 头框长边至少 64 px，670 张 | 236 | 151 | 22.54% |

### 实机计时

| 测试路径 | 次数 | 平均 | 最大 |
| --- | ---: | ---: | ---: |
| 初版主 E6 推理 | 216 | 43.22 ms | 166.17 ms |
| 副 E6 实际推理 | 295 | 15.32 ms | 39.03 ms |
| 副 E6 请求往返 | 295 | 28.45 ms | 73.22 ms |

Z 7 II 实机确认了副核推理与往返计时，295 次完成的请求中返回的头框为 0。补检带来的对焦收益仍待验证。设定菜单的「导出日志」在 `[pet_af]` 段记录 `slave_*` 推理计时、`peer_*` 往返计时、`valid_heads`、`confirmed` 和 `applied`。计时单位为微秒。

## English

v0.42.0 adds experimental **Enhanced animal detection** to the Photo Shooting Menu. It defaults to OFF. Use host `1.70-r5` with matching `Z72APP.BIN` and `Z72SLV.BIN` files on the same card. The setting is stored in `PETAF.CFG` under `EXTENSIONS/` on exFAT cards or `Z72EXT/` on FAT32 cards.

See the [camera screenshot](#实机截图--camera-screenshots).

Use photo AF-S or AF-C with **Auto-area AF (animals)** or **Wide-area AF (L-animals)**. Nikon's candidates take priority. When Nikon returns an empty list, the second EXPEED 6 runs the standalone Q9 cat and dog head detector. The main processor checks agreement across two frames and passes the candidate to Nikon for tracking and focusing. The candidate center must lie inside the active AF area. Nikon animal detection handles the frame when the companion is unavailable.

On the 747 Oxford-IIIT Pet validation images with head annotations, the PR replay and the camera ARM implementation matched every Q9 score and every accepted box at the −616 threshold. They accepted 251 frames and localized 151 head boxes at IoU ≥ 0.5, for 20.21% recall. Recall was 26.75% for cats, 17.34% for dogs, and 0.00% for heads whose long side was 16 to under 64 pixels. [PR results](https://github.com/JKWTCN/z7ii-extensions/blob/6070254205f48f8d97e5172b027ec75cd0886025/tools/pet_af/RESULTS.md)

On a Z 7 II, the first build averaged 43.22 ms over 216 main-processor runs. The second processor averaged 15.32 ms for inference and 28.45 ms round trip over 295 completed requests. Those requests returned zero head candidates. On-camera focusing benefits remain unverified. **Export log** records separate inference and round-trip timings in microseconds and includes candidate validation, confirmation, and submission counts in `[pet_af]`.
