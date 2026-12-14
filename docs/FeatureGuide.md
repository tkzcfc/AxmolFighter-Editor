# 小步新增功能

以下路径相对 `Source/`。先按[架构与目录](Architecture.md)找到现有入口，每次只扩展一条可验证的操作。

## 给现有文档加操作

1. 写出输入、预期数据和边界用例。例如给 `.box` 插关键帧，先约定首帧、两帧之间和同一毫秒重复写入的结果。
2. 在 `features/combat/domain/BoxTrackOperations.cpp` 查可复用的规则。`upsertKeyAt` 通过 `keyBefore` 继承严格早于目标时间的最后一键。没有前键或前键为空框时使用默认框。`upsertKey` 按时间插入或同刻替换，返回新索引。插入可能使旧指针失效，先复制需要的值。
3. 在 `features/combat/session/BoxEditActions` 协调文档历史和选区。把 `BoxInspector` 的加键按钮、BoxTimeline 的按钮和 K 键接到同一个 `addKey()`。
4. 画布移框或缩放走 `BoxCanvasDrag` 的 `begin → update → finish`，一次拖动只产生一步撤销。按[回归验证](Verification.md)补对应操作用例。

## 给共享编辑器加交互

1. 用 `documentId()` 标识已登记的文档。跨帧操作保存 ID，执行时用 `findById()` 找回原文档。标签下标、路径和对象地址都可能复用。将选区、播放头等状态放进该文档的会话，跨标签剪贴板保存数据副本。
2. 新增面板时，参照 [InspectorModule](../Source/modules/InspectorModule.cpp) 在分派前同步活动文档，用文档 ID 隔离 ImGui 控件。绘制入口也要能绑定会话，因为同帧切换后可能还没调用新文档的 `update()`。
3. 开始拖动或连续输入时记下事务所属的文档。`onDeactivate()` 只处理原文档仍有效的交互，例如取消 Box 拖键和 ANI 变换拖动，结束行为树编辑或 Layer 键盘移动。层级拖放要核对来源 ID。`onDocumentClosed()` 只清理对应 ID 的资源，忽略无关通知。
4. 原地重载保留 ID，还要检查内容版本。[BoxCanvasDrag](../Source/features/combat/session/BoxCanvasDrag.cpp) 在版本失配时丢弃旧拖动，避免提交或取消新事务。[LayerDocumentEditor](../Source/document_editors/LayerDocumentEditor.cpp) 根据 `loadRevision()` 清理旧手势并重建预览。补充[多标签回归](Verification.md#多标签与重载)用例。

## 新增场景节点类型

1. 在 `scene/model/SceneNodeDefinition` 登记类型 ID、菜单顺序、显示名、默认名称、创建初值和子节点限制。各处按类型 ID 分派，例如 `FrameAnimation` 显示为 `Frame Animation`。
2. 在 `scene/codec/` 补齐专属字段的读写。单独指定加载时缺字段的取值，避免套用新建初值。把加载与属性编辑共用的校验和规范化规则放入 `scene/model/SceneNodeRules`。
3. 在 `scene/node_editors/` 按同一 ID 注册属性界面和预览。输入草稿交给 `scene/inspector/SceneNodeInspectorState`，通过 `SceneDocument` 的事务提交修改。
4. 参照[场景节点回归](Verification.md#场景节点)补新建、缺字段加载、保存重开和撤销用例，再核对层级菜单、属性区与预览。

## 复用现有实现

- 保存时调用 `Source/infrastructure/filesystem/AtomicFile.h` 的 `publishFile`。更新文件用 `Replace`，禁止覆盖的新建操作用 `CreateNew`。仅在发布成功后清除脏标记。
- 可能丢弃修改的操作交给 `DocumentCloseService` 确认。将重启所需的设置写入延后到确认通过后。见[保存与关闭回归](Verification.md#保存与关闭)。
- 资源拖放和属性控件先查 `ui/widgets/`。ANI 与 Box 的帧几何计算共用 `animation/FrameGeometry`。
- 场景和图层读写先查 `infrastructure/serialization/SceneJson.h`。节点字段名和缺省值由 `scene/codec/` 管理，形状字段由 `LayerDocument` 管理。

## 扩展面板菜单与默认布局

1. 新增固定面板时，在 `framework/panels/PanelCatalog.h` 的 `editor::panel_id` 中定义常量，在 `app/BuiltinPanels.cpp` 的 `makeBuiltinPanels` 中添加 `PanelDescriptor`。文档底栏由已注册的文档编辑器提供，避免重复列为固定面板。
2. 分别指定菜单顺序和默认停靠顺序。启动时由 `applyDefaults` 应用默认可见性。新增模块时，在 `app/BuiltinModules.cpp` 安排装配顺序。
3. 在 `Tests/PanelCatalogTest.cpp` 补充相应的顺序和可见性用例，按[回归验证](Verification.md)检查界面。

## 新增可编辑文件类型

1. 按 [README 的文档扩展指南](../README.md#文档扩展指南)接入资源、文档与编辑器。在 `app/BuiltinDocumentFeatures.cpp` 登记扩展名和工厂，按需提供新建菜单项。
2. 文档先实现打开、修改、保存和失败处理，再接面板。参照 `document_editors/BoxDocumentEditor.cpp` 检查同类标签切换和预览释放。
3. 在 `Tests/BuiltinDocumentFeaturesTest.cpp` 补路由用例，另测保存重开及撤销。`Tests/` 位于编辑器根目录。按[回归验证](Verification.md)检查受影响的操作。
