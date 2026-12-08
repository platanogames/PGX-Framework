# PGXSimHarness

[English](README.md) · **Español** · [Catálogo de plugins](../catalog.es.md)

Población de demos y verificación desde el editor, incluida la cobertura parcial o ausente.

## Arquitectura: módulos y dependencias

![PGXSimHarness: 1 módulo declarado y 21 dependencias de plugin habilitadas en su descriptor. No es un orden de ejecución.](../../diagrams/es/pgxsimharness.svg)

[Ampliar el diagrama](../../diagrams/es/pgxsimharness.svg) · [Fuente Mermaid editable](../../diagrams/es/pgxsimharness.mmd)

Una línea continua identifica un módulo del descriptor y su tipo Unreal; la discontinua identifica una dependencia de plugin habilitada. No son llamadas ni un orden de ejecución.

| Módulo | Tipo Unreal | Fase declarada |
|---|---|---|
| `PGXSimHarnessEditor` | Editor | Default |

Dependencias de plugin: `PGXCore`, `PGXGameFlow`, `PGXSave`, `PGXPSO`, `PGXLoading`, `PGXMGOS`, `PGXAudio`, `PGXSpawn`, `PGXAI`, `PGXAbility`, `PGXDocs`, `PGXInput`, `PGXUI`, `PGXCamera`, `PGXInteraction`, `PGXInventory`, `PGXColony`, `PGXCrafting`, `PGXEnvironment`, `PGXTrade`, `PGXVehicles`.

## Alcance y límites

Es diagnóstico; no certifica que todos los sistemas estén completos.

Referencia avanzada: [PGXSimHarness](../../../ai/plugins/PGXSimHarness.md). El descriptor del paquete es `Plugins/PGXSimHarness/PGXSimHarness.uplugin`.
