# Asset provenance

This manifest records the seven project-authored Unreal packages included with PGXDemo.

## Generation record

- Receipt schema: `1.0.0`
- Project: `PGXDemo`
- Engine association: `5.6`
- Engine build: `5.6.1`
- Generator commandlet: `PGXDemoAuthor`
- Generator source: `Source/PGXDemoEditor/Private/PGXDemoAuthorCommandlet.cpp`
- Generator source SHA-256: `036e6a025428995357bdfc473d2db37d613cd687fa26122b74577653e618adbc`

The recorded version identifies the engine that authored these bytes. It does not certify every engine version that can open them. Verify the receipt using the authoring engine; test compatibility separately.

## Included packages

| Package | Class | File | SHA-256 | Provenance | License | Dependencies |
|---|---|---|---|---|---|---|
| `/Game/Maps/PGXDemo` | `World` | `Content/Maps/PGXDemo.umap` | `a64a2f7c2a971759bffb970102585b1391430ce8527119a02f0870d7d9d9c11c` | `generated-by-PGXDemoAuthor-from-public-source` | `Apache-2.0` | `/Engine/BasicShapes/Cube` (engine-reference-only) |
| `/Game/PGXDemo/Config/DA_PGXDemoMessage` | `PGXMessageConfig` | `Content/PGXDemo/Config/DA_PGXDemoMessage.uasset` | `fe8e38a207d72e2c2de807dbc5c9fff81c5cd49ec969bf376e0fee03c4fb2d1c` | `generated-by-PGXDemoAuthor-from-public-source` | `Apache-2.0` | None |
| `/Game/PGXDemo/Config/DA_PGXDemoGameFlow` | `PGXGameFlowConfig` | `Content/PGXDemo/Config/DA_PGXDemoGameFlow.uasset` | `74e3e34376ec8a6bd1aecbbeb538680749bcc6176c8a73cc6001f5e1c4159381` | `generated-by-PGXDemoAuthor-from-public-source` | `Apache-2.0` | None |
| `/Game/PGXDemo/Config/DA_PGXDemoGlobalRules` | `PGXFlowRulesConfig` | `Content/PGXDemo/Config/DA_PGXDemoGlobalRules.uasset` | `faf2ada27f51726449a820ac83b2d9971833ef03c0d72f87d512602f6f972e2d` | `generated-by-PGXDemoAuthor-from-public-source` | `Apache-2.0` | None |
| `/Game/PGXDemo/Config/DT_PGXDemoFlowRules` | `DataTable` | `Content/PGXDemo/Config/DT_PGXDemoFlowRules.uasset` | `9ac99a1105e83229474532ea77afdf80f5ce4ab364c657a7561ee7445115d565` | `generated-by-PGXDemoAuthor-from-public-source` | `Apache-2.0` | None |
| `/Game/PGXDemo/Config/DA_PGXDemoSave` | `PGXSaveConfig` | `Content/PGXDemo/Config/DA_PGXDemoSave.uasset` | `346eb228377fc37aabcb047d288aa94c5b1db215c11cc9ddc0043e29dc0e3fc5` | `generated-by-PGXDemoAuthor-from-public-source` | `Apache-2.0` | None |
| `/Game/PGXDemo/Config/DT_PGXDemoSaveContexts` | `DataTable` | `Content/PGXDemo/Config/DT_PGXDemoSaveContexts.uasset` | `248ce58dd10905b428515ed79cd026cd2f7a7a35ffb6230628ac8b430fb70623` | `generated-by-PGXDemoAuthor-from-public-source` | `Apache-2.0` | None |

## Licensing and engine references

These seven project-authored packages are identified as Apache-2.0 in the accepted generation receipt.
The demo map references `/Engine/BasicShapes/Cube` as an engine prerequisite. That Engine asset is not redistributed by this repository.
