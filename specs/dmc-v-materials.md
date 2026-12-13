---
id: dmc-v-materials
title: DMC5 三角色 PBR 材质还原
status: confirmed
created: 2026-10-26
blast_radius:
  - Plugins/GameFeatures/DMC_V_Assets/Content/Characters/_Legacy/Dante/Materials/**
  - Plugins/GameFeatures/DMC_V_Assets/Content/Characters/_Legacy/Nero/Materials/**
  - Plugins/GameFeatures/DMC_V_Assets/Content/Characters/_Legacy/Vergil/Materials/**
  - Plugins/GameFeatures/DMC_V_Assets/Content/Characters/_Legacy/Dante/Textures/**
  - Plugins/GameFeatures/DMC_V_Assets/Content/Characters/_Legacy/Nero/Textures/**
  - Plugins/GameFeatures/DMC_V_Assets/Content/Characters/_Legacy/Vergil/Textures/**
---

# DMC5 三角色 PBR 材质还原

## 背景

`dmc-v-import` 已完成三角色模型/骨架/动画导入（1777 段），但 48 个材质槽全部指向
`/Engine/EngineMaterials/WorldGridMaterial`（默认灰格）。源 FBX 只关联了基础色贴图——
ReExtractor README 明确写着「RE Engine 材质不能通过 FBX 完整还原，FBX 主要用于模型、
骨架和动画交换」。

贴图资源本身完整，位于 `E:/GitHub/ReExtractor/output/DMC5/export/textures`：
`_ALBM` 529 张、`_NRMR` 450 张、`_ATOS` 414 张、`_NRM` 62 张、`_MSK` 23 张、`_EM` 4 张，
共 1639 张 / 5.7 GB。

## 目标

在 UE 内还原三个角色的 PBR 观感，分五阶段推进。

### 阶段 1：贴图导入

- 只导入三角色模型实际引用的贴图（按材质槽名匹配），不导全量 1639 张
- 落到 `Characters/_Legacy/<Role>/Textures/`（原生资产的参照隔离区；2026-11-12 清理
  1890 个转发桩后实体只存在于 `_Legacy` 下，非 `_Legacy` 路径会直接加载失败）
- 贴图与骨骼无关，重构版（`Content/Mannequin/<Role>/`）**直接引用**这里的贴图与
  `/DMC_V_Assets/Materials/` 下的 `MI_<Role>_*`，不复制第二份
- 压缩设置：albedo = sRGB/BC7，normal = 非 sRGB/BC5，其余线性
- 命名保持源文件名

### 阶段 2：通道语义确认

写材质前必须用数据确认 RE Engine 的通道打包规则，禁止凭印象假设：

- `_ALBM`：RGB 是否即 base color，A 通道用途
- `_NRMR`：RGB 是否 normal，A 是否 roughness
- `_ATOS`：各通道含义（候选 AO / opacity / specular / translucency）
- `_MSK`、`_EM` 的用途

判定方法：抽样统计各贴图各通道的直方图、均值、极值，结合语义特征推断——例如 normal
的 RGB 应围绕 0.5 对称分布、AO 应为灰度且偏亮、opacity 应接近全 1 或有明确镂空区域。
本阶段产出必须包含支撑结论的实测数据，不能只给结论。

### 阶段 3：基础 PBR 材质

- 父材质 `M_DmcBase`：BaseColor / Normal / Roughness / Metallic / AO 五个参数
- 每个材质槽建 MaterialInstance，按槽名匹配贴图并设参
- 48 个槽全部绑定，不得残留 WorldGridMaterial
- 缺失通道必须显式给合理默认值，不得留空导致黑面

### 阶段 4：特殊材质

- 皮肤：Subsurface Profile
- 头发：anisotropy 或各向异性高光近似
- 眼睛：折射或双层高光近似
- 布料 / 金属：由 roughness、metallic 贴图驱动

### 阶段 5：光照与观感对齐

- 建参考对比场景（固定机位与光照）
- 调整后处理与 LUT 逼近 DMC5 观感
- 本阶段以主观对比为准，不设机械验收

## 验收标准

- 阶段 1–3 完成后：48 个材质槽全部指向非 WorldGridMaterial 的材质，且每个材质至少
  base color 贴图已正确赋值
- 阶段 2 产出：通道规则说明 + 支撑它的实测数据
- 阶段 4 完成后：皮肤、头发、眼睛三类各有可对比样本
- 全程不得修改任何 AnimSequence、Skeleton、SkeletalMesh 的骨骼与权重数据

## 约束

- 不改写 `E:/GitHub/ReExtractor/output/` 下的源文件
- 不重新导入动画
- 网格仅在材质赋值需要时改动材质槽，不得改变几何或权重
- 贴图只导入模型实际引用的，避免重演全量越界产物

## 未解决问题

- DMC5 的 `_NRMR` / `_ATOS` 通道语义待阶段 2 确认
- ReExtractor v1.4.11 声称支持法线/金属度/粗糙度导出，但只在 DD2 上验证过；
  DMC5 的 FBX 是否已包含这些通道引用需要实测
