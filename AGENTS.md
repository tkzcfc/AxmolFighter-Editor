# AxmolFighter-Editor

A docking editor built on Axmol with Spine 3.4. It edits animation, motion, hitbox (`.box`) data, scenes and layers, and exports NPK files.

Maintenance guides · [Architecture](docs/Architecture.md) · [Adding features](docs/FeatureGuide.md) · [Verification](docs/Verification.md)

## Required workflow
- Before implementing behavior, geometry/math, paths or files, strings/serialization, ImGui controls, selection, commands or events, search `Source/`, `Tests/`, and the guides for an existing service, base class, registry, component or helper. Reuse or extend the existing owner. Do not write a second implementation because the existing one is in another module.
- Keep code in its owning layer and directory. Do not add business rules, batch mutations, file IO, resource lifetime work or engine side effects to ImGui draw functions. Put shared rules in the appropriate domain/model module, edit coordination in session/document services, and engine work in runtime/feature adapters.
- Do not append helpers to an unrelated panel or business `.cpp`, a temporary anonymous namespace, or the end of a file just for convenience. Anonymous-namespace functions are only for small, file-local implementation details. Do not create unrelated directories or vague names such as `utils2`, `helper_new`, `temp`, `misc` or `test_xxx`; remove unused functions and dead code.
- Keep classes and functions focused, with clear inputs and outputs. Split oversized responsibilities. Keep headers self-contained and include only what their declarations need; use forward declarations where suitable. Avoid circular dependencies and transitive-include reliance.
- Preserve the local naming, error/log language and formatting. Keep diffs limited to files needed for the requested behavior; do not bundle unrelated cleanup or redesign.
- After implementation, report changed/added files, the existing modules or functions reused, the extension points registered, and the build/test/check results. Do not claim checks that were not run.

## Reuse map and extension points
- **Shared code first:** inspect `foundation/`, `core/`, `framework/`, `infrastructure/`, `runtime/`, and the owning `features/` domain/session modules. Existing examples include `animation/FrameGeometry`, `features/combat/domain/BoxTrackOperations`, `scene/canvas/RectangleCanvasGeometry`, `scene/node_editors/SpriteSliceUtils`, `foundation/SignatureUtils`, `infrastructure/serialization/SceneJson`, `infrastructure/filesystem/AtomicFile`, `asset_browser/AssetScanContext`, `editor_properties/`, and `ui/widgets/`. Extend the existing owner instead of copying its logic.
- **Panels and modules:** declare panel identity/metadata in `framework/panels/PanelCatalog`, add its descriptor in `app/BuiltinPanels.cpp`, implement lifecycle/render behavior as an `IEditorModule`, and register it in `app/BuiltinModules.cpp`. Preserve registration and display order. Keep panel drawing in the view layer and delegate state changes to the owning service/document.
- **Tools:** implement `IEditorTool` and use `ToolRegistry`; do not add tool-specific conditionals to unrelated panels. Wire tool ownership/activation through the existing application context and UI entry point.
- **Documents and assets:** add file types, asset factories and document factories through `AssetFileTypeRegistry` and `app/BuiltinDocumentFeatures.cpp`; implement views through `DocumentEditorRegistry` and the existing document-editor interfaces. Add asset discovery through `IAssetScanner` and `createDefaultAssetScanners()` in `asset_browser/AssetScannerRegistry.cpp`. Keep per-document selection and edit state keyed by `DocumentId` in the document/session owner.
- **Scene nodes and Inspector:** define IDs, display order, creation defaults and child rules in `scene/model/SceneNodeDefinition`; put shared validation/normalization in `SceneNodeRules`, JSON fields in `scene/codec/`, and node-specific Inspector/preview behavior in `scene/node_editors/` via `SceneNodeEditorRegistry`. Keep Inspector drafts in `SceneNodeInspectorState` and commit edits through document transactions. Do not add another node-type switch or JSON codec in a panel.
- **Commands and routing:** search and extend `core/ShortcutRouting`, the owning service, and document/session APIs. Keep keyboard routing and selection ownership centralized; do not scatter shortcuts, callbacks or selection mutations through unrelated draw functions.
- **Build and architecture:** `cmake/modules/EditorSources.cmake` recursively collects only its explicitly listed directories. Place new files in an already-owned directory where possible; when adding a source directory, update its CMake collection. Keep tests under `Tests/`; verify dependency-boundary changes with `check_editor_architecture` and update `cmake/CheckArchitecture.cmake` only when the intended layer contract changes.
- Follow [Adding features](docs/FeatureGuide.md) for the concrete document, panel, node and interaction workflows, and [Verification](docs/Verification.md) for the corresponding regression checks.

## Commands
- Windows: `build.bat` (runs `axmol build -p win32`), `run.bat`.
- Linux: `axmol build -p linux -xc -DAX_WITH_VPX=OFF`. Run it headless on Xvfb `:99`.
- Tests: `-D_AX_TESTS=ON` (doctest, in `Tests/`). Format: `.clang-format`.

## Architecture
- Entry points: `Source/AppDelegate.cpp`, `Source/app/EditorRuntime.cpp`, `Source/scene/EditorRootScene.cpp`.
- `Source/foundation/` contains UI- and engine-independent primitives. `Source/framework/documents/` owns document identity, registration, edit history, close handling, and metadata.
- `Source/runtime/axmol/` owns Axmol-backed preview resources. Combat Box code is grouped by responsibility in `Source/features/combat/{domain,session,ui}/`.
- Existing feature entry points also include `animation/`, `motion/`, `layer/`, `npk/`, `scene/`, and `spine/`; `app/` assembles services, document editors, and modules.
- `cmake/modules/EditorSources.cmake` collects sources by module. Build target `check_editor_architecture` runs `cmake/CheckArchitecture.cmake` to enforce dependency boundaries for pure layers and Axmol runtime code.
- See `README.md` for the document extension checklist. Register asset factories and document editors in `Source/app/BuiltinDocumentFeatures.cpp`.
- The `.box` format is shared with `Client/Source/mugen`, so keep the two in sync.
- Edit trees at `/mugen/ai_trees` in the default workspace. Pack only direct `Assets/mugen/ai_trees/*.btree` files. Behavior Tree recognizes only the `.btree` extension, case-insensitively. Use lowercase `.btree` for new files. Open `.json` files in Text. Save JSON v1 with source IDs and `SubTree` references intact. Editor directly compiles `AxmolFighter-Tools/config_converter/AiTreeCompile.cpp` and `AxmolFighter-Client/Source/mugen/conf/validation/AiTreeValidation.cpp`. Reuse them for validation. See `README.md` for offline TSV tracing.
