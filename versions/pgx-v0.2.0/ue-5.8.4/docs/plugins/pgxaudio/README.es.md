# PGXAudio

[English](README.md) · **Español** · [Catálogo de plugins](../catalog.es.md)

Reproducción, canales, música, diálogo, mezcla y reutilización de reproductores.

## Arquitectura: módulos y dependencias

![PGXAudio: 2 módulos declarados y 2 dependencias de plugin habilitadas en su descriptor. No es un orden de ejecución.](../../diagrams/es/pgxaudio.svg)

[Ampliar el diagrama](../../diagrams/es/pgxaudio.svg) · [Fuente Mermaid editable](../../diagrams/es/pgxaudio.mmd)

Una línea continua identifica un módulo del descriptor y su tipo Unreal; la discontinua identifica una dependencia de plugin habilitada. No son llamadas ni un orden de ejecución.

| Módulo | Tipo Unreal | Fase declarada |
|---|---|---|
| `PGXAudioRuntime` | Runtime | Default |
| `PGXAudioEditor` | Editor | Default |

Dependencias de plugin: `PGXCore`, `AudioModulation`.

## Alcance y límites

Coexisten el backend clásico y Audio Modulation; la cobertura entre plataformas es limitada.

## Puntos de entrada

Rutas relativas a la raíz del proyecto o del paquete de fuentes:

- `UPGXAudioMixSubsystem` — `Plugins/PGXAudio/Source/PGXAudioRuntime/Public/Mix/PGXAudioMixSubsystem.h`.
- `UPGXAudioSubsystem` — `Plugins/PGXAudio/Source/PGXAudioRuntime/Public/PGXAudioSubsystem.h`.
- `UPGXAudioComponent` — `Plugins/PGXAudio/Source/PGXAudioRuntime/Public/Component/PGXAudioComponent.h`.

Referencia avanzada: [PGXAudio](../../../ai/plugins/PGXAudio.md). El descriptor del paquete es `Plugins/PGXAudio/PGXAudio.uplugin`.
