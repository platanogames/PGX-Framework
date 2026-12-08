# PGXAbility

[English](README.md) · **Español** · [Catálogo de plugins](../catalog.es.md)

Fachadas experimentales para habilidades, atributos y efectos del Gameplay Ability System.

## Arquitectura: módulos y dependencias

![PGXAbility: 2 módulos declarados y 2 dependencias de plugin habilitadas en su descriptor. No es un orden de ejecución.](../../diagrams/es/pgxability.svg)

[Ampliar el diagrama](../../diagrams/es/pgxability.svg) · [Fuente Mermaid editable](../../diagrams/es/pgxability.mmd)

Una línea continua identifica un módulo del descriptor y su tipo Unreal; la discontinua identifica una dependencia de plugin habilitada. No son llamadas ni un orden de ejecución.

| Módulo | Tipo Unreal | Fase declarada |
|---|---|---|
| `PGXAbilityRuntime` | Runtime | Default |
| `PGXAbilityEditor` | Editor | Default |

Dependencias de plugin: `PGXCore`, `GameplayAbilities`.

## Alcance y límites

El proyecto configura ActorInfo y la replicación.

## Puntos de entrada

Rutas relativas a la raíz del proyecto o del paquete de fuentes:

- `UPGXAbilitySubsystem` — `Plugins/PGXAbility/Source/PGXAbilityRuntime/Public/PGXAbilitySubsystem.h`.
- `UPGXAbilityComponent` — `Plugins/PGXAbility/Source/PGXAbilityRuntime/Public/PGXAbilityComponent.h`.
- `UPGXAbilityBlueprintLibrary` — `Plugins/PGXAbility/Source/PGXAbilityRuntime/Public/PGXAbilityBlueprintLibrary.h`.

Referencia avanzada: [PGXAbility](../../../ai/plugins/PGXAbility.md). El descriptor del paquete es `Plugins/PGXAbility/PGXAbility.uplugin`.
