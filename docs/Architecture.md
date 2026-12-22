# 编辑器架构与目录

以下路径相对 `Source/`。从 [app/EditorRuntime.cpp](../Source/app/EditorRuntime.cpp) 查启动流程和服务，从 [app/BuiltinDocumentFeatures.cpp](../Source/app/BuiltinDocumentFeatures.cpp) 查扩展名、资源工厂和文档编辑器。行为树只匹配 `.btree`，忽略大小写。`.json` 走 Text。

## 当前实现

`framework/documents/DocumentRegistry` 管理打开的文档。每份文档持有自己的数据和保存状态，同类型标签共享编辑器实例。编辑器按 `DocumentId` 区分各标签的交互状态。文档注册、关闭/重载、编辑历史和生成元数据都归 `framework/documents/`。

资产浏览器扫描分为两个阶段。`AssetTreeScan` 第一阶段递归列出目录、文件和挂载来源，同时记录准确的目录总数；第二阶段复用 listing tree，按 `hardware_concurrency` 限定的工作线程并行运行扫描器处理各目录自身的文件，每完成一个目录递增进度，最后按 listing 顺序串行拼接子目录并排序，结果与串行扫描一致。扫描器无状态，每个目录独占自己的 `AssetScanContext`，因此可跨线程共享。`Workspace::listDirectory` 每个挂载点只检查一次目录并遍历一次，同时返回目录自身来源和直接子项（文件或目录）的来源，子目录来源随 listing 向下传递，无需逐目录再查询。加载遮罩在列目录阶段显示不确定进度条，之后显示已完成目录数与总数。

## 阶段 2 的 Box 编辑边界

| 共用实现 | 调用方与边界 |
| --- | --- |
| [BoxTrackOperations](../Source/features/combat/domain/BoxTrackOperations.h) | 处理前键继承、排序和同刻替换，返回键索引。 |
| [BoxEditActions](../Source/features/combat/session/BoxEditActions.h) | 属性区和时间轴共用的编辑入口，协调轨道、关键帧和事件修改、文档历史与会话选区。 |
| [BoxCanvasDrag](../Source/features/combat/session/BoxCanvasDrag.h) | `BoxEditor` 负责画布命中和坐标转换。拖动开始时锁定原键和框，移动或缩放结束时提交一次编辑。 |
| [BoxInspector](../Source/features/combat/ui/BoxInspector.h) | 绘制属性区，管理连续输入的事务和临时值。 |
| BoxTimeline | 绘制时间轴，处理播放头、快捷键和拖键交互，调用 `BoxEditActions` 修改键。 |

## 阶段 3 的面板菜单与默认布局

`framework/panels/PanelCatalog.h` 定义 `editor::panel_id` 常量和 `PanelDescriptor`。`app/BuiltinPanels.cpp` 的 `makeBuiltinPanels` 将固定面板与已注册文档编辑器提供的底栏合并，分别维护菜单顺序和默认停靠顺序。

启动时先注册文档编辑器，再生成面板目录，调用 `applyDefaults` 设置初始可见性。模块装配顺序由 `app/BuiltinModules.cpp` 维护，独立于菜单和停靠顺序。

## 阶段 4 的文档保存与关闭

Ani、Box、Motion、Layer、BehaviorTree、Text 六类文档通过 [AtomicFile.h](../Source/infrastructure/filesystem/AtomicFile.h) 的 `publishFile` 保存。先在目标目录写完临时文件，再用 `Replace` 原子替换目标，或用 `CreateNew` 新建并拒绝覆盖同名文件。失败时清理临时文件，保留原文件和文档的未保存状态。

[DocumentCloseService](../Source/framework/documents/DocumentCloseService.h) 在编辑器执行 `Close`、`Reload`、`Exit`、`Restart` 前检查未保存的修改。保存失败时中止请求，批量保存中已成功的文件不回滚。取消设置触发的重启时，新设置不写入磁盘。“关闭全部”仍跳过有未保存修改的文档。

## 阶段 5 的文档身份与会话

[DocumentRegistry](../Source/framework/documents/DocumentRegistry.cpp) 为新登记的文档分配非零 [DocumentId](../Source/framework/documents/IEditorDocument.h)，在该注册表内不重复使用。激活已有标签、标签移位和原地重载都保留 ID。关闭后重开同一路径会获得新 ID。待确认的关闭和重载请求按 ID 查找目标，重载另存请求时的路径用于读盘。目标已关闭时，请求失败并清除，不影响新标签。退出和重启没有单文档目标。

[DocumentEditorRegistry](../Source/document_editors/DocumentEditorRegistry.cpp) 在更新、绘制内容区、属性区和底栏前通过 `synchronizeActiveDocument()` 同步活动文档。若更新后又切换标签，同帧首次绘制前就会调用旧编辑器的 `onDeactivate()`，同类标签之间也一样。后续绘制不会重复停用或补调 `update()`。

同步时，注册表还会对比上次观察到的文档列表。每个已消失的 ID 都会向所有已注册编辑器发送一次 `onDocumentClosed(context, id)`，包括关闭后台标签的情况。此时文档可能已销毁，编辑器按 ID 清理相应会话。

| 状态 | 切换标签时的处理 |
| --- | --- |
| Box | [BoxEditorSessionService](../Source/features/combat/session/BoxEditorSessionService.h) 按文档保存选区、播放头和播放状态，供画布、属性区和时间轴共用。轨道和关键帧剪贴板可跨标签使用。 |
| ANI、Motion、行为树 | 分别按文档保存帧选择与播放状态、动作选择与筛选条件、树视图状态。 |
| Layer | 视图、工具和预览按文档隔离。[场景节点剪贴板](../Source/scene/SceneNodeClipboardService.cpp) 保存节点副本和来源 ID，关闭来源后仍可粘贴。默认粘贴到原文档时沿用原父节点并偏移 `(16, -16)`，跨文档或同路径重开后默认粘贴到根节点，不加偏移。 |

## 阶段 6 的键盘输入归属

通过 [core/ShortcutRouting](../Source/core/ShortcutRouting.h) 判断当前帧的键盘归属。应用失焦、文本输入、控件处于活动状态或弹窗打开时，暂停面板和全局快捷键。普通面板获得焦点时也可能设置 `WantCaptureKeyboard`，不能单凭它拦截快捷键。

- 面板在 `Begin` 与 `End` 之间提交相关控件后调用 `canRouteFocusedPanelShortcut()`。默认包含子窗口，鼠标悬停不会转移键盘焦点。
- [EditorRuntime](../Source/app/EditorRuntime.cpp) 在工具绘制完成后调用模块的 `onAfterImGuiRender()`。全局保存、撤销等命令在此阶段调用 `canRouteGlobalShortcut()`，按本帧的输入状态和活动文档分派一次。

## 阶段 7 的场景节点职责

| `scene/` 下的入口 | 职责 |
| --- | --- |
| `model/SceneNodeDefinition` | 定义类型顺序、显示名、默认名称、新建初值和能否添加子节点。 |
| `model/SceneNodeRules` | 供属性区和加载逻辑共用，统一处理 Sprite 渲染与混合模式、Object 类型和帧动画变量名。 |
| `codec/` | 递归读写节点公共字段，按类型处理专属字段。保存、历史快照和脏状态比较共用节点写入逻辑。 |
| `inspector/SceneNodeInspectorState` | 管理属性草稿、编辑归属和输入版本。 |
| `node_editors/` | 绘制属性组，处理依赖引擎的尺寸测量和预览创建、更新。 |
| `SceneDocument` | 修改节点树，管理选区、事务和撤销历史。历史快照记录选区和下一个序号，脏状态比较忽略这两项。 |

## 阶段 8 的预览目标与帧归属

| 入口 | 预览目标与状态归属 |
| --- | --- |
| `scene/runtime/ScenePreviewRuntime` | 按场景文档同步节点树并渲染到场景专属 RenderTexture。场景节点的动画时钟随运行时更新，文档 ID 与内容版本用于同步。 |
| `animation/FrameAnimationEditor` | ANI 会话按文档保存选帧、播放状态和帧时间；预览只显示当前会话，不把播放头写入 ANI 数据。 |
| `features/combat/session/BoxEditorSessionService` | 按 Box 文档保存播放头与播放状态，并驱动动画预览。`AnimationPreviewController` 提供 ANI 帧或 Spine 画面。Box 时间轴按播放头选取轨道键。 |
| `runtime/axmol/PreviewFrames`、`runtime/axmol/PreviewRenderTarget` | 前者持有已解析帧资源及帧数据，跨 tick 保持有效；后者按需扩容并管理 RenderTexture 生命周期。 |

ANI 与 Box 共用 [FrameGeometry](../Source/animation/FrameGeometry.h)：Box 画布按像素边界取 UV，帧动画预览遵循引擎半纹素设置。不要把画布框选、时间轴选帧和播放时钟混为同一状态。

RenderTexture 按轴扩容。容量不足时取请求尺寸与原容量 1.5 倍中的较大值，向上对齐到 256 像素。场景目标直接释放纹理。Spine 目标释放前清理 Renderer 队列，该操作不清除 ImGui 绘制列表。

## 跨功能复用

| 共用实现 | 调用方与边界 |
| --- | --- |
| `ui/widgets/` | 各面板复用资源拖放和属性控件，具体编辑操作由调用方处理。 |
| [FrameGeometry](../Source/animation/FrameGeometry.h) | ANI 与 Box 共用帧顶点变换和 UV 计算。ANI 遵循引擎半纹素开关，Box 使用像素边界。 |
| `infrastructure/serialization/SceneJson.h` | `scene/codec/` 与 `documents/LayerDocument.cpp` 共用 JSON 字段读取及向量、尺寸、颜色读写。节点结构由前者处理，图层形状由后者处理。 |

## 目录与构建边界

当前主要分层如下；尚未迁移的功能继续由现有目录承载。

- `foundation/` 放纯基础代码；`framework/documents/` 放文档身份、注册、关闭、历史与元数据。
- `runtime/axmol/` 放依赖 Axmol 的预览资源，包括 `PreviewFrames` 与 `PreviewRenderTarget`。
- `features/combat/domain/` 放 Box 类型与轨道规则；`features/combat/session/` 放 Box 编辑操作、画布拖动与按文档会话；`features/combat/ui/` 放编辑器界面与投影。
- `app/` 负责组装，`infrastructure/` 放共享文件与序列化适配；其他尚未迁移的功能仍在现有 `animation/`、`documents/`、`scene/`、`ui/` 等目录。

`cmake/modules/EditorSources.cmake` 按 foundation、framework、infrastructure、runtime、features 和剩余模块收集源文件，供应用与测试目标共用。CMake target `check_editor_architecture` 执行 `cmake/CheckArchitecture.cmake`，按已配置规则检查源代码中的直接字面 include：纯领域/文档/场景层的依赖边界，以及 Axmol runtime 不依赖界面层的边界。检查会优先把存在的 quoted include 解析为相对源文件目录的文件；其他 include 按 include 字面路径规范化后分类。它不检查传递依赖或宏生成的 include，也不完整模拟编译器的头文件搜索顺序。
