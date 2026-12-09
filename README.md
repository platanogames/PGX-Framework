# PGX Framework

> **Development Preview** — PGX is under active development. Published snapshots are intended for architecture review, API exploration, and evaluation. APIs may change incompatibly, and no snapshot is recommended for production use yet.

**PGX provides the infrastructure. You build the gameplay.** Inside Unreal, PGX supplies reusable systems for saves, configuration, audio and state flow; the game mechanics are yours. It is not a server backend.


PGX puts Unreal systems and tools under one shared flow for configuration, extension, and diagnostics. You use C++ and Blueprints over the same DataAssets, with subsystem state visible from the editor.

**Try it:** open [`Samples/PGXDemo`](versions/pgx-v0.2.0/ue-5.7.4/Samples/PGXDemo/) — press E, change state, save a counter, restart, read it back.
[English](README.md) | [Español](README.es.md)

## Development guides with diagrams

[26 English plugin guides](development-reference/docs/plugins/catalog.md) · [Español](development-reference/docs/plugins/catalog.es.md) · [Website wiki](https://platanogames.github.io/PGXFramework/wiki/index.html#plugin-guides).

These are reference guides. To reproduce a release, use the guide copies inside its snapshot. Each plugin page embeds its module and dependency diagram, links its Mermaid source and states its scope. For a published version, use the documentation in that snapshot.

## PGX v0.2.0 Development Preview

One source download for C++ and Blueprints. The Win64 demos for running the sample will be published separately. Choose your exact Unreal Engine patch: [5.6.1](versions/pgx-v0.2.0/ue-5.6.1/README.md) · [5.7.4](versions/pgx-v0.2.0/ue-5.7.4/README.md) · [5.8.4](versions/pgx-v0.2.0/ue-5.8.4/README.md).

[Source ZIP](https://github.com/platanogames/PGX-Framework/releases/download/v0.2.0/PGX-Framework-v0.2.0-Sources.zip) · We are preparing a usable demo with everything new in v0.2.0, which we will publish together with the harness so you can try it out. The full [changelog](CHANGELOG.md), with all improvements and fixes, is already published.

The 26 public plugins built for Windows Editor and Shipping on all three patches; 421/421 public tests passed per patch. Graphics, player input and other platforms were not certified.

## Releases

| Version | Status | Unreal Engine | Snapshot |
|---|---|---|---|
| [`v0.2.0`](versions/pgx-v0.2.0/ue-5.7.4/README.md) | Published · Development Preview | 5.6.1 · 5.7.4 · 5.8.4 | [Downloads](https://github.com/platanogames/PGX-Framework/releases/tag/v0.2.0) |
| [`v0.1.1`](versions/pgx-v0.1.1/ue-5.7.4/README.md) | **Published** | 5.7.4 | [Plugins](versions/pgx-v0.1.1/ue-5.7.4/Plugins/) · [Documentation](versions/pgx-v0.1.1/ue-5.7.4/docs/) · [PGXDemo](versions/pgx-v0.1.1/ue-5.7.4/Samples/PGXDemo/) |
| [`v0.1.0`](versions/pgx-v0.1.0/ue-5.6/README.md) | Published | 5.6 | [Plugins](versions/pgx-v0.1.0/ue-5.6/Plugins/) · [Documentation](versions/pgx-v0.1.0/ue-5.6/docs/) |

PGX published `v0.1.1` as a GitHub pre-release on August 10, 2026. That release includes the [version-specific archive](https://github.com/platanogames/PGX-Framework/releases/tag/v0.1.1).

Machine-readable catalog metadata is available in [`RELEASES.json`](RELEASES.json). Each version also contains its own `RELEASE.json` and [`SHA256SUMS`](versions/pgx-v0.2.0/ue-5.7.4/SHA256SUMS).

See the [compatibility matrix](COMPATIBILITY.md) for the canonical version paths and the recorded precision of each Unreal Engine boundary.

## Historical verification: `v0.1.1`

The published snapshot contains **26 plugins**, their public source and documentation, and a ready-to-open Unreal Engine 5.7.4 demonstration project.

Validated gates:

- Unreal Editor build: **792 actions**, successful.
- Unreal Game build: **414 actions**, successful.
- PGXDemo automation: **3/3**.
- Editor automation: **242/242**.
- Game automation: **115/115**.
- Demonstration assets: **7/7** verified.
- Sanitizer and secret findings: **0**.
- Missing dependency-closure entries and dependency cycles: **0**.

See the [version README](versions/pgx-v0.1.1/ue-5.7.4/README.md), [verification boundary](versions/pgx-v0.1.1/ue-5.7.4/docs/validation/verification.md), and [known issues](versions/pgx-v0.1.1/ue-5.7.4/KNOWN_ISSUES.md) before evaluating it.

## Using a snapshot

1. Select a version from the table above.
2. Read that version's README, known issues, and verification boundary.
3. Copy the required plugins from `versions/pgx-v<version>/ue-<engine-version>/Plugins/` into your Unreal project's `Plugins/` directory, or open the included sample project where available.
4. Enable only the plugins required by your project and review their declared dependencies.
5. Generate project files and build against the Unreal Engine version documented by that snapshot.
6. Verify downloaded files against the version's `SHA256SUMS` file.

## Repository policy

- The `release` branch is the version catalog.
- Published snapshots under `versions/` are immutable.
- New releases are generated from sanitized, validated exports.
- Tags identify publication events; published tags are never moved.
- Private development infrastructure and internal working documents are not part of this repository.

## Project links

- [Official PGX Framework website](https://platanogames.github.io/PGXFramework/)
- [Extended documentation on the GitHub Wiki](https://github.com/platanogames/PGX-Framework/wiki)
- [Release history](CHANGELOG.md)
- [Compatibility matrix](COMPATIBILITY.md)
- [Known issues index](KNOWN_ISSUES.md)
- [Public roadmap](ROADMAP.md)
- [Contributing](CONTRIBUTING.md)
- [Support](SUPPORT.md)
- [Security policy](SECURITY.md)
- [Code of conduct](CODE_OF_CONDUCT.md)

## License

PGX Framework is distributed under the [Apache License 2.0](LICENSE.md). Third-party components remain subject to their respective terms; see [`NOTICE`](NOTICE) and the notices within each release snapshot.
