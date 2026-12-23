# 非 CPU 镜头合焦辅助 / Non-CPU lens focus assist

在 Z 7II 的「照片拍摄菜单 → 非 CPU 镜头合焦辅助」选择 ON 或 OFF，默认 ON。装上没有 CPU 触点的镜头后，使用后屏正常倍率的照片取景。

1. 将单个对焦框放在有纹理的目标上。清晰度条随对焦框移动。原厂未显示对焦框时，使用屏幕中央的小青色框。
2. 保持构图，缓慢转动对焦环。条越长，框内的画面相对越清晰。对焦框在中央附近且相位数据可靠时，右箭头提示往远调，左箭头提示往近调。
3. 接近合焦、相位信号不足或对焦框偏离中央时，箭头会隐藏。需要精确确认焦点时，用放大取景复核。

普通拍摄模式的设置保存在加载 `Z72APP.BIN` 的卡上，文件为 `EXTENSIONS/MFASSIST.CFG`。FAT32 卡使用 `Z72EXT` 目录。U1、U2、U3 可以各自保存开关。 [U 档设置](user-settings.md)

## English

Open **Photo Shooting Menu → Non-CPU lens focus assist** to turn the feature on or off. It defaults to on. With a lens that has no CPU contacts, use the rear monitor in photo live view at normal magnification.

1. Place a single focus point on a textured subject. The sharpness bar follows the focus point. When the camera shows no focus point, use the small cyan box in the center.
2. Keep the framing steady and turn the focus ring slowly. A longer bar indicates higher relative sharpness within the box. When the focus point is near the center and the phase reading is reliable, the right arrow means focus farther away and the left arrow means focus closer.
3. The arrow disappears near focus, when the phase reading becomes unreliable, or when the focus point moves away from the center. Magnify live view to confirm critical focus.

In regular shooting modes, the setting is stored in `EXTENSIONS/MFASSIST.CFG` on the card that loaded `Z72APP.BIN`. FAT32 cards use the `Z72EXT` folder. U1, U2, and U3 can each store their own setting. [User settings](user-settings.md#english)

## 实机截图 / Camera screenshots

左箭头提示往近处调焦。 The left arrow indicates closer focus.

![清晰度条左侧显示黄色左箭头 / A yellow left arrow beside the sharpness bar](images/non-cpu-focus-assist/focus-nearer.png)

右箭头提示往远处调焦。 The right arrow indicates farther focus.

![清晰度条右侧显示黄色右箭头 / A yellow right arrow beside the sharpness bar](images/non-cpu-focus-assist/focus-farther.png)

方向箭头隐藏时，仍可看清晰度条。 The sharpness bar remains visible when the direction arrow is hidden.

![取景画面上方显示清晰度条，方向箭头隐藏 / Sharpness bar at the top of live view with the direction arrow hidden](images/non-cpu-focus-assist/sharpness-only.png)
