# Persona 3 Reload 存档格式对照（实测 2026-12-24）

样本：
- Switch 自有可显示存档：`920,399 B`，MD5 `c841d287f23fce3ca0fc5cbf2216261c`
- GameBanana 100% Steam 存档解密后：`1,299,106 B`，MD5 `883f1f6acae6221faf6e19b1cd9d2b97`

## 共同头部（0x000–0x593，逐字节一致）

- `0x000` `GVAS`
- `0x004` `SaveGameFileVersion = 2`
- `0x008` `PackageFileVersionUE4 = 522`
- `0x00c` `4` / `0x010` `27` + 27B `++UE4+Release-4.27` 引擎版本串
- `0x02d` `CustomVersionFormat = 3`，`0x031` `CustomVersionCount = 67`，随后 67×20B GUID+版本
- `0x571` `1e 00 00 00` + `/Script/xrd777.XRD777SaveGame`
- `0x593` 起是属性列表，第一个属性 `SaveDataHeadder`（游戏源码拼写如此），内部含 `GameName`、`SaveSlotName`、`FirstName`×4、`LastName`×4、`Month`、`Day`、`Week`、`TimeZone`、`FldMajorID`、`FldMinorID`、`PlayerLevel`、`PlayTime`、`Age`。

## 关键差异：`SaveDataArea`

| 平台 | 序列化形式 | 大小 |
|---|---|---|
| PC Steam（解密后） | 26,459 条重复 `UInt32Property`，每条固定 49B：`0d 00 00 00 "SaveDataArea\0"` + `0f 00 00 00 "UInt32Property\0"` + `04 00 00 00` + `00` + `ID(u32)` + `00` + `value(u32)` | ~1.30 MB |
| Switch | 单个 `ArrayProperty` / `ByteProperty`，属性数据从 `0x9c2` 起，共 `917,888 B = 229,472 × u32`，**ID 直接作为数组下标** | 920,399 B 整文件 |

## ID 空间一致性证据

两侧在结构性哨兵 ID 上数值完全相同：
`[0]=5, [1]=65536, [2]=1, [3]=384, [100]=65537, [101]=2, [102]=384, [199]=65538, [200]=1, [201]=640, [216]=131071, [362]=65539, [400]=65541 ...`

PC 非零记录 26,459 条，最大 ID 215,219 < 229,472，可全部落入 Switch 稠密数组。

## 转换算法

```python
arr = bytearray(917888)
for (rid, val) in pc_flat_records:
    if rid < 229472:
        struct.pack_into('<I', arr, rid * 4, val)
switch_out = switch_template[:0x9c2] + arr + switch_template[0x9c2 + 917888:]
```

`switch_template` 使用用户自己刚备份且游戏内能显示的 `SaveData001`，因此 GVAS 头、Headder、数组长度字段、尾部 `None` 终止符全部合法。

## 相关开源资料

- `trumank/uesave-rs#37`：P3R GVAS 同名重复属性与 padding 问题
- `anyiim/P3R-Save-Editor`：明确记载 49B 固定 `SaveDataArea` 记录布局与 Steam 加密密钥
- `RealDarkCraft/persona-3-reload-save-editor`：早期 P3R 存档 ID 变更提醒
- `save-editor.com`：P3R Steam 加解密转换器
