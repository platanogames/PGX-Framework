# PGXPSO

[English](README.md) · **Español** · [Catálogo de plugins](../catalog.es.md)

Precalentamiento de PSO por contexto, lotes y eliminación de duplicados.

## Arquitectura: módulos y dependencias

![PGXPSO: 2 módulos declarados y 1 dependencia de plugin habilitada en su descriptor. No es un orden de ejecución.](../../diagrams/es/pgxpso.svg)

[Ampliar el diagrama](../../diagrams/es/pgxpso.svg) · [Fuente Mermaid editable](../../diagrams/es/pgxpso.mmd)

Una línea continua identifica un módulo del descriptor y su tipo Unreal; la discontinua identifica una dependencia de plugin habilitada. No son llamadas ni un orden de ejecución.

| Módulo | Tipo Unreal | Fase declarada |
|---|---|---|
| `PGXPSORuntime` | Runtime | Default |
| `PGXPSOEditor` | Editor | Default |

Dependencias de plugin: `PGXCore`.

## Alcance y límites

Hay que validar los pipelines en cada plataforma del proyecto.

## Puntos de entrada

Rutas relativas a la raíz del proyecto o del paquete de fuentes:

- `UPGXPSOSubsystem` — `Plugins/PGXPSO/Source/PGXPSORuntime/Public/PGXPSOSubsystem.h`.
- `UPGXPSOBlueprintLibrary` — `Plugins/PGXPSO/Source/PGXPSORuntime/Public/PGXPSOBlueprintLibrary.h`.
- `UPGXPSOTestUtility` — `Plugins/PGXPSO/Source/PGXPSORuntime/Public/PGXPSOTestUtility.h`.

Referencia avanzada: [PGXPSO](../../../ai/plugins/PGXPSO.md). El descriptor del paquete es `Plugins/PGXPSO/PGXPSO.uplugin`.
