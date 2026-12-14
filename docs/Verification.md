# 编辑器回归验证

## macOS 构建与 doctest

在 `AxmolFighter-Editor/` 下设置好 `AX_ROOT`。首次构建或增删源文件时，先执行配置命令，避免 Xcode 在本次链接时仍使用旧文件列表。仅修改已有文件时可跳过第一行。

```sh
cmake -S . -B build -G Xcode -D_AX_TESTS=ON &&
cmake --build build --config Debug --target AxmolFighter-Editor AxmolFighter-Editor_test &&
  build/bin/AxmolFighter-Editor_test/Debug/AxmolFighter-Editor_test.app/Contents/MacOS/AxmolFighter-Editor_test
```

记录退出码和 doctest 汇总，区分通过、失败和跳过。`AX_AI_TREE_ROUNDTRIP` 指向可改写的 `monster.btree` **副本**，`AX_AI_TREE_TRACE` 指向[离线 TSV](../README.md#离线查看-ai-跟踪)。未提供相应输入时，单独注明未验证的外部样本。

## 首批重构验证记录

macOS arm64、Xcode Debug、Axmol `0046cb4e7`。编辑器基线 `a0dd1a3` 通过 42 个用例、2447 条断言，未提供行为树副本，跳过 1 个用例。合入 6 个新用例后，使用 `monster.btree` 临时副本完成往返测试，49 个用例、2641 条断言全部通过。两次均未提供外部 TSV，均有 `Content` 路径查找提示。以下手动检查未计入自动化结果。

阶段 2 在同一环境构建编辑器和测试目标，59 个用例、2846 条断言全部通过。行为树临时副本已改写，源文件内容保持不变。

阶段 3 在同一环境构建两个目标，61 个用例、2919 条断言全部通过。面板测试覆盖 11 个面板的菜单、默认显隐和 9 个窗口的停靠顺序。尚未手动验证实际窗口布局。

## 按改动选回归点

| 范围 | 现有测试（`Tests/`） | 手动检查（使用副本） |
| --- | --- | --- |
| BoxInspector 与 BoxTimeline | [BoxEditActionsTest.cpp](../Tests/BoxEditActionsTest.cpp)、`BoxTrackOperationsTest.cpp`、`BoxEditorSessionTest.cpp` | 从属性区、时间轴按钮和 K 键加键，检查首键默认框、前键继承、同刻替换和选区。拖键后检查排序和撤销。 |
| Box 画布 | [BoxCanvasDragTest.cpp](../Tests/BoxCanvasDragTest.cpp)、`DocumentEditHistoryTest.cpp` | 分别移框和拖边缩放，确认每次只改原键，能一步撤销，再重做并保存重开。 |
| 共用控件与帧几何 | `AssetDragPayloadTest.cpp`、`PropertyEditTest.cpp`、`FrameGeometryTest.cpp` | 拖放资源并连续修改属性，检查目标和数值。用同一动画对照 ANI 与 Box 预览中同帧的位置和尺寸。 |
| 场景和图层 | `LayerSerializationTest.cpp`、`LayerHistoryTest.cpp`、`DocumentGenMetaTest.cpp` | 打开含节点和形状的 `.layer`，修改后保存重开。核对位置、尺寸、颜色和 `meta`，检查原文件缺省字段的显示值。 |
| 面板菜单与默认布局 | `PanelCatalogTest.cpp` | 使用默认布局启动，分别核对菜单顺序、停靠顺序和初始可见性。切换文档，检查底栏是否重复，并用菜单隐藏和重新显示面板。 |
| 注册与标签 | `BuiltinDocumentFeaturesTest.cpp`、`DocumentEditorLifecycleTest.cpp`、`DocumentRegistryTest.cpp` | 同一份 JSON 内容分别存为 `.btree` 和 `.json`，用有效树确认 Behavior Tree 与 Text 分流。切换两个同类标签再切到异类，检查选区、预览和底部面板。 |

涉及保存时，再用不可写目标检查失败提示和脏状态。保存失败后文档应保留未保存的修改。
