# PGXDocs — AI Plugin Reference

## 1. Scope & Non-Goals

- **Implemented responsibility:** In-editor documentation roots, registry, Markdown rendering (via vendored MD4C—see `NOTICE`), documentation tree, full-text search index, link/image validation, file watching, and Slate viewer.
- **Non-goals:** Editor-only plugin (never link into runtime Game/Shipping targets). Automatic provider discovery across arbitrary third-party plugins is not yet a documented guarantee.

## 2. Modules & Dependencies

![PGXDocs: 2 declared modules and 1 enabled plugin dependency in its descriptor. This is not an execution order.](../../docs/diagrams/en/pgxdocs.svg)

[Open the full diagram](../../docs/diagrams/en/pgxdocs.svg) · [Editable Mermaid source](../../docs/diagrams/en/pgxdocs.mmd)

Plugin guides: [English](../../docs/plugins/pgxdocs/README.md) · [Español](../../docs/plugins/pgxdocs/README.es.md).


- **Descriptor:** `Plugins/PGXDocs/PGXDocs.uplugin` (version `1.1.0`, maturity group: `Editor and verification tools`).
- **Runtime modules:** none.
- **Editor / tooling modules:** `PGXDocs` (`Editor`), `PGXDocsEditor` (`Editor`).
- **Plugin dependencies:** `PGXCore`.
- **PGX module dependencies:** `PGXCoreRuntime`, `PGXCoreEditor`.

## 3. Verified Entry Points

- **Core Doc Engine:** `Plugins/PGXDocs/Source/PGXDocs/Public/PGXDocSystem.h`, `Plugins/PGXDocs/Source/PGXDocs/Public/PGXDocRegistry.h`, `Plugins/PGXDocs/Source/PGXDocs/Public/PGXDocValidator.h`, `Plugins/PGXDocs/Source/PGXDocs/Public/PGXDocSearchIndex.h`, `Plugins/PGXDocs/Source/PGXDocs/Public/PGXDocLinkResolver.h`.
- **Provider Interface & Config:** `UPGXDocumentationProvider` (`Plugins/PGXDocs/Source/PGXDocs/Public/IPGXDocumentationProvider.h`), `UPGXDocsConfig` (`Plugins/PGXDocs/Source/PGXDocs/Public/PGXDocsConfig.h`), `UPGXDocsSettings` (`Plugins/PGXDocs/Source/PGXDocs/Public/PGXDocsSettings.h`), `FDocSearchResult` (`Plugins/PGXDocs/Source/PGXDocs/Public/PGXDocTypes.h`).
- **Sample Content:** `Plugins/PGXDocs/Docs/Sample/module.manifest.json`, `Plugins/PGXDocs/Docs/Sample/00_Welcome.md`.

## 4. Extension Contracts

- **Documentation providers:** Implement `UPGXDocumentationProvider` (`IPGXDocumentationProvider`) or register a `module.manifest.json` root pointing to Markdown chapters inside allowed containment bounds.
- **Path & image validation:** `PGXDocValidator` and `PGXDocLinkResolver` enforce safe path containment (rejecting traversal outside declared roots).
- **Gameplay Tag prefixes:** none.

## 5. Maturity & Known Limits

- **Maturity group:** Editor and verification tools (`11` public headers).
- **Preview limits:** Public export intentionally ships only the sample manifest and welcome chapter (`Plugins/PGXDocs/Docs/Sample/module.manifest.json`, `00_Welcome.md`), not arbitrary private documentation folders. Third-party Markdown parser attribution (MD4C, MIT) is recorded in `NOTICE`.

## 6. Minimal Usage Pattern

1. Enable `PGXDocs` in an Editor-only project/tool module and add `PGXDocs` to `.Build.cs` (only inside an Editor target).
2. Register a documentation root via `UPGXDocsSettings` / `UPGXDocsConfig` or `IPGXDocumentationProvider`.
3. Validate links and images with `PGXDocValidator` and open chapters in the Slate viewer inside the Unreal Editor.

## 7. Verification & Tests

- **Declared automation tests:** `8` tests under `PGX.Docs`.
- **Command:** `Automation RunTests PGX.Docs; Quit`.

## 8. Common AI Agent Pitfalls

- Linking `PGXDocs` or `PGXDocsEditor` into a runtime Game module (both modules are `Type: Editor`).
- Putting relative `..` path traversal or external filesystem URLs inside Markdown links/images (rejected by path containment).
- Assuming the entire monorepo `Docs/` tree is exported into `Plugins/PGXDocs/Docs/` (only `Sample/module.manifest.json` and `Sample/00_Welcome.md` ship in the public snapshot).
- Forgetting to guard Slate viewer code against `-NullRHI` / commandlet execution.
