# PGXEditorTools

[English](README.md) · **Español** · [Catálogo de plugins](../catalog.es.md)

Centro de inspectores y herramientas de los sistemas seleccionados.

## Arquitectura: módulos y dependencias

![PGXEditorTools: 1 módulo declarado y 8 dependencias de plugin habilitadas en su descriptor. No es un orden de ejecución.](../../diagrams/es/pgxeditortools.svg)

[Ampliar el diagrama](../../diagrams/es/pgxeditortools.svg) · [Fuente Mermaid editable](../../diagrams/es/pgxeditortools.mmd)

Una línea continua identifica un módulo del descriptor y su tipo Unreal; la discontinua identifica una dependencia de plugin habilitada. No son llamadas ni un orden de ejecución.

| Módulo | Tipo Unreal | Fase declarada |
|---|---|---|
| `PGXEditorToolsEditor` | Editor | Default |

Dependencias de plugin: `PGXCore`, `PGXVersionControl`, `PGXGameFlow`, `PGXSave`, `PGXPSO`, `PGXLoading`, `PGXMGOS`, `PGXAudio`.

## Alcance y límites

Es una capa del editor, no del runtime empaquetado.

Referencia avanzada: [PGXEditorTools](../../../ai/plugins/PGXEditorTools.md). El descriptor del paquete es `Plugins/PGXEditorTools/PGXEditorTools.uplugin`.
