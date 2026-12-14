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

## 场景节点

[SceneBasicNodeContractTest.cpp](../Tests/SceneBasicNodeContractTest.cpp) 检查 Node、Object、Sprite 的新建初值、缺字段加载、保存重开和未知类型处理。[SceneMediaNodeContractTest.cpp](../Tests/SceneMediaNodeContractTest.cpp) 检查 Label、Spine、FrameAnimation 的创建尺寸、字段往返、非法值过滤和预览变量的撤销历史。

用 `.layer` 副本手动检查以下操作。

1. 从层级菜单依次新建上述六类节点，核对名称、尺寸和锚点。确认 Object 下不能添加子节点。另打开省略尺寸的文件，检查加载时没有套用新建尺寸。
2. 修改 Sprite 渲染模式、Label 文本和 Spine 资源，核对属性与预览。逐次修改 Object 属性表并撤销，确认每次只回退一次修改。保存重开后核对字段和预览。
3. 修改嵌套的 Frame Animation 节点的预览变量，保存后再改一次。撤销到保存值时脏标记应消失，再撤销到保存前时应重新出现。切换标签，检查未提交的输入草稿不会带到另一文档。

## 预览目标与帧归属

[PreviewRenderTargetTest.cpp](../Tests/PreviewRenderTargetTest.cpp) 检查目标容量请求、扩容和不可复制约束。[PreviewFramesTest.cpp](../Tests/PreviewFramesTest.cpp) 检查帧引用计数、移动和替换时的释放以及播放延迟下限。[FrameGeometryTest.cpp](../Tests/FrameGeometryTest.cpp) 检查帧角点变换与 UV 计算。

使用 Scene、ANI 和 Box 文件副本手动检查：

1. 在两个场景标签分别播放不同的 Frame Animation，切换标签并暂停其一。确认预览帧和播放状态随各自场景，不串到另一标签；编辑节点后检查运行时预览同步。
2. 在 ANI 与 Box 中打开同一动画，逐帧对照位置、尺寸、旋转帧和纹理边缘。Box 按像素边界显示，ANI 按引擎半纹素设置显示；缩放与平移画布不应改变帧数据或播放头。
3. 在 Box 分别预览 ANI 与 Spine，拖动时间轴、逐帧和播放后检查画面及轨道键都跟随 Box 播放头。切换 Box 标签，确认播放头隔离；更换 Spine 动画或资源并关闭文档，检查预览可继续显示且无旧画面残留。
4. 逐步放大预览区域并跨过当前纹理容量，再缩小并切换场景和 Spine 预览。确认只在容量不足时扩容，纹理尺寸与显示区域匹配，反复切换没有残留帧或 Renderer 资源错误。

## 停靠窗口与输入归属

[EditorInputRoutingTest.cpp](../Tests/EditorInputRoutingTest.cpp) 覆盖文本撤销、保存拦截、全局撤销单次分派和弹窗拦截。[EditorSceneInputRoutingTest.cpp](../Tests/EditorSceneInputRoutingTest.cpp) 覆盖场景删除键的焦点归属、文本与模态框拦截，以及撤销后按住方向键的行为。

用文件副本并排停靠画布、层级和属性窗口，手动检查以下操作。

1. 聚焦层级窗口，将鼠标移到画布上滚轮缩放，再平移画布。检查相邻窗口没有跟随滚动，画布外滚轮不改变缩放。仅悬停画布时按 `Delete`，检查只有焦点窗口处理一次。
2. 在属性文本框输入后按 `Ctrl+Z`、`Ctrl+S`，检查只撤销文本、文档未保存。退出输入后再撤销，检查文档只回退一步。
3. 从其他窗口拖动控件经过画布，检查画布不会接管拖动、平移视图或移动节点。
4. 在两个有独立修改的标签间切换，立即撤销或保存，检查只影响当前标签，后台文档和历史不变。

## 多标签与重载

用两份同类文件副本 A、B 手动检查。分派顺序和后台关闭通知见 [DocumentEditorLifecycleTest.cpp](../Tests/DocumentEditorLifecycleTest.cpp)，待确认期间同路径重开的用例见 [DocumentCloseServiceTest.cpp](../Tests/DocumentCloseServiceTest.cpp)。

1. 在 A、B 设置不同的 Box 选区和播放头、ANI 选帧、Motion 筛选条件或行为树视图。快速切换，检查内容区、属性区和底栏是否立即对应当前标签。关闭后台 A，确认 B 不变，重开 A 后没有旧会话。
2. 在 A 拖动 Box 框、时间轴键或 ANI 帧变换时切到 B，再松开。确认 B 的数据和撤销历史不变。在 A 重载后重新编辑，确认新操作可单独撤销。
3. 从 A 复制 Box 轨道或键，在 B 粘贴。另用 Layer 复制子节点，先在 A 默认粘贴并检查父节点和偏移，再关闭 A，在 B 和重开的 A 默认粘贴，检查节点位于根下且没有额外偏移。
4. 在 Layer 中用方向键移动节点，切走再切回，检查一次撤销能恢复位置。外部修改副本后重载，确认预览刷新，旧拖动不会改写新内容。

相关会话用例见 [BoxEditorSessionTest.cpp](../Tests/BoxEditorSessionTest.cpp)、[AnimationMotionEditorSessionTest.cpp](../Tests/AnimationMotionEditorSessionTest.cpp)、[BehaviorTreeDocumentEditorTest.cpp](../Tests/BehaviorTreeDocumentEditorTest.cpp) 和 [SceneLayerSessionTest.cpp](../Tests/SceneLayerSessionTest.cpp)。

## 保存与关闭

相关用例见 [Tests/AtomicFileTest.cpp](../Tests/AtomicFileTest.cpp)、[Tests/DocumentSaveTest.cpp](../Tests/DocumentSaveTest.cpp) 和 [Tests/DocumentCloseServiceTest.cpp](../Tests/DocumentCloseServiceTest.cpp)。

用文件副本手动检查以下操作。

1. 分别修改 Ani、Box、Motion、Layer、BehaviorTree、Text，保存后重开，核对修改和脏标记。用同名文件测试 `CreateNew`，确认原文件未被覆盖。
2. 让目标目录不可写，尝试保存。检查错误提示、原文件内容和未保存修改，确认目录中没有残留临时文件。恢复权限后重试。
3. 对有修改的文档分别执行 `Close`、`Reload`，逐次试取消、放弃和保存。取消应保留编辑内容，放弃应保留磁盘原文，保存后再执行请求。
4. 修改两份文档，让后一份无法保存。从编辑器菜单退出并选择保存，确认退出中止，前一份已落盘，后一份仍有脏标记。
5. 保留未保存修改，更改需要重启的设置，在重启前的文档确认框中取消。确认编辑器继续运行，磁盘上的设置未变。
6. 同时打开已保存和未保存的文档，执行“关闭全部”，确认仅关闭没有未保存修改的标签。
