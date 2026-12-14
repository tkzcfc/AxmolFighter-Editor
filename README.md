# AxmolFighter-Editor

## 文档扩展指南

以下路径相对 `Source/`。新增可编辑文件可沿 `.box` 的 `BoxAsset`、`BoxDocument`、`BoxDocumentEditor` 三个类追踪。
`app/BuiltinDocumentFeatures.cpp` 集中登记资源工厂和五种文档编辑器（Layer、帧动画、Box、Motion、Text）。
当前 `.lua` 由 `TextDocument` 按文本打开。行为树专用编辑器尚未接入。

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
