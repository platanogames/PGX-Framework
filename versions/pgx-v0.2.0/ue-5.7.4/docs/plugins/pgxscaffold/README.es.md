# PGXScaffold

[English](README.md) · **Español** · [Catálogo de plugins](../catalog.es.md)

Plantillas y planes de creación con validación, ejecución y reversión.

## Arquitectura: módulos y dependencias

![PGXScaffold: 1 módulo declarado y 1 dependencia de plugin habilitada en su descriptor. No es un orden de ejecución.](../../diagrams/es/pgxscaffold.svg)

[Ampliar el diagrama](../../diagrams/es/pgxscaffold.svg) · [Fuente Mermaid editable](../../diagrams/es/pgxscaffold.mmd)

Una línea continua identifica un módulo del descriptor y su tipo Unreal; la discontinua identifica una dependencia de plugin habilitada. No son llamadas ni un orden de ejecución.

| Módulo | Tipo Unreal | Fase declarada |
|---|---|---|
| `PGXScaffoldEditor` | Editor | Default |

Dependencias de plugin: `PGXCore`.

## Alcance y límites

El proyecto debe revisar los resultados generados.

Referencia avanzada: [PGXScaffold](../../../ai/plugins/PGXScaffold.md). El descriptor del paquete es `Plugins/PGXScaffold/PGXScaffold.uplugin`.
