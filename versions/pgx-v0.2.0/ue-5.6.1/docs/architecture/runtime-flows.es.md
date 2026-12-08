# Recorridos de ejecución

[English](runtime-flows.md) · [Catálogo](../plugins/catalog.es.md)

Los módulos muestran la estructura. Los diagramas siguientes explican decisiones y llamadas; una flecha entre plugins no implica por sí sola una dependencia de runtime.

## GameFlow: ¿la regla deja pasar el destino?

Se comprueba la regla del estado de origen. Sin regla, este filtro permite; una lista activa o un veto pueden rechazar. Pasar este filtro no garantiza aplicar el cambio.

![Se comprueba la regla del estado de origen. Sin regla, este filtro permite; una lista activa o un veto pueden rechazar. Pasar este filtro no garantiza aplicar el cambio.](../diagrams/es/gameflow-reglas.svg)

[Ampliar el diagrama](../diagrams/es/gameflow-reglas.svg) · [Fuente Mermaid editable](../diagrams/es/gameflow-reglas.mmd)

## PGX Save: escribir un valor no es guardar la partida

La demo cambia un dato del dominio en memoria. Una operación explícita de contexto y slot pide a PGXSave que lo guarde mediante su proveedor. Tras reabrir, solo se lee el contador si se cargó la partida y hay un dominio válido.

![La demo cambia un dato del dominio en memoria. Una operación explícita de contexto y slot pide a PGXSave que lo guarde mediante su proveedor. Tras reabrir, solo se lee el contador si se cargó la partida y hay un dominio válido.](../diagrams/es/save-memoria-persistencia.svg)

[Ampliar el diagrama](../diagrams/es/save-memoria-persistencia.svg) · [Fuente Mermaid editable](../diagrams/es/save-memoria-persistencia.mmd)

## Demo: ¿cuándo cuenta una interacción?

La demo elige el próximo número; GameFlow valida el estado y Save persiste los datos. Solo se confirma el contador si guardar devuelve éxito. Ante un error se restaura el valor previo y, cuando procede, se solicita volver al estado anterior.

![La demo elige el próximo número; GameFlow valida el estado y Save persiste los datos. Solo se confirma el contador si guardar devuelve éxito. Ante un error se restaura el valor previo y, cuando procede, se solicita volver al estado anterior.](../diagrams/es/demo-contador.svg)

[Ampliar el diagrama](../diagrams/es/demo-contador.svg) · [Fuente Mermaid editable](../diagrams/es/demo-contador.mmd)
