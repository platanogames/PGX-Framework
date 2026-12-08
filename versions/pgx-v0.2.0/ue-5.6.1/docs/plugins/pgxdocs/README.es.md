# PGXDocs

[English](README.md) · **Español** · [Catálogo de plugins](../catalog.es.md)

Registro de documentación, Markdown, búsqueda, enlaces y visor del editor.

## Arquitectura: módulos y dependencias

![PGXDocs: 2 módulos declarados y 1 dependencia de plugin habilitada en su descriptor. No es un orden de ejecución.](../../diagrams/es/pgxdocs.svg)

[Ampliar el diagrama](../../diagrams/es/pgxdocs.svg) · [Fuente Mermaid editable](../../diagrams/es/pgxdocs.mmd)

Una línea continua identifica un módulo del descriptor y su tipo Unreal; la discontinua identifica una dependencia de plugin habilitada. No son llamadas ni un orden de ejecución.

| Módulo | Tipo Unreal | Fase declarada |
|---|---|---|
| `PGXDocs` | Editor | Default |
| `PGXDocsEditor` | Editor | Default |

Dependencias de plugin: `PGXCore`.

## Alcance y límites

No se garantiza el descubrimiento automático de proveedores.

## Puntos de entrada

Rutas relativas a la raíz del proyecto o del paquete de fuentes:

- `UPGXDocsSettings` — `Plugins/PGXDocs/Source/PGXDocs/Public/PGXDocsSettings.h`.

Referencia avanzada: [PGXDocs](../../../ai/plugins/PGXDocs.md). El descriptor del paquete es `Plugins/PGXDocs/PGXDocs.uplugin`.
