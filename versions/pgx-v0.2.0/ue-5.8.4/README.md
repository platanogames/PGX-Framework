# PGX Framework

**PGX provides the infrastructure. You make the gameplay.**

> [!WARNING]
> **PGX is under active development.** This public preview is available so
> Unreal Engine developers can inspect the architecture and APIs, evaluate the
> included systems, and provide useful technical feedback.
>
> APIs, packaging, compatibility boundaries, and contributor workflows may
> change between `0.x` releases. PGX is intended for evaluation and development
> use at this stage and is **not yet recommended for production projects**.

[![Status: Development Preview](https://img.shields.io/badge/status-development_preview-orange.svg)](#development-preview)
[![License: Apache-2.0](https://img.shields.io/badge/license-Apache--2.0-green.svg)](LICENSE.md)

## Development Preview

English | [Español](README.es.md)

PGX is a set of Unreal Engine 5 plugins for projects that need shared
configuration, messaging, persistence, loading, audio, and editor diagnostics.
It uses Unreal subsystems, Data Assets, and Gameplay Tags directly, and keeps
its C++ extension points visible.

For example, you decide what picking up an item means. PGX Core can deliver the event, PGX GameFlow can change state, and PGX Save can keep the result for the next launch. These are systems **inside Unreal**, not a hosted game backend or a replacement for your mechanics.

If you use an AI assistant, give it the documentation and examples for your exact snapshot; compile and test what it suggests. Verse integration is exploratory, not part of this preview.

## Preview status

**PGX v0.2.0 Development Preview** · 26 plugins, 48 modules and illustrated English and Spanish guides. The runtime of this cut was verified on Windows against three exact Unreal patches; this is not a claim for other engines or platforms.

| Unreal Engine | Win64 Editor/Shipping | Public automation |
|---|---|---|
| 5.6.1 | Built | 421/421 |
| 5.7.4 | Built | 421/421 |
| 5.8.4 | Built | 421/421 |

Packaged sample smoke checks were headless; visible rendering and human input in the packaged builds were not certified. [Verification scope](docs/validation/verification.md) · [0.2.0 notes](docs/releasing/v0.2.0.md). Check the release catalog for each download; a filename alone is not evidence that an asset is published.

## Development and release model

Day-to-day development takes place in a private canonical monorepo. This public
repository receives curated, reviewed release snapshots containing only the
source, documentation, tests, and project files approved for public
distribution.

The public repository uses one `release` branch and keeps each approved snapshot
under `versions/pgx-vX.Y.Z/ue-<engine>/`. Published tags and GitHub Releases are immutable
boundaries. Fixes move forward through a new version rather than rewriting an
existing snapshot.

Private working material, nonfunctional shells, generated files, caches and
content without a verified redistribution boundary are excluded. Incomplete
plugins may be included when their implemented scope and limitations are stated
explicitly as part of the Development Preview.

Public issues and pull requests remain part of the project feedback loop. After
review, accepted changes are reconciled with the canonical development line and
included in a subsequent public release.

## What the source package contains

From the download root: [Plugins](Plugins/) contains the selected code; [Samples/PGXDemo](Samples/PGXDemo/) is the sample project; [docs/plugins](docs/plugins/catalog.md) contains the guides; [ai/manifest.json](ai/manifest.json), [llms.txt](llms.txt) and [skills](skills/pgx-choose-and-wire/SKILL.md) support development tools. [PGX-VERSION.json](PGX-VERSION.json) identifies the release and exact engine patches checked. This is not an Unreal Editor installer.

## Included plugins

The `v0.2.0` public preview contains **26 plugins and 48 Unreal modules**.
The repository mixes established systems with deliberately early previews; a
plugin being present does not mean that every planned capability is implemented.

| Maturity group | Plugins |
|---|---|
| Foundation | `PGXCore` |
| Established preview systems | `PGXAudio`, `PGXGameFlow`, `PGXLoading`, `PGXMGOS`, `PGXPSO`, `PGXSave` |
| Functional previews | `PGXAbility`, `PGXCrafting`, `PGXInput`, `PGXInteraction`, `PGXInventory`, `PGXSpawn`, `PGXTrade` |
| Structured previews | `PGXAI`, `PGXCamera`, `PGXColony`, `PGXEnvironment`, `PGXUI`, `PGXVehicles` |
| Editor and verification tools | `PGXDocs`, `PGXEditorTools`, `PGXScaffold`, `PGXSimHarness`, `PGXTutorials`, `PGXVersionControl` |

Most feature plugins depend on `PGXCore`. `PGXEditorTools` is an editor-only
aggregation layer that brings the inspectors for the selected runtime systems
together. Consult the [plugin catalog](docs/plugins/catalog.md) and
[dependency map](docs/architecture/modules-and-dependencies.md) before enabling
a subset.

## Architecture at a glance

PGX is organized as Unreal Engine plugins rather than an all-or-nothing game
template.

- Runtime code and editor tools live in separate modules.
- Configuration and communication use Unreal Data Assets, subsystems, and
  Gameplay Tags.
- The source exposes C++ and Blueprint APIs together with inspectors and
  validators for the included systems.

Plugins have explicit dependency boundaries. The complete 26-plugin snapshot
has passed the documented Editor and Game validation gates, but arbitrary
subsets must still be checked against their descriptors and module rules. See
[Verification](docs/validation/verification.md) for the exact evidence and its
limits.

## Use PGX v0.2.0

The **source package** and the **playable sample** are different downloads. To develop, extract the sources and open [PGXDemo.uproject](Samples/PGXDemo/PGXDemo.uproject) using a tested engine patch and your Unreal toolchain. Copy only the needed plugins and their declared dependencies into your project. To try a compiled demo, choose only a Win64 asset listed for the exact engine patch in the release and verify its SHA-256. [Quickstart](docs/getting-started/quickstart.md).

## Working with AI Assistants

This snapshot ships a self-contained, vendor-neutral **AI-Ready Pack** so coding
assistants can navigate PGX progressively without guessing APIs or loading all
26 plugins at once:

- [`AGENTS.md`](AGENTS.md): canonical architectural invariants, task-to-file
  routing table, and Unreal Engine build/test commands (optional root adapter
  files forward here automatically).
- [`ai/manifest.json`](ai/manifest.json): machine-readable inventory of all 26
  public plugins, 48 Unreal modules, dependencies, public entry points, Gameplay
  Tag prefixes, and automation test prefixes generated directly from source.
- [`ai/plugins/`](ai/plugins/PGXCore.md): 26 uniform 8-section reference sheets
  (scope, dependencies, verified entry points, extension contracts, maturity
  limits, minimal usage, tests, and common pitfalls).
- [`skills/`](skills/pgx-choose-and-wire/SKILL.md): 6 portable `SKILL.md`
  workflows covering plugin selection, end-to-end features, new plugins,
  automation tests, integration reviews, and Unreal Engine version evaluation.
- [`llms.txt`](llms.txt): concise top-level index for fast context loading.

Always point your assistant to the files from your exact PGX snapshot and
compile/test every suggestion in Unreal Engine before adopting it.

## Documentation

**Plugin architecture diagrams:** [English catalog](docs/plugins/catalog.md) · [Spanish catalog](docs/plugins/catalog.es.md). Each guide shows modules, dependencies and the scope of this version. For a worked example, see [how a save is persisted](docs/plugins/pgxsave/README.md).


Documentation distributed with a release lives beside the relevant public
source whenever possible. This keeps architectural and API guidance tied to the
snapshot it describes.

Start with:

- [`docs/getting-started/quickstart.md`](docs/getting-started/quickstart.md): preview evaluation checklist
- [`docs/architecture/overview.md`](docs/architecture/overview.md): monorepo and plugin boundaries
- [`docs/architecture/system-map.md`](docs/architecture/system-map.md): layers and cross-plugin flows
- [`docs/architecture/modules-and-dependencies.md`](docs/architecture/modules-and-dependencies.md): exact plugin and module topology
- [`docs/plugins/catalog.md`](docs/plugins/catalog.md): implemented responsibilities and limits for all 26 plugins
- [`docs/validation/verification.md`](docs/validation/verification.md): verified checks and their limits
- [Project Wiki](https://platanogames.github.io/PGXFramework/wiki/): extended architecture and workflow guides
- [`Plugins/`](Plugins/): plugin descriptors, source, and included plugin docs
- [`Samples/PGXDemo/`](Samples/PGXDemo/): configured example project
- [`CHANGELOG.md`](CHANGELOG.md): public changes and release history
- [`KNOWN_ISSUES.md`](KNOWN_ISSUES.md): verified preview limitations
- [`ROADMAP.md`](ROADMAP.md): public milestones toward a stable contract
- [`docs/releasing/public-release-model.md`](docs/releasing/public-release-model.md): release gates and snapshot policy
- [`CONTRIBUTING.md`](CONTRIBUTING.md): contribution workflow
- [`SUPPORT.md`](SUPPORT.md): information for useful support requests
- [`SECURITY.md`](SECURITY.md): private vulnerability reporting guidance

## Toward 1.0

The `0.x` series is the period in which PGX will consolidate its public
contract. Work toward `1.0` includes:

- reproducible installation from a clean clone;
- a tested Unreal Engine compatibility matrix;
- maintained examples and validation workflows;
- a documented public API and deprecation policy;
- stable contributor and release processes;
- migration notes for breaking changes.

`1.0` will mean that the selected public contract is stable. It will not mean
that every possible PGX system or future extension is finished.

## Contributing

PGX is being published before `1.0` so developers can review its architecture
and APIs before those interfaces become costly to change.

Before opening an issue or pull request, read [`CONTRIBUTING.md`](CONTRIBUTING.md).
Keep reports reproducible and remove credentials, private project code,
licensed assets, and unrelated logs from examples.

## Security and support

Do not disclose suspected vulnerabilities in a public issue. Follow
[`SECURITY.md`](SECURITY.md) for the private reporting path.

For integration questions and support requests, follow [`SUPPORT.md`](SUPPORT.md)
and include the exact PGX revision, Unreal Engine version, target platform,
reproduction steps, expected result, and observed result.

## License and provenance

PGX Framework is distributed under the [Apache License 2.0](LICENSE.md).

Third-party material, when present, remains governed by its respective terms.
See [`NOTICE`](NOTICE) and the headers in individual files for the applicable
attribution and licensing boundary.

Copyright 2024-2026 Platano Games.
