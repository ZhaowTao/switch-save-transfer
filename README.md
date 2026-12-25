# switch-save-transfer

Nintendo Switch（Atmosphère + DBI + JKSV）与 Mac/PC 之间的存档移植工具与排障手册。

包含两部分可复现资产：

1. **Persona 3 Reload PC → Switch 结构转换**：把 Steam 解密后的 GVAS 稀疏 `UInt32Property` 记录映射为 Switch 的稠密 `ArrayProperty`，并支持 DLC 冲突诊断与 ID 白名单融合规避。
2. **macOS 下绕开 OpenMTP 的 libmtp 工具链**：基于 DBI MTP Responder 的稳定目录树读取、递归上传、路径删除与 MD5 回读校验。

> 同一套 P3R 转换算法也已作为插件贡献给 [NS-cross-save-games/NS-PC-Save-Transfer](https://github.com/NS-cross-save-games/NS-PC-Save-Transfer)（纯前端浏览器版）。

## 铁律（先读）

1. **Mac 侧绝不 eject / unmount Switch SD 卡或 MTP 设备**。UMS/MTP 退出必须由 Switch 端操作，然后才能拔线；Mac 侧只做 `sync` 落盘。
2. **先备份再改**：在 JKSV 里对目标游戏做一次 `Backup`，原样保留 `.nx_save_meta.bin` 与目录结构——这是 JKSV 识别导入包的唯一凭据。
3. **DBI `7: Saves/Installed games/...` 是只读虚拟树**，不能绕过 JKSV 直接写；写入一律走 SD 卡 `/JKSV/<游戏名>/<文件夹>/`。
4. **JKSV 目录名必须与 JKSV 自己生成的完全一致**（例如 Slay the Spire 是 `JKSV/Slay the Spire`，不带 titleID）。

## JKSV 导入包最小结构

```text
JKSV/<JKSV显示的游戏名>/<备份文件夹名>/
├── .nx_save_meta.bin     # 86B，JKSV 生成，含 titleID/账号/时间，直接复用
└── <游戏原始存档层级>/...
```

## 传输通道（macOS + DBI MTP）

- macOS Finder 原生不支持 MTP，需 [OpenMTP](https://github.com/ganeshrvel/openmtp)；默认 **Kalam 模式**与 DBI 拖放不兼容，必须切 **Legacy Mode**。
- 批量/脚本传输用本仓库的 libmtp C 工具：

```bash
./scripts/setup_libmtp.sh          # 拉 Homebrew libmtp 1.1.23 bottle，修 libusb 依赖，编译 5 个工具
export DYLD_LIBRARY_PATH=/tmp/libmtp-bottle/libmtp/1.1.23/lib
BIN=/tmp/libmtp-bottle/libmtp/1.1.23/bin

$BIN/mtp-filetree > /tmp/switch_tree.txt                    # 权威完整目录树
$BIN/mtp_gettree get "<包名>/" /tmp/local_out               # 下载整棵备份
$BIN/mtp_upload_tree "=JKSV/<游戏名>" "<新包名>" /path/pkg  # 递归上传（= 精确匹配父目录）
$BIN/mtp_delpath "JKSV/<游戏名>/<误传目录>"                  # 权威删除
```

**libmtp 关键坑**：`LIBMTP_Get_First_Device()` 后再调 `Get_Files_And_Folders` 会报 `tried to use LIBMTP_Get_Files_And_Folders on a cached device!`。权威做法是 `LIBMTP_Detect_Raw_Devices()` → `LIBMTP_Open_Raw_Device_Uncached()` → `LIBMTP_Get_Storage()`（SD 卡 storage ID 是 **65537**，不是 1）→ 递归 `LIBMTP_FILES_AND_FOLDERS_ROOT`。DBI 每次会话对象 ID 都会漂移，判断真实文件数与删除一律以单次会话的权威递归树为准。

上传后**必须回读 MD5 校验**，再在 Switch 打开 JKSV → 选游戏 → Restore → 选新文件夹 → 进游戏验证。

## Persona 3 Reload：PC → Switch

Steam 存档 `SaveDataXXX.sav` 是加密的（魔数 `0x0B650015`），先解密得明文 GVAS：

```python
KEY = b"ae5zeitaix1joowooNgie3fahP5Ohph"
def dec(b, k):
    x = b ^ k
    return ((x >> 4) & 3) | ((x & 3) << 4) | (x & 0xcc)
plain = bytes(dec(b, KEY[j % len(KEY)]) for j, b in enumerate(data))
```

**但解密后不能直接用**：两侧 GVAS 头（0x000–0x593）、类名 `/Script/xrd777.XRD777SaveGame`、哨兵 ID 数值都一致，且共用同一套数字 ID 空间，但 `SaveDataArea` 序列化完全不同：

| 平台 | `SaveDataArea` 布局 |
|---|---|
| PC Steam | 约 26,000 条 49 字节 `UInt32Property` 稀疏记录 `(ID, value)` |
| Switch | 单个 `ArrayProperty(ByteProperty)`，自 `0x9c2` 起 917,888 字节 = **229,472 个 u32，直接以 ID 为下标** |

详见 [references/p3r_format.md](references/p3r_format.md)。转换脚本以你自己 Switch 端 JKSV 备份出的可显示存档为模板，保证 GVAS 头、类名、数组尺寸和 meta 不变：

```bash
python3 scripts/p3r_pc_to_switch.py \
  <Switch模板SaveData001> <解密后的PC SaveData001> <输出SaveData001>
```

### ⚠️ 第一优先检查：DLC 冲突

P3R 读档时校验存档引用的 DLC，缺失则弹「此保存资料内含有未安装的下载内容，因此无法载入」。典型表现：**JKSV 里 15 个槽都有，但游戏内进度不变、双击读档报错**。此时不要再折腾转换或传输，问题在存档来源。

- 部分「100% 完美存档」要求额外 DLC（如 P5R/P4G 人格面具包、BGM 包），Switch 本体没装就必然失败。
- 改用明确标注 **NO DLC** 的存档来源；或按 ID 白名单融合：以 NO-DLC 存档的 ID 集合为白名单，仅用 DLC 存档覆盖「双方都存在的 ID」，丢弃 DLC 专属 ID（实测一次可丢弃 6,561 个），继承等级/金钱/社群/道具等共有进度且不引入 DLC 引用。
- GameBanana 直链取法（无需解析混淆页面）：`curl -sL -A "Mozilla/5.0" "https://gamebanana.com/apiv11/Mod/<modid>/Files"` → 取 `_sDownloadUrl`；RAR5 用 `bsdtar -xf` 解压。

**实机验证**：2026-12-24，Switch OLED 上 `NoDLC_AllSLinks` 15 槽恢复后读档成功，证明 PC→Switch 结构转换链路闭环。

## 排障表

| 现象 | 根因 | 处置 |
|---|---|---|
| Finder 看不到 DBI 盘 | MTP 协议，Finder 不支持 | 用 OpenMTP **Legacy Mode** |
| OpenMTP 拖入 `5: SD Card Install` 无反应 | Kalam 模式不兼容 DBI | 切 Legacy Mode |
| `cached device` 报错 | `Get_First_Device()` 留下 cached 标志 | 用 `Open_Raw_Device_Uncached` + `Get_Storage`（SD=65537） |
| 文件数莫名翻倍 | 跨会话 ID 漂移，ID 范围索引读到旧条目 | 以单次权威递归树 `mtp-filetree` 为准 |
| 跨会话上传后找不到文件 | DBI 对象 ID 漂移 | 同一会话内 mkdir + send file |
| JKSV 报无 meta / 恢复项不显示 | 缺 `.nx_save_meta.bin` 或目录名不匹配 | 先由 JKSV 备份一次，原样复用结构与 meta |
| 误传目录 | `strstr` 子串匹配到相似目录名 | 父目录用 `=` 前缀精确匹配 |
| P3R 恢复后游戏内 0 个存档 | PC 扁平 `UInt32Property` ≠ Switch 稠密 `ArrayProperty` | 用 `p3r_pc_to_switch.py` 做结构适配 |
| P3R 15 槽都显示但读档提示「未安装的下载内容」 | 存档来源带 DLC 引用，Switch 端未装 DLC | 换 NO DLC 存档；或按 ID 白名单融合，丢弃 DLC 专属 ID |
| Slay the Spire 只覆盖 JSON 后角色未解锁 | 缺 `preferences/` 层级与 `.nx_save_meta.bin` | 以最新 JKSV 备份为底，只覆盖解锁相关 JSON，保留 `STSSaveSlots` / `saves/` 与 meta |

## 开源生态

- `ns-cross-save-games.github.io`：跨平台存档兼容清单（含中文）
- `NS-cross-save-games/NS-PC-Save-Transfer`：浏览器端插件式转换器（Balatro / Disco Elysium / 巫师3 / P3R）
- `anyiim/P3R-Save-Editor`、`P3R-Save-EnDecryptor`、`trumank/uesave-rs`：P3R 单机改档与加解密，**不做 PC↔Switch 跨平台结构转换**

## License

MIT
