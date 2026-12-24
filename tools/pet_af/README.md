# 猫狗（宠物）识别模型

模型用于从尼康 Z 7II 的 `384×256` 灰度取景帧中选出一只猫或狗，输出中心、宽、高和置信分数。模型直接沿用鸟类级联粗检网络 `Detector(False)` 的五通道输入、8 像素步长与 Q9 定点推理，导出的 `pet_weights.h` / `pet-q16.bin` 与现有 `bird_fixed_infer.h` 和副 EXPEED 6（`Z72SLV.BIN`）完全兼容。

支持两种**分开训练**的目标框模式（避免混用不同语义的标注框）：

- `--target body`（默认）：预测猫狗整身框，适合常规宠物跟踪与主体对焦。
- `--target head`：预测猫狗头部框，适合近距离人像/宠物头部对焦。

## 公开数据集来源与目录结构

所有数据集均需自行下载并解压到同一个数据根目录（`path/to/datasets`）。使用前请核对各数据集的使用条款。`pet_data.py` 默认使用 `--sources auto`，自动识别已存在的子目录。

| 数据集 / 源 | 适用模式 | 类别与标注 | 许可 / 条款 | 期望目录（相对于数据根目录） |
| --- | --- | --- | --- | --- |
| [Oxford-IIIT Pet](https://www.robots.ox.ac.uk/~vgg/data/pets/) | `body` / `head` | 猫 + 狗，37 品种。XML 提供紧致头部框，trimap（值 `1`）生成整身框 | CC BY-SA 4.0（原图版权归原作者） | `oxford-iiit-pet/images/*.jpg`、`annotations/{trainval,test}.txt`、`annotations/xmls/*.xml`、`annotations/trimaps/*.png` |
| [Stanford Dogs](http://vision.stanford.edu/aditya86/ImageNetDogs/) | `body` | 狗，120 品种，20,580 张，官方整身 XML 框 | ImageNet 条款（限非商业研究） | `stanford-dogs/Images/`、`Annotation/`、`train_list.mat`、`test_list.mat` |
| [Tsinghua Dogs](https://github.com/dejungle/Tsinghua-Dogs)（GitHub） | `body` / `head` | 狗，130 品种，70,428 张，XML 同时含 `bodybndbox` 与 `headbndbox` | 见仓库说明 | `tsinghua-dogs/{low-resolution,high-resolution}/`、`{low-annotations,high-annotations}/`、可选 `train.lst` / `validation.lst` |
| [COCO 2017](https://cocodataset.org/) | `body`（正样本+负样本） / `head`（仅负样本背景） | `cat` / `dog` 整身框，以及无猫狗真实背景用于 5% 误报门槛校准 | CC BY 4.0（标注） | `coco/annotations/instances_{train,val}2017.json`、`coco/{train,val}2017/*.jpg` |

> 划分规则：Oxford-IIIT Pet 保留官方 `test.txt` 为测试集，`trainval.txt` 按文件名哈希划分 20% 为验证集；Stanford Dogs 保留官方 `test_list.mat` 为测试集，`train_list.mat` 划分 15% 为验证集；Tsinghua Dogs 保留官方 `validation.lst` 并在无独立测试集时对半划分为验证/测试；COCO 2017 的 `val2017` 按 `image_id` 奇偶划分为验证/测试。

## 训练与回放

在仓库根目录运行。需要 Python 3.12、PyTorch、NumPy、OpenCV、SciPy（读取 Stanford Dogs `.mat`）、LLVM Clang，以及可选的 Unicorn（`--arm-parity` 仿真验证）。

```powershell
$python = 'python'
$dataset = 'path/to/datasets'
$run = 'artifacts/pet-af-body'

# 1) 生成固定点特征与框标签 cache（训练头部模型时使用 --target head --sources oxford_pet coco）
& $python -B tools/pet_af/pet_data.py $dataset "$run/cache" --target body

# 2) 训练 24 epochs，按各验证源平均单候选 AP50 选最佳权重
& $python -B tools/pet_af/train.py "$run/cache" "$run/base" --epochs 24

# 3) 导出 Q9 定点权重、编译 C 回放 DLL 并评测（加 --arm-parity 可验证 Cortex-A7 一致性）
& $python -B tools/pet_af/evaluate.py "$run/cache" "$run/base" $dataset --arm-parity
```

可选微调：

```powershell
& $python -B tools/pet_af/train.py "$run/cache" "$run/refine" --epochs 16 --weights "$run/base/pet.pt"
```

## 输出文件

- `pet.pt`：`tools/bird_cascade/model.py` 中 `Detector(False)` 的 PyTorch 权重。前五个输出通道依次为分数 logit、中心横纵偏移 logit、框宽高对数。
- `pet_weights.h`：定点权重、每层移位和 `PET_GATE_Q9`（在验证集无宠物负样本误报率 ≤ 5% 约束下优化单候选框 F1）。`pet-q16.bin` 为按层顺序存放的二进制权重与偏置，`network.json` 记录参数量、MACs 与校验值。
- `pet_replay.dll` / `pet_replay.so`：`pet_replay_frame` 接收连续 `384×256` 灰度字节和长度为 5 的 `int32_t` 数组，输出 `[score_q9, x, y, width, height]`；`z72_main` 用于 `tools/module.py` + Unicorn 的 Cortex-A7 逐位一致性校验。
- `metrics.json`：按来源和目标框尺寸统计浮点和定点单候选 AP50、框召回率、中心命中率与负样本误报率。

训练、评估和导出产物保存在命令指定的 `artifacts/` 目录。v0.42.0 使用的头部 Q9 权重位于 [机内模型头文件](../../extensions/plugins/pet_af/head_weights.h)。实机计时和离线对比见 [增强动物识别](../../docs/enhanced-animal-detection.md)。

原始试跑、级联实验和归档权重可从 [PR #28 的提交](https://github.com/JKWTCN/z7ii-extensions/tree/6070254205f48f8d97e5172b027ec75cd0886025/tools/pet_af) 查阅。
