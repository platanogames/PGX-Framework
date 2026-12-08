# PGXAudio

**English** · [Español](README.es.md) · [Plugin catalog](../catalog.md)

Data-driven playback, channels, music/dialogue, pooling, mixing and legacy/Audio Modulation backends.

## Architecture: modules and dependencies

![PGXAudio: 2 declared modules and 2 enabled plugin dependencies in its descriptor. This is not an execution order.](../../diagrams/en/pgxaudio.svg)

[Open the full diagram](../../diagrams/en/pgxaudio.svg) · [Editable Mermaid source](../../diagrams/en/pgxaudio.mmd)

A solid line identifies a module declared by this plugin and its Unreal type; a dotted line identifies an enabled plugin dependency. These are not calls or a startup sequence.

| Module | Unreal type | Declared phase |
|---|---|---|
| `PGXAudioRuntime` | Runtime | Default |
| `PGXAudioEditor` | Editor | Default |

Plugin dependencies: `PGXCore`, `AudioModulation`.

## Scope and limits

Cross-platform and packaged-runtime coverage remains limited.

## Entry points

Paths are relative to the project or source-package root:

- `UPGXAudioMixSubsystem` — `Plugins/PGXAudio/Source/PGXAudioRuntime/Public/Mix/PGXAudioMixSubsystem.h`.
- `UPGXAudioSubsystem` — `Plugins/PGXAudio/Source/PGXAudioRuntime/Public/PGXAudioSubsystem.h`.
- `UPGXAudioComponent` — `Plugins/PGXAudio/Source/PGXAudioRuntime/Public/Component/PGXAudioComponent.h`.

Detailed API reference: [PGXAudio](../../../ai/plugins/PGXAudio.md). The package descriptor is `Plugins/PGXAudio/PGXAudio.uplugin`.
