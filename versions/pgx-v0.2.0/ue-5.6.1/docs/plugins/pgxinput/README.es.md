# PGXInput

[English](README.md) · **Español** · [Catálogo de plugins](../catalog.es.md)

Contextos de Enhanced Input, prioridades, exclusividad y búfer de entradas.

## Arquitectura: módulos y dependencias

![PGXInput: 2 módulos declarados y 2 dependencias de plugin habilitadas en su descriptor. No es un orden de ejecución.](../../diagrams/es/pgxinput.svg)

[Ampliar el diagrama](../../diagrams/es/pgxinput.svg) · [Fuente Mermaid editable](../../diagrams/es/pgxinput.mmd)

Una línea continua identifica un módulo del descriptor y su tipo Unreal; la discontinua identifica una dependencia de plugin habilitada. No son llamadas ni un orden de ejecución.

| Módulo | Tipo Unreal | Fase declarada |
|---|---|---|
| `PGXInputRuntime` | Runtime | Default |
| `PGXInputEditor` | Editor | Default |

Dependencias de plugin: `PGXCore`, `EnhancedInput`.

## Alcance y límites

No ofrece reasignación de controles ni detección automática del dispositivo.

## Puntos de entrada

Rutas relativas a la raíz del proyecto o del paquete de fuentes:

- `UPGXInputDeviceManager` — `Plugins/PGXInput/Source/PGXInputRuntime/Public/PGXInputDeviceManager.h`.
- `UPGXInputSubsystem` — `Plugins/PGXInput/Source/PGXInputRuntime/Public/PGXInputSubsystem.h`.
- `UPGXInputBlueprintLibrary` — `Plugins/PGXInput/Source/PGXInputRuntime/Public/PGXInputBlueprintLibrary.h`.

Referencia avanzada: [PGXInput](../../../ai/plugins/PGXInput.md). El descriptor del paquete es `Plugins/PGXInput/PGXInput.uplugin`.
