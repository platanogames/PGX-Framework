# PGXAudio — AI Plugin Reference

## 1. Scope & Non-Goals

- **Implemented responsibility:** Data-driven audio playback, logical channels, music playlists, dialogue management, sound pooling, ducking/mixing, and dual backend support (legacy SoundMix and Audio Modulation).
- **Non-goals:** Does not ship licensed sound assets, replace Wwise/FMOD integrations, or guarantee cross-platform packaged audio behavior without project testing.

## 2. Modules & Dependencies

![PGXAudio: 2 declared modules and 2 enabled plugin dependencies in its descriptor. This is not an execution order.](../../docs/diagrams/en/pgxaudio.svg)

[Open the full diagram](../../docs/diagrams/en/pgxaudio.svg) · [Editable Mermaid source](../../docs/diagrams/en/pgxaudio.mmd)

Plugin guides: [English](../../docs/plugins/pgxaudio/README.md) · [Español](../../docs/plugins/pgxaudio/README.es.md).


- **Descriptor:** `Plugins/PGXAudio/PGXAudio.uplugin` (version `1.1.0`, maturity group: `Established preview systems`).
- **Runtime modules:** `PGXAudioRuntime`.
- **Editor / tooling modules:** `PGXAudioEditor` (`Editor`).
- **Plugin dependencies:** `AudioModulation`, `PGXCore`.
- **PGX module dependencies:** `PGXCoreRuntime` (runtime), `PGXCoreEditor` (editor).

## 3. Verified Entry Points

- **Subsystems:** `UPGXAudioSubsystem` (`Plugins/PGXAudio/Source/PGXAudioRuntime/Public/PGXAudioSubsystem.h`), `UPGXAudioMixSubsystem` (`Plugins/PGXAudio/Source/PGXAudioRuntime/Public/Mix/PGXAudioMixSubsystem.h`).
- **Component & Backends:** `UPGXAudioComponent` (`Plugins/PGXAudio/Source/PGXAudioRuntime/Public/Component/PGXAudioComponent.h`), `PGXAudioBackend.h`, `PGXAudioBackendLegacy.h`, `PGXAudioBackendModulation.h`.
- **Data Assets & Settings:** `UPGXAudioConfig`, `UPGXAudioProfile`, `UPGXAudioChannelConfig`, `UPGXAudioDuckingConfig`, `UPGXLevelAudioConfig`, `UPGXMusicPlaylist`, `UPGXSoundDefinition`, `UPGXAudioSettings`.
- **Blueprint & Types:** `UPGXAudioBlueprintLibrary`, `FPGXAudioBackendSwitchResult`, `FPGXAudioEventRecord`.

## 4. Extension Contracts

- **Data-driven playback:** Author sound cues/MetaSounds behind `UPGXSoundDefinition`, channel routing in `UPGXAudioChannelConfig`, and ducking rules in `UPGXAudioDuckingConfig`.
- **Dual backend abstraction:** Code supports both legacy SoundMix and Unreal `AudioModulation` backends behind `PGXAudioBackend.h`; do not assume only one backend exists.
- **Gameplay Tag prefixes:** `PGX.Audio`.

## 5. Maturity & Known Limits

- **Maturity group:** Established preview systems (`26` public headers).
- **Preview limits:** Cross-platform and packaged-runtime audio validation remains limited; validate backend switching and voice pooling on your target platform.

## 6. Minimal Usage Pattern

1. Enable `AudioModulation` and `PGXAudio` in `.uproject` and add `PGXAudioRuntime` to `.Build.cs`.
2. Author `UPGXAudioConfig` + `UPGXSoundDefinition` assets and resolve `UPGXAudioSubsystem` via `FPGXSubsystemResolver`.
3. Trigger sounds, music, or mix profiles by Gameplay Tag or Data Asset rather than hardcoded `USoundBase` paths.

## 7. Verification & Tests

- **Declared automation tests:** `23` tests under `PGX.Audio`.
- **Command:** `Automation RunTests PGX.Audio; Quit`.

## 8. Common AI Agent Pitfalls

- Forgetting to enable Unreal's `AudioModulation` engine plugin alongside `PGXAudio`.
- Describing or hardcoding `PGXAudio` as legacy-only or AudioModulation-only when both backend paths exist and can switch.
- Leaking pooled voices or active backend handles across world teardown / PIE restart.
- Testing audio playback in `-NullRHI` headless runs assuming real hardware audio output device state.
