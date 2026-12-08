# PGXTutorials

[English](README.md) · **Español** · [Catálogo de plugins](../catalog.es.md)

Centro de tutoriales, indicaciones y acciones guiadas dentro del editor.

## Arquitectura: módulos y dependencias

![PGXTutorials: 1 módulo declarado y 2 dependencias de plugin habilitadas en su descriptor. No es un orden de ejecución.](../../diagrams/es/pgxtutorials.svg)

[Ampliar el diagrama](../../diagrams/es/pgxtutorials.svg) · [Fuente Mermaid editable](../../diagrams/es/pgxtutorials.mmd)

Una línea continua identifica un módulo del descriptor y su tipo Unreal; la discontinua identifica una dependencia de plugin habilitada. No son llamadas ni un orden de ejecución.

| Módulo | Tipo Unreal | Fase declarada |
|---|---|---|
| `PGXTutorialsEditor` | Editor | Default |

Dependencias de plugin: `PGXCore`, `EditorScriptingUtilities`.

## Alcance y límites

No se promete una API pública de extensión estable en esta versión.

Referencia avanzada: [PGXTutorials](../../../ai/plugins/PGXTutorials.md). El descriptor del paquete es `Plugins/PGXTutorials/PGXTutorials.uplugin`.
