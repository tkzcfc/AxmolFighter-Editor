# AxmolFighter-Editor

维护手册 · [架构与目录](docs/Architecture.md) · [新增功能](docs/FeatureGuide.md) · [回归验证](docs/Verification.md)

## 资源工作空间

默认从 [Workspace.json](Workspace.json) 加载挂载列表，目录相对配置文件解析。客户端 `Content` 在 `/` 下只读，`Assets/mugen/` 下的 `box`、`motion`、`map` 和 `ai_trees` 分别挂在 `/mugen/` 下的同名目录，允许编辑。地图 `.layer` 的唯一源文件位于 `Assets/mugen/map`；发布游戏数据时会校验并同步到客户端 `Content/mugen/map`，运行时仍从 VFS `/mugen/map` 加载发布副本。编辑器自己的字体和界面资源仍由原生搜索路径加载。

在设置的 Workspace 中增删、排序挂载点并设置读写权限，排在前面的同名资源优先。点击 Apply 时若有未保存的文档，可选择保存、放弃或取消。应用后刷新工作空间，无需重启。个人挂载列表写入 `Workspace.local.json`，不提交到 Git。资产浏览器可切换合并视图和单独挂载点，检查同名文件来源。只读文件需先调整挂载权限才能编辑。已有资产写回原位置，新建资产有多个可写位置时选择目标。

`Source/workspace` 和 `Source/3rd/vfs` 同时编入编辑器和配置转换器。生成及发布参见 [转换器说明](../AxmolFighter-Tools/config_converter/README.md#游戏数据发布)。

## 怪物行为树

1. 默认工作区已将 `Assets/mugen/ai_trees` 挂载到 `/mugen/ai_trees`。如使用本地覆盖，在 `Editor Settings` → `Workspace` 确认该挂载存在且可写。
2. 打开 `/mugen/ai_trees/monster.btree`，或在 `/mugen/ai_trees/` 下直接新建 Behavior Tree。编辑器只按 `.btree` 扩展名识别行为树，匹配时不区分大小写。新建文件使用小写 `.btree`，内容仍为 JSON v1。`.json` 文件按文本打开。打包只读取 `/mugen/ai_trees/` 直属的 `.btree` 文件。
3. 在 `AxmolFighter-Config/table/ai.lua` 用 `treeId` 选择树，重新打包 `config.bin`。分支限制和 `SubTree` 示例见 [AI 配置指南](../AxmolFighter-Config/AI.md#编辑怪物行为树)。

拖动节点可调整位置，从父节点右侧圆点拖到子节点可更换父节点。中键平移，滚轮缩放，按 `F` 定位选中节点。画布上的位置只影响显示。要改优先级，请选中父节点，在属性面板的「执行顺序」中用上下箭头调整顺序。

将鼠标停在画布上，用 `Ctrl+D` 复制选中节点及其后代，用 `Delete` 删除。要暂时拆开一条边，点击「断开」，重新连好后再保存。编辑操作支持 `Ctrl+Z` 撤销和 `Ctrl+Y` 重做。保存前会重新检查同目录的子树引用。

### 离线查看 AI 跟踪

从 `AxmolFighter-Client` 目录运行以下命令，将输出路径替换为可写的绝对路径。

```sh
TestsHeadless/build/mugen_sim_cli run-ai-room 2010101 --frames 600 --seed 31 --ai-trace /absolute/path/ai.tsv
```

在 Editor 打开对应行为树，展开 `Execution trace`，填入 TSV 路径并点击 `Load`，按实体 `entity` 和逻辑帧 `frame` 筛选。单个文件上限为 32 MiB 和 100 万条记录。`status` 记录节点成功 `success`、失败 `failure`、运行中 `running` 或跳过 `skipped`。跟踪使用展开后的节点 ID，`SubTree` 本身没有运行状态，不能用被引用树的源节点 ID 直接定位各次展开。Editor 只读取离线文件，不连接运行中的战斗。

## 文档扩展指南

以下路径相对 `Source/`。新增可编辑文件可沿 `.box` 的 `BoxAsset`、`BoxDocument`、`BoxDocumentEditor` 三个类追踪。
`app/BuiltinDocumentFeatures.cpp` 集中登记资源工厂和文档编辑器（Layer、帧动画、Box、Motion、Behavior Tree、Text）。`.lua` 由 `TextDocument` 按文本打开。

### 谁持有状态

- `app/EditorRuntime.cpp` 组装服务和模块，通过 `EditorContext` 访问注册表，逐帧驱动模块和活动工具。
- `AssetFileTypeRegistry` 按扩展名识别资源，按 `AssetKind` 创建文档并提供新建菜单项。
- `DocumentRegistry` 持有已打开的文档，管理活动标签、按路径复用、关闭和全部保存。
- 每个文档持有自己的数据、路径和保存状态。支持撤销的文档各自维护编辑历史。`DocumentEditorRegistry` 按文档的具体类型持有编辑器，同类型标签共享一个实例。

### 新增文档清单

1. 在 `asset_browser/AssetKind.h` 增加类型，在 `asset_browser/` 实现对应的 `Asset` 子类。
2. 在 `documents/` 实现 `IEditorDocument`，提供打开、保存、脏状态、显示名、路径和错误信息。
3. 在 `document_editors/` 实现 `IDocumentEditor`，让 `documentType()` 返回 `typeid(具体文档类)`。
4. 在 `builtinDocumentFeatures()` 增加一项，填入类型、扩展名及资源、文档、编辑器三个工厂。
5. 如需新建菜单，补充 `AssetFileCreationDescriptor` 的菜单和弹窗信息、默认文件名、创建后是否打开及 `createDefaultFile`。登记顺序决定新建菜单和底部面板的顺序。

### 更新与面板

- `DocumentEditorPanelsModule` 每帧对活动文档匹配的编辑器调用 `update()`，底部面板关闭时也会更新。
- 活动编辑器实例改变、失去匹配或模块卸载时，旧实例收到 `onDeactivate()`，可在此停止预览、释放临时状态。
- 切换同类型标签不会触发 `onDeactivate()`。在 `update()` 中根据当前文档切换预览和选区，避免沿用上一个标签的状态。
- `ContentModule` 调用 `drawContent()`，`InspectorModule` 调用 `drawInspector()`。
- 可选底部面板由 `bottomPanels()` 声明，提供全局唯一的 `panelId`、非空标题和 `openByDefault`。
  `PanelVisibilityService` 管理开关。只有活动编辑器拥有该面板时，模块才调用其 `drawBottomPanel()`。

### 保存与撤销

- 参照 `BoxDocument`，保存前校验数据，写入成功后才更新已保存快照。失败返回 `false`，通过 `lastError()` 提供英文错误。
- `isDirty()` 比较当前数据与已保存快照，撤销回保存点后应恢复干净状态。
- `AniDocument`、`BoxDocument`、`MotionDocument` 各自组合 `DocumentEditHistory<T>`。加载后调用 `resetAfterLoad()`，单次修改后调用 `markDirty()`。
- 连续拖动用 `beginEditTransaction()` 和 `commitEditTransaction()` 合并为一步，取消时用 `cancelEditTransaction()` 恢复快照。通过文档的 `canUndo/undo` 和 `canRedo/redo` 暴露历史操作。

### 验证

- 用 `-D_AX_TESTS=ON` 启用 doctest。参考 `Tests/DocumentRegistryTest.cpp` 覆盖关闭失败及活动标签，参考 `Tests/DocumentGenMetaTest.cpp` 覆盖事务撤销、保存重载和 `meta` 保留。
- 手动新建或打开文件，切换同类和异类标签，检查预览与面板，再验证撤销、重做、保存重开和保存失败后的脏状态。
