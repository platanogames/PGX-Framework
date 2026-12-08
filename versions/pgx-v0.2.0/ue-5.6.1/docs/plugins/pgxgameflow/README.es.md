# PGXGameFlow

[English](README.md) · **Español** · [Catálogo de plugins](../catalog.es.md)

Estados por canal y Gameplay Tag, reglas de transición e historial.

## Arquitectura: módulos y dependencias

![PGXGameFlow: 2 módulos declarados y 1 dependencia de plugin habilitada en su descriptor. No es un orden de ejecución.](../../diagrams/es/pgxgameflow.svg)

[Ampliar el diagrama](../../diagrams/es/pgxgameflow.svg) · [Fuente Mermaid editable](../../diagrams/es/pgxgameflow.mmd)

Una línea continua identifica un módulo del descriptor y su tipo Unreal; la discontinua identifica una dependencia de plugin habilitada. No son llamadas ni un orden de ejecución.

| Módulo | Tipo Unreal | Fase declarada |
|---|---|---|
| `PGXGameFlowRuntime` | Runtime | Default |
| `PGXGameFlowEditor` | Editor | Default |

Dependencias de plugin: `PGXCore`.

## Alcance y límites

Las API pueden cambiar durante la versión preliminar; el filtro de reglas y la aceptación final no son la misma cosa.

La regla se busca por el estado de origen exacto. Si no hay regla, **pasa ese filtro**; una lista de destinos permitidos puede restringirlo y un veto coincidente lo rechaza. Siguen aplicándose las comprobaciones del canal, el estado redundante y la cola. Pasar la regla no significa que se haya aplicado la transición.

## Puntos de entrada

Rutas relativas a la raíz del proyecto o del paquete de fuentes:

- `UPGXGameFlowSubsystem` — `Plugins/PGXGameFlow/Source/PGXGameFlowRuntime/Public/PGXGameFlowSubsystem.h`.
- `UPGXLevelTransitionSubsystem` — `Plugins/PGXGameFlow/Source/PGXGameFlowRuntime/Public/PGXLevelTransitionSubsystem.h`.
- `UPGXSessionManager` — `Plugins/PGXGameFlow/Source/PGXGameFlowRuntime/Public/PGXSessionManager.h`.

## GameFlow: ¿la regla deja pasar el destino?

Se comprueba la regla del estado de origen. Sin regla, este filtro permite; una lista activa o un veto pueden rechazar. Pasar este filtro no garantiza aplicar el cambio.

![Se comprueba la regla del estado de origen. Sin regla, este filtro permite; una lista activa o un veto pueden rechazar. Pasar este filtro no garantiza aplicar el cambio.](../../diagrams/es/gameflow-reglas.svg)

[Ampliar el diagrama](../../diagrams/es/gameflow-reglas.svg) · [Fuente Mermaid editable](../../diagrams/es/gameflow-reglas.mmd)

## Demo: ¿cuándo cuenta una interacción?

La demo elige el próximo número; GameFlow valida el estado y Save persiste los datos. Solo se confirma el contador si guardar devuelve éxito. Ante un error se restaura el valor previo y, cuando procede, se solicita volver al estado anterior.

![La demo elige el próximo número; GameFlow valida el estado y Save persiste los datos. Solo se confirma el contador si guardar devuelve éxito. Ante un error se restaura el valor previo y, cuando procede, se solicita volver al estado anterior.](../../diagrams/es/demo-contador.svg)

[Ampliar el diagrama](../../diagrams/es/demo-contador.svg) · [Fuente Mermaid editable](../../diagrams/es/demo-contador.mmd)

Referencia avanzada: [PGXGameFlow](../../../ai/plugins/PGXGameFlow.md). El descriptor del paquete es `Plugins/PGXGameFlow/PGXGameFlow.uplugin`.
