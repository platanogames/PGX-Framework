# Mermaid sources and published SVGs / Fuentes Mermaid y SVG

EN: edit the .mmd for the affected language; render the corresponding SVG with Mermaid 11 and preserve its accessible title and description. Keep both versions aligned. Solid lines in module maps denote declared modules and their Unreal type; dotted lines denote enabled plugin dependencies. A behavior diagram uses its own stated scope. The static SVG is what readers see: no diagram service or client-side JavaScript is needed.

ES: modifica el .mmd en el idioma correspondiente y regenera el SVG con Mermaid 11 manteniendo su título y descripción accesibles. Contrasta los nombres con el descriptor y no confundas dependencia con secuencia de ejecución. [Guías en español](../plugins/catalog.es.md) · [English guides](../plugins/catalog.md).


## Re-render one diagram / Regenerar un diagrama

From the snapshot root, using an already installed Mermaid 11 CLI / Desde la raíz de la instantánea, con Mermaid CLI 11 ya disponible:

    mmdc -i docs/diagrams/es/pgxsave.mmd -o docs/diagrams/es/pgxsave.svg -c docs/diagrams/mermaid-config.json -b "#0a0a1a"

Check the accessible title and description, the diagram type, the module/edge labels and the guide links in both languages before packaging. The bilingual guide catalog is [guides.json](guides.json).
