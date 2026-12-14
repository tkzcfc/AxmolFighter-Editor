# 编辑器架构与目录

以下路径相对 `Source/`。从 [app/EditorRuntime.cpp](../Source/app/EditorRuntime.cpp) 查服务和模块组装，从 [app/BuiltinDocumentFeatures.cpp](../Source/app/BuiltinDocumentFeatures.cpp) 查扩展名、资源工厂和文档编辑器。行为树只匹配 `.btree`，忽略大小写。`.json` 走 Text。

## 当前实现

`DocumentRegistry` 管理打开的文档。每份文档持有自己的数据和保存状态，同类型标签共享编辑器实例。以 `.box` 为例，[BoxDocumentEditor](../Source/document_editors/BoxDocumentEditor.cpp) 通过 `BoxEditorSessionService` 绑定活动文档，画布和时间轴共用会话。切换同类标签时要在 `update()` 检查绑定，不能只靠 `onDeactivate()` 清理。

首批只提取两处重复逻辑，保留现有历史、渲染和文件格式。

| 共用实现 | 调用方与边界 |
| --- | --- |
| [BoxTrackOperations](../Source/features/combat/domain/BoxTrackOperations.h) | `combat/BoxEditor.cpp` 与 `modules/BoxTimelineModule.cpp` 通过 `upsertKeyAt` 在播放头加键，通过 `upsertKey` 粘贴或移动键。调用方负责选区和编辑事务。 |
| `infrastructure/serialization/SceneJson.h` | `scene/SceneDocument.cpp` 与 `documents/LayerDocument.cpp` 共用 JSON 字段读取及向量、尺寸、颜色读写。节点和形状的结构仍由各自文档处理。 |

## 后续方向

按实际变更逐步拆分，沿用未迁移的入口。下列职责用于决定代码归属，按需建目录，避免空目录。

- `app` 负责组装，`foundation` 放不依赖引擎和界面的纯基础代码，`framework` 承载跨功能的文档、操作、历史与选择机制。
- `runtime/axmol` 封装引擎预览，`ui` 放通用界面组件，`infrastructure` 放共享读写等外部适配。
- `features/<功能>/` 内按需分 `domain`（规则）、`document`（文档状态）、`serialization`（文件映射）、`session`（交互状态）、`preview`（功能预览）、`tools`（工具操作）、`ui`（面板）。领域规则可由多个入口调用，保持独立于 ImGui 和 Axmol 预览。
