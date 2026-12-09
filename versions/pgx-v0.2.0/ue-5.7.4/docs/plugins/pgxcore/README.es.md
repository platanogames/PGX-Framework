# PGXCore

[English](README.md) · **Español** · [Catálogo de plugins](../catalog.es.md)

Contratos compartidos: configuración, registro, mensajes, manejadores de eventos y observabilidad.

## Arquitectura: módulos y dependencias

![PGXCore: 5 módulos declarados y 1 dependencia de plugin habilitada en su descriptor. No es un orden de ejecución.](../../diagrams/es/pgxcore.svg)

[Ampliar el diagrama](../../diagrams/es/pgxcore.svg) · [Fuente Mermaid editable](../../diagrams/es/pgxcore.mmd)

Una línea continua identifica un módulo del descriptor y su tipo Unreal; la discontinua identifica una dependencia de plugin habilitada. No son llamadas ni un orden de ejecución.

| Módulo | Tipo Unreal | Fase declarada |
|---|---|---|
| `PGXCoreRuntime` | Runtime | Default |
| `PGXCoreEditor` | Editor | Default |
| `PGXCoreNodes` | UncookedOnly | Default |
| `PGXCoreDeveloper` | DeveloperTool | Default |
| `PGXRegistryEditor` | Editor | Default |

Dependencias de plugin: `SlateIM`.

## Alcance y límites

Es la base del conjunto público; un contrato compartido no es una mecánica de juego.

## Puntos de entrada

Rutas relativas a la raíz del proyecto o del paquete de fuentes:

- `UPGXAPIManager` — `Plugins/PGXCore/Source/PGXCoreRuntime/Public/Subsystems/PGXAPIManager.h`.
- `UPGXConfigSubsystem` — `Plugins/PGXCore/Source/PGXCoreRuntime/Public/Subsystems/PGXConfigSubsystem.h`.
- `UPGXCoreTaggedRegistrySubsystem` — `Plugins/PGXCore/Source/PGXCoreRuntime/Public/Subsystems/PGXCoreTaggedRegistrySubsystem.h`.

## Demo: ¿cuándo cuenta una interacción?

La demo elige el próximo número; GameFlow valida el estado y Save persiste los datos. Solo se confirma el contador si guardar devuelve éxito. Ante un error se restaura el valor previo y, cuando procede, se solicita volver al estado anterior.

![La demo elige el próximo número; GameFlow valida el estado y Save persiste los datos. Solo se confirma el contador si guardar devuelve éxito. Ante un error se restaura el valor previo y, cuando procede, se solicita volver al estado anterior.](../../diagrams/es/demo-contador.svg)

[Ampliar el diagrama](../../diagrams/es/demo-contador.svg) · [Fuente Mermaid editable](../../diagrams/es/demo-contador.mmd)

Referencia avanzada: [PGXCore](../../../ai/plugins/PGXCore.md). El descriptor del paquete es `Plugins/PGXCore/PGXCore.uplugin`.
