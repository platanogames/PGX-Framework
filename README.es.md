# PGX Framework

> **Vista previa de desarrollo** — PGX continúa en desarrollo activo. Las instantáneas publicadas están destinadas a revisar la arquitectura, explorar la API y evaluar el framework. Las API pueden cambiar de forma incompatible y todavía no se recomienda ninguna versión para producción.

**PGX pone la infraestructura. Tú haces el gameplay.** Dentro de Unreal, PGX aporta sistemas reutilizables de guardado, configuración, audio y flujo de estados; tú decides las mecánicas. No es un backend de servidor.


PGX reúne sistemas y herramientas de Unreal bajo un flujo común de configuración, extensión y diagnóstico. Usas C++ y Blueprints sobre los mismos DataAssets, con el estado de los subsistemas visible desde el editor.

**Pruébalo:** abre [`Samples/PGXDemo`](versions/pgx-v0.2.0/ue-5.7.4/Samples/PGXDemo/) — pulsa E, cambia el estado, guarda un contador, reinicia, léelo de vuelta.
[English](README.md) | Español

## Guías de desarrollo con diagramas

[26 guías de plugins en español](development-reference/docs/plugins/catalog.es.md) · [English](development-reference/docs/plugins/catalog.md) · [Wiki en español](https://platanogames.github.io/PGXFramework/es/wiki/index.html#plugin-guides).

Son guías de referencia. Para reproducir una versión, usa la copia de las guías de su instantánea. Cada ficha integra el diagrama de módulos y dependencias, su fuente Mermaid y los límites del plugin. Para una versión publicada, usa la documentación de su instantánea.

## PGX v0.2.0 Development Preview

Una entrega de fuentes para desarrollar con C++ y Blueprints. Las demos Win64 para ejecutar el ejemplo se publicarán aparte. Selecciona tu parche exacto de Unreal Engine: [5.6.1](versions/pgx-v0.2.0/ue-5.6.1/README.es.md) · [5.7.4](versions/pgx-v0.2.0/ue-5.7.4/README.es.md) · [5.8.4](versions/pgx-v0.2.0/ue-5.8.4/README.es.md).

[ZIP de fuentes](https://github.com/platanogames/PGX-Framework/releases/download/v0.2.0/PGX-Framework-v0.2.0-Sources.zip) · Estamos preparando una demo usable con todo lo nuevo de v0.2.0, que publicaremos junto con el harness para que puedas probarlo. El [changelog completo](CHANGELOG.md), con todas las mejoras y los arreglos, ya está publicado.

Los 26 plugins públicos compilaron para Windows Editor y Shipping en los tres parches; pasaron 421/421 pruebas públicas por parche. No se certifican gráficos, controles ni otras plataformas.

## Versiones

| Versión | Estado | Unreal Engine | Instantánea |
|---|---|---|---|
| [`v0.2.0`](versions/pgx-v0.2.0/ue-5.7.4/README.es.md) | Publicada · Development Preview | 5.6.1 · 5.7.4 · 5.8.4 | [Descargas](https://github.com/platanogames/PGX-Framework/releases/tag/v0.2.0) |
| [`v0.1.1`](versions/pgx-v0.1.1/ue-5.7.4/README.es.md) | **Publicada** | 5.7.4 | [Plugins](versions/pgx-v0.1.1/ue-5.7.4/Plugins/) · [Documentación](versions/pgx-v0.1.1/ue-5.7.4/docs/) · [PGXDemo](versions/pgx-v0.1.1/ue-5.7.4/Samples/PGXDemo/) |
| [`v0.1.0`](versions/pgx-v0.1.0/ue-5.6/README.es.md) | Publicada | 5.6 | [Plugins](versions/pgx-v0.1.0/ue-5.6/Plugins/) · [Documentación](versions/pgx-v0.1.0/ue-5.6/docs/) |

PGX publicó `v0.1.1` como versión preliminar en GitHub el 10 de agosto de 2026. La publicación incluye el [archivo específico de la versión](https://github.com/platanogames/PGX-Framework/releases/tag/v0.1.1).

Los metadatos del catálogo legibles por herramientas están en [`RELEASES.json`](RELEASES.json). Cada versión también contiene su propio `RELEASE.json` y un fichero [`SHA256SUMS`](versions/pgx-v0.2.0/ue-5.7.4/SHA256SUMS).

Consulta la [matriz de compatibilidad](COMPATIBILITY.md) para ver las rutas canónicas y la precisión registrada de cada límite de Unreal Engine.

## Verificación histórica: `v0.1.1`

La instantánea publicada contiene **26 plugins**, su código y documentación públicos y un proyecto de demostración listo para abrir con Unreal Engine 5.7.4.

Controles validados:

- Compilación de Unreal Editor: **792 acciones**, correcta.
- Compilación de Unreal Game: **414 acciones**, correcta.
- Automatización de PGXDemo: **3/3**.
- Automatización de Editor: **242/242**.
- Automatización de Game: **115/115**.
- Recursos de demostración: **7/7** verificados.
- Hallazgos del saneador y de secretos: **0**.
- Dependencias ausentes en el cierre y ciclos de dependencias: **0**.

Consulta el [README de la versión](versions/pgx-v0.1.1/ue-5.7.4/README.es.md), sus [límites de verificación](versions/pgx-v0.1.1/ue-5.7.4/docs/validation/verification.md) y sus [problemas conocidos](versions/pgx-v0.1.1/ue-5.7.4/KNOWN_ISSUES.md) antes de evaluarla.

## Cómo utilizar una instantánea

1. Selecciona una versión en la tabla anterior.
2. Lee su README, sus problemas conocidos y sus límites de verificación.
3. Copia los plugins necesarios desde `versions/pgx-v<versión>/ue-<versión-del-motor>/Plugins/` al directorio `Plugins/` de tu proyecto de Unreal, o abre el proyecto de ejemplo incluido cuando esté disponible.
4. Activa solo los plugins que necesites y revisa sus dependencias declaradas.
5. Genera los archivos del proyecto y compila con la versión de Unreal Engine documentada en esa instantánea.
6. Comprueba los archivos descargados con el fichero `SHA256SUMS` de la versión.

## Política del repositorio

- La rama `release` funciona como catálogo de versiones.
- Las instantáneas publicadas dentro de `versions/` son inmutables.
- Las nuevas versiones proceden de exportaciones saneadas y validadas.
- Las etiquetas identifican publicaciones y nunca se desplazan después de publicarse.
- La infraestructura privada de desarrollo y los documentos internos de trabajo no forman parte de este repositorio.

## Enlaces del proyecto

- [Sitio web oficial de PGX Framework](https://platanogames.github.io/PGXFramework/)
- [Documentación ampliada en la Wiki de GitHub](https://github.com/platanogames/PGX-Framework/wiki)
- [Historial de versiones](CHANGELOG.md)
- [Matriz de compatibilidad](COMPATIBILITY.md)
- [Índice de problemas conocidos](KNOWN_ISSUES.md)
- [Roadmap público](ROADMAP.md)
- [Cómo contribuir](CONTRIBUTING.md)
- [Soporte](SUPPORT.md)
- [Política de seguridad](SECURITY.md)
- [Código de conducta](CODE_OF_CONDUCT.md)

## Licencia

PGX Framework se distribuye bajo la [Apache License 2.0](LICENSE.md). Los componentes de terceros conservan sus propias condiciones; consulta [`NOTICE`](NOTICE) y los avisos incluidos en cada instantánea.
