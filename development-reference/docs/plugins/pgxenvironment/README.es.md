# PGXEnvironment

[English](README.md) · **Español** · [Catálogo de plugins](../catalog.es.md)

Zonas, semillas definidas por el proyecto, umbrales, severidad y modificadores.

## Arquitectura: módulos y dependencias

![PGXEnvironment: 1 módulo declarado y 1 dependencia de plugin habilitada en su descriptor. No es un orden de ejecución.](../../diagrams/es/pgxenvironment.svg)

[Ampliar el diagrama](../../diagrams/es/pgxenvironment.svg) · [Fuente Mermaid editable](../../diagrams/es/pgxenvironment.mmd)

Una línea continua identifica un módulo del descriptor y su tipo Unreal; la discontinua identifica una dependencia de plugin habilitada. No son llamadas ni un orden de ejecución.

| Módulo | Tipo Unreal | Fase declarada |
|---|---|---|
| `PGXEnvironmentRuntime` | Runtime | Default |

Dependencias de plugin: `PGXCore`.

## Alcance y límites

La cobertura de herramientas de editor y fachadas Blueprint es limitada.

## Puntos de entrada

Rutas relativas a la raíz del proyecto o del paquete de fuentes:

- `UPGXEnvironmentSubsystem` — `Plugins/PGXEnvironment/Source/PGXEnvironmentRuntime/Public/PGXEnvironmentSubsystem.h`.
- `UPGXEnvironmentBlueprintLibrary` — `Plugins/PGXEnvironment/Source/PGXEnvironmentRuntime/Public/PGXEnvironmentBlueprintLibrary.h`.
- `UPGXEnvironmentTestUtility` — `Plugins/PGXEnvironment/Source/PGXEnvironmentRuntime/Public/PGXEnvironmentTestUtility.h`.

Referencia avanzada: [PGXEnvironment](../../../ai/plugins/PGXEnvironment.md). El descriptor del paquete es `Plugins/PGXEnvironment/PGXEnvironment.uplugin`.
