# Primera práctica: guardar un contador

PGX v0.2.0 Development Preview: Windows con UE 5.6.1, 5.7.4 o 5.8.4. Usa la descarga que corresponda a lo que vas a hacer (fuentes o demo compilada).

[English](quickstart.md) · [Guía de Save](../plugins/pgxsave/README.es.md)

Abre una copia de la demo de tu versión de Unreal. Pulsa E y anota el contador después de que se confirme el guardado. Cierra solo esa demo. Al reabrir, lee el valor **antes** de volver a pulsar E: debe conservarse. La siguiente interacción lo incrementa en uno. Si falla la operación, la demo no debe anunciar un guardado correcto.

![La demo elige el próximo número; GameFlow valida el estado y Save persiste los datos. Solo se confirma el contador si guardar devuelve éxito. Ante un error se restaura el valor previo y, cuando procede, se solicita volver al estado anterior.](../diagrams/es/demo-contador.svg)

[Ampliar el diagrama](../diagrams/es/demo-contador.svg) · [Fuente Mermaid editable](../diagrams/es/demo-contador.mmd)
