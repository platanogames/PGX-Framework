# PGXAI

[English](README.md) · **Español** · [Catálogo de plugins](../catalog.es.md)

Registro de agentes de juego y ejecución y consulta de Behavior Trees.

## Arquitectura: módulos y dependencias

![PGXAI: 2 módulos declarados y 1 dependencia de plugin habilitada en su descriptor. No es un orden de ejecución.](../../diagrams/es/pgxai.svg)

[Ampliar el diagrama](../../diagrams/es/pgxai.svg) · [Fuente Mermaid editable](../../diagrams/es/pgxai.mmd)

Una línea continua identifica un módulo del descriptor y su tipo Unreal; la discontinua identifica una dependencia de plugin habilitada. No son llamadas ni un orden de ejecución.

| Módulo | Tipo Unreal | Fase declarada |
|---|---|---|
| `PGXAIRuntime` | Runtime | Default |
| `PGXAIEditor` | Editor | Default |

Dependencias de plugin: `PGXCore`.

## Alcance y límites

No es el asistente de programación. Percepción, planificación y coordinación de escuadras no están completas.

## Puntos de entrada

Rutas relativas a la raíz del proyecto o del paquete de fuentes:

- `UPGXAISubsystem` — `Plugins/PGXAI/Source/PGXAIRuntime/Public/PGXAISubsystem.h`.
- `UPGXPerceptionComponent` — `Plugins/PGXAI/Source/PGXAIRuntime/Public/PGXPerceptionComponent.h`.
- `UPGXAIBlueprintLibrary` — `Plugins/PGXAI/Source/PGXAIRuntime/Public/PGXAIBlueprintLibrary.h`.

Referencia avanzada: [PGXAI](../../../ai/plugins/PGXAI.md). El descriptor del paquete es `Plugins/PGXAI/PGXAI.uplugin`.
