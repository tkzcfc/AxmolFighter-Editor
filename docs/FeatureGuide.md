# 小步新增功能

以下路径相对 `Source/`。先按[架构与目录](Architecture.md)找到现有入口，每次只扩展一条可验证的操作。

## 给现有文档加操作

1. 写出输入、预期数据和边界用例。例如给 `.box` 插关键帧，先约定首帧、两帧之间和同一毫秒重复写入的结果。
2. 在 `features/combat/domain/BoxTrackOperations.cpp` 查可复用的规则。`upsertKeyAt` 通过 `keyBefore` 继承严格早于目标时间的最后一键。没有前键或前键为空框时使用默认框。`upsertKey` 按时间插入或同刻替换，返回新索引。插入可能使旧指针失效，先复制需要的值。
3. 在 `combat/BoxEditor.cpp` 和 `modules/BoxTimelineModule.cpp` 接入需要的入口，用返回值更新会话选区。沿用 `documents/BoxDocument.cpp` 的事务边界，一次拖动只产生一步撤销，取消时恢复原状态。
4. 涉及场景或图层读写时，先查 `infrastructure/serialization/SceneJson.h`。在文档侧保留字段名和缺省值，用已有文件副本检查往返结果。

## 新增可编辑文件类型

1. 按 [README 的文档扩展指南](../README.md#文档扩展指南)接入资源、文档与编辑器。在 `app/BuiltinDocumentFeatures.cpp` 登记扩展名和工厂，按需提供新建菜单项。
2. 文档先实现打开、修改、保存和失败处理，再接面板。参照 `document_editors/BoxDocumentEditor.cpp` 检查同类标签切换和预览释放。
3. 在 `Tests/BuiltinDocumentFeaturesTest.cpp` 补路由用例，另测保存重开及撤销。`Tests/` 位于编辑器根目录。按[回归验证](Verification.md)检查受影响的操作。
