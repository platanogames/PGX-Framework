# Public Plugin Catalog

[Catálogo en español](catalog.es.md). Each plugin guide below includes its module map, text alternative and editable source.

This catalog describes the code present in the current Development Preview. It
does not promise API stability, production readiness or completion of every
planned feature.

Start with the problem you want to solve. Use **PGXCore** to pass an event, **PGXGameFlow** to track a transition and **PGXSave** when a value must survive the next launch. You supply the mechanic that triggers the event. **PGXAI** deals with in-game agents; it does not supply an AI coding assistant. An entry here is not a compatibility or production-support claim.

| Plugin | Implemented responsibility | Current boundary | Guides |
|---|---|---|---|
| `PGXCore` | Shared types, subsystems, configuration, registry, messages, event handlers, logging, trace, observability, validation and editor primitives | Foundation for the selected plugin graph | [EN](pgxcore/README.md) · [ES](pgxcore/README.es.md) |
| `PGXAbility` | Experimental Gameplay Ability System facades for abilities, attributes and effects | Projects own ActorInfo and replication setup | [EN](pgxability/README.md) · [ES](pgxability/README.es.md) |
| `PGXAI` | Agent registry and Behavior Tree dispatch/status | Perception, planning, state-machine and squad orchestration are not complete | [EN](pgxai/README.md) · [ES](pgxai/README.es.md) |
| `PGXAudio` | Data-driven playback, channels, music/dialogue, pooling, mixing and legacy/Audio Modulation backends | Cross-platform and packaged-runtime coverage remains limited | [EN](pgxaudio/README.md) · [ES](pgxaudio/README.es.md) |
| `PGXCamera` | Camera mode and configuration state | No blending, modifiers or collision resolution | [EN](pgxcamera/README.md) · [ES](pgxcamera/README.es.md) |
| `PGXColony` | Survivor registry, handles, configuration and tags | No settlement simulation, policy, needs or jobs | [EN](pgxcolony/README.md) · [ES](pgxcolony/README.es.md) |
| `PGXCrafting` | Recipe registry, validation, simulation and job lifecycle | Does not mutate inventory or produce gameplay outputs | [EN](pgxcrafting/README.md) · [ES](pgxcrafting/README.es.md) |
| `PGXEnvironment` | Zones, authored seeds, thresholds, severity and modifiers | Limited editor and Blueprint facade coverage | [EN](pgxenvironment/README.md) · [ES](pgxenvironment/README.es.md) |
| `PGXGameFlow` | Multi-channel Gameplay Tag state machine, rules, history and session state | APIs may change during the preview | [EN](pgxgameflow/README.md) · [ES](pgxgameflow/README.es.md) |
| `PGXInput` | Enhanced Input context application, priority/exclusivity, buffering and manual device override | No rebinding or automatic device detection | [EN](pgxinput/README.md) · [ES](pgxinput/README.es.md) |
| `PGXInteraction` | Explicit target registry, selection, prompt snapshots and action lifecycle | No automatic trace or overlap detector | [EN](pgxinteraction/README.md) · [ES](pgxinteraction/README.es.md) |
| `PGXInventory` | Component-based add/remove/stack/transfer with slot and weight limits | No persistence, replication, equipment or global coordination | [EN](pgxinventory/README.md) · [ES](pgxinventory/README.es.md) |
| `PGXLoading` | Loading presentation, visual strategies, level flow, streaming and progress | Packaged-target coverage remains open | [EN](pgxloading/README.md) · [ES](pgxloading/README.es.md) |
| `PGXMGOS` | Garbage-collection observation, snapshots, baselines, class health and incidents | Observation does not replace engine profiling | [EN](pgxmgos/README.md) · [ES](pgxmgos/README.es.md) |
| `PGXPSO` | Data-driven PSO warm-up, batching, deduplication, recording/export and contextual activation | Platform-specific pipelines require project validation | [EN](pgxpso/README.md) · [ES](pgxpso/README.es.md) |
| `PGXSave` | Slots, domains, async save/load, serialization, backup, versioning, migrations and storage providers | Project-specific data compatibility remains the integrator's responsibility | [EN](pgxsave/README.md) · [ES](pgxsave/README.es.md) |
| `PGXSpawn` | Actor spawning, pooling, request lifecycle, budgets and spawn-wave bookkeeping | Volume registration, spawn-point selection and several conditions are incomplete | [EN](pgxspawn/README.md) · [ES](pgxspawn/README.es.md) |
| `PGXTrade` | Offers, reputation, information, promises and transaction records | Does not transfer external items or currency | [EN](pgxtrade/README.md) · [ES](pgxtrade/README.es.md) |
| `PGXUI` | Screen-stack, notification and widget-pool state services | Does not automatically instantiate or present UMG widgets | [EN](pgxui/README.md) · [ES](pgxui/README.es.md) |
| `PGXVehicles` | Vehicle registry and claim, park, refuel and repair state operations | No vehicle physics, driving or world binding | [EN](pgxvehicles/README.md) · [ES](pgxvehicles/README.es.md) |
| `PGXDocs` | Documentation roots, registry, Markdown rendering, tree/search/link validation, watching and editor viewer | Automatic provider discovery is not yet a documented guarantee | [EN](pgxdocs/README.md) · [ES](pgxdocs/README.es.md) |
| `PGXEditorTools` | Integrated editor hub and inspectors for selected systems and registries | Editor-only aggregation layer | [EN](pgxeditortools/README.md) · [ES](pgxeditortools/README.es.md) |
| `PGXScaffold` | Project analysis, templates, build plans, validation, transactional execution and rollback | Generated output still requires project review | [EN](pgxscaffold/README.md) · [ES](pgxscaffold/README.es.md) |
| `PGXSimHarness` | Editor verification, demo population and partial/missing coverage reporting | A diagnostic tool, not proof that every system is complete | [EN](pgxsimharness/README.md) · [ES](pgxsimharness/README.es.md) |
| `PGXTutorials` | Editor tutorial hub, overlays and guided actions | No stable public extension headers claimed in this preview | [EN](pgxtutorials/README.md) · [ES](pgxtutorials/README.es.md) |
| `PGXVersionControl` | Unreal Source Control overlay for changelists, tags/templates, validation and inspection | Provider behavior depends on the active Unreal source-control integration | [EN](pgxversioncontrol/README.md) · [ES](pgxversioncontrol/README.es.md) |

## API stability

Check the selected tag's plugin descriptors, module rules and headers before
depending on a symbol. During the `0.x` series, extension points may move or
change with migration notes.
