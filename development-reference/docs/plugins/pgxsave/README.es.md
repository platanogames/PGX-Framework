# PGXSave

[English](README.md) · **Español** · [Catálogo de plugins](../catalog.es.md)

Slots y dominios de guardado, serialización, copias de seguridad y proveedores de almacenamiento.

## Arquitectura: módulos y dependencias

![PGXSave: 2 módulos declarados y 1 dependencia de plugin habilitada en su descriptor. No es un orden de ejecución.](../../diagrams/es/pgxsave.svg)

[Ampliar el diagrama](../../diagrams/es/pgxsave.svg) · [Fuente Mermaid editable](../../diagrams/es/pgxsave.mmd)

Una línea continua identifica un módulo del descriptor y su tipo Unreal; la discontinua identifica una dependencia de plugin habilitada. No son llamadas ni un orden de ejecución.

| Módulo | Tipo Unreal | Fase declarada |
|---|---|---|
| `PGXSaveRuntime` | Runtime | Default |
| `PGXSaveNodes` | UncookedOnly | Default |

Dependencias de plugin: `PGXCore`.

## Alcance y límites

La compatibilidad entre versiones de los datos del juego sigue siendo responsabilidad del proyecto.

## Puntos de entrada

Rutas relativas a la raíz del proyecto o del paquete de fuentes:

- `UPGXSaveSubsystem` — `Plugins/PGXSave/Source/PGXSaveRuntime/Public/PGXSaveSubsystem.h`.
- `UPGXSaveBlueprintLibrary` — `Plugins/PGXSave/Source/PGXSaveRuntime/Public/PGXSaveBlueprintLibrary.h`.
- `UPGXSaveTestUtility` — `Plugins/PGXSave/Source/PGXSaveRuntime/Public/PGXSaveTestUtility.h`.

## PGX Save: escribir un valor no es guardar la partida

La demo cambia un dato del dominio en memoria. Una operación explícita de contexto y slot pide a PGXSave que lo guarde mediante su proveedor. Tras reabrir, solo se lee el contador si se cargó la partida y hay un dominio válido.

![La demo cambia un dato del dominio en memoria. Una operación explícita de contexto y slot pide a PGXSave que lo guarde mediante su proveedor. Tras reabrir, solo se lee el contador si se cargó la partida y hay un dominio válido.](../../diagrams/es/save-memoria-persistencia.svg)

[Ampliar el diagrama](../../diagrams/es/save-memoria-persistencia.svg) · [Fuente Mermaid editable](../../diagrams/es/save-memoria-persistencia.mmd)

## Demo: ¿cuándo cuenta una interacción?

La demo elige el próximo número; GameFlow valida el estado y Save persiste los datos. Solo se confirma el contador si guardar devuelve éxito. Ante un error se restaura el valor previo y, cuando procede, se solicita volver al estado anterior.

![La demo elige el próximo número; GameFlow valida el estado y Save persiste los datos. Solo se confirma el contador si guardar devuelve éxito. Ante un error se restaura el valor previo y, cuando procede, se solicita volver al estado anterior.](../../diagrams/es/demo-contador.svg)

[Ampliar el diagrama](../../diagrams/es/demo-contador.svg) · [Fuente Mermaid editable](../../diagrams/es/demo-contador.mmd)

Referencia avanzada: [PGXSave](../../../ai/plugins/PGXSave.md). El descriptor del paquete es `Plugins/PGXSave/PGXSave.uplugin`.
