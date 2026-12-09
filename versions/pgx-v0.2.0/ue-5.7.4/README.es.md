# PGX Framework

**PGX pone la infraestructura. Tú haces el gameplay.**

> [!WARNING]
> **PGX se encuentra en desarrollo activo.** Esta vista previa pública permite
> que desarrolladores de Unreal Engine inspeccionen la arquitectura y las API,
> evalúen los sistemas incluidos y aporten comentarios técnicos útiles.
>
> Las API, el empaquetado, los límites de compatibilidad y los flujos de
> contribución pueden cambiar entre versiones `0.x`. En esta etapa PGX está
> destinado a evaluación, aprendizaje y desarrollo, y
> **todavía no se recomienda para proyectos en producción**.

[![Estado: Development Preview](https://img.shields.io/badge/estado-development_preview-orange.svg)](#vista-previa-de-desarrollo)
[![Licencia: Apache-2.0](https://img.shields.io/badge/licencia-Apache--2.0-green.svg)](LICENSE.md)

## Vista previa de desarrollo

[English](README.md) | Español

PGX reúne plugins para proyectos de Unreal Engine 5 que necesitan configuración
compartida, mensajería, persistencia, carga, audio y diagnóstico desde el
editor. Se apoya directamente en subsistemas, Data Assets y Gameplay Tags de
Unreal, con puntos de extensión visibles en C++.

Por ejemplo, tú decides qué pasa al recoger un objeto. PGX Core puede comunicar el evento; PGX GameFlow, cambiar de estado; y PGX Save, conservar el resultado para la próxima sesión. Son sistemas **dentro de Unreal**, no un backend de servidor ni un sustituto de tus mecánicas.

Si usas un asistente de IA, dale la documentación y los ejemplos de tu versión exacta; compila y prueba lo que sugiera. La integración con Verse está en exploración y no forma parte de esta versión preliminar.

## Estado de la versión preliminar

**PGX v0.2.0 Development Preview** · 26 plugins, 48 módulos y documentación con diagramas en español e inglés. El código de ejecución de esta entrega se comprobó en Windows con tres parches concretos de Unreal; no se extrapola a otros motores o plataformas.

| Unreal Engine | Editor/Shipping Win64 | Automatización pública |
|---|---|---|
| 5.6.1 | Compilados | 421/421 |
| 5.7.4 | Compilados | 421/421 |
| 5.8.4 | Compilados | 421/421 |

La demo se probó sin ventana; no se certificaron renderizado visible ni entradas humanas en los paquetes. [Qué se verificó](docs/validation/verification.md) · [Notas de 0.2.0](docs/releasing/v0.2.0.es.md). La disponibilidad de cada descarga se comprueba en el catálogo, no por el nombre del archivo.

## Modelo de desarrollo y publicación

El desarrollo diario se realiza en un monorepo privado canónico. Este repositorio
público recibe versiones revisadas que contienen únicamente
el código fuente, documentación, pruebas y archivos de proyecto aprobados para
distribución pública.

El repositorio público utiliza una única rama `release` y conserva cada
instantánea aprobada en `versions/pgx-vX.Y.Z/ue-<engine>/`. Las etiquetas y las publicaciones
de GitHub son límites inmutables. Las correcciones avanzan mediante una nueva
versión en lugar de reescribir una existente.

El material privado de trabajo, los componentes sin comportamiento, los archivos
generados, las cachés y el contenido sin un límite de redistribución verificado
quedan fuera. Un plugin incompleto puede incluirse cuando su alcance implementado
y sus limitaciones se describan de forma explícita como parte de esta versión preliminar.

Las incidencias y pull requests públicas forman parte del proceso de revisión. Tras la
revisión, los cambios aceptados se reconcilian con la línea canónica de desarrollo
y se incluyen en una versión pública posterior.

## Qué contiene el paquete de fuentes

Desde la raíz de la descarga: [Plugins](Plugins/) contiene el código aprobado; [Samples/PGXDemo](Samples/PGXDemo/) es el proyecto de ejemplo; [docs/plugins](docs/plugins/catalog.es.md) contiene las guías; [ai/manifest.json](ai/manifest.json), [llms.txt](llms.txt) y [skills](skills/pgx-choose-and-wire/SKILL.md) asisten a las herramientas de desarrollo. [PGX-VERSION.json](PGX-VERSION.json) identifica la versión y los parches de motor comprobados. No es el instalador del editor de Unreal.

## Plugins incluidos

La versión preliminar pública `v0.2.0` contiene **26 plugins y 48 módulos de Unreal**.
El repositorio combina sistemas consolidados con versiones preliminares; la
presencia de un plugin no significa que todas sus capacidades previstas estén implementadas.

| Grupo de madurez | Plugins |
|---|---|
| Fundación | `PGXCore` |
| Sistemas preliminares consolidados | `PGXAudio`, `PGXGameFlow`, `PGXLoading`, `PGXMGOS`, `PGXPSO`, `PGXSave` |
| Versiones preliminares funcionales | `PGXAbility`, `PGXCrafting`, `PGXInput`, `PGXInteraction`, `PGXInventory`, `PGXSpawn`, `PGXTrade` |
| Versiones preliminares estructuradas | `PGXAI`, `PGXCamera`, `PGXColony`, `PGXEnvironment`, `PGXUI`, `PGXVehicles` |
| Herramientas de editor y verificación | `PGXDocs`, `PGXEditorTools`, `PGXScaffold`, `PGXSimHarness`, `PGXTutorials`, `PGXVersionControl` |

La mayoría de plugins funcionales dependen de `PGXCore`. `PGXEditorTools` es una
capa de agregación exclusiva del editor que reúne los inspectores de los sistemas
seleccionados. Consulta el [catálogo de plugins](docs/plugins/catalog.md)
y el [mapa de dependencias](docs/architecture/modules-and-dependencies.md) antes de
habilitar un subconjunto.

## Arquitectura de un vistazo

PGX se organiza como un conjunto de plugins de Unreal Engine, no como una
plantilla de juego obligatoria.

- El código de ejecución y las herramientas de editor viven en módulos separados.
- La configuración y la comunicación utilizan Data Assets, subsistemas y
  Gameplay Tags de Unreal.
- El código fuente expone API de C++ y Blueprint, además de inspectores y
  validadores para los sistemas incluidos.

Cada plugin declara sus dependencias. La instantánea completa de 26 plugins ha
superado los controles documentados de Editor y Game, pero cada subconjunto debe
comprobarse contra sus descriptores y reglas de módulo. Consulta
[Verificación](docs/validation/verification.md) para conocer la evidencia exacta
y sus límites.

## Usar PGX v0.2.0

El paquete de **fuentes** y la **demo ejecutable** no son intercambiables. Para desarrollar, extrae el paquete de fuentes y abre [PGXDemo.uproject](Samples/PGXDemo/PGXDemo.uproject) con uno de los parches comprobados y tu toolchain de Unreal. Copia a tu proyecto solo los plugins que necesites junto con sus dependencias. Para probar una demo compilada, elige únicamente el ZIP Win64 que indique el parche exacto en la publicación y comprueba su SHA-256. [Primeros pasos](docs/getting-started/quickstart.es.md).

## Trabajar con asistentes de IA

Esta instantánea incluye un **paquete AI-Ready** autocontenido y neutral para
que cualquier asistente de programación con IA trabaje con PGX de forma
progresiva sin adivinar APIs ni cargar los 26 plugins de golpe:

- [`AGENTS.md`](AGENTS.md): invariantes de arquitectura, tabla de enrutado por
  tarea y comandos de compilación/pruebas de Unreal Engine (los adaptadores de
  raíz opcionales redirigen aquí automáticamente).
- [`ai/manifest.json`](ai/manifest.json): inventario legible por máquina con los
  26 plugins públicos, 48 módulos, dependencias, puntos de entrada públicos,
  prefijos de Gameplay Tags y prefijos de pruebas Automation generado desde el
  código fuente.
- [`ai/plugins/`](ai/plugins/PGXCore.md): 26 fichas uniformes de 8 secciones
  (alcance, dependencias, puntos de entrada verificados, contratos de extensión,
  límites de madurez, uso mínimo, pruebas y errores frecuentes).
- [`skills/`](skills/pgx-choose-and-wire/SKILL.md): 6 flujos portables en
  estándar abierto `SKILL.md` (elegir y conectar plugins, implementar features,
  crear plugins, pruebas Automation, revisión de integraciones y evaluación
  entre versiones de Unreal Engine).
- [`llms.txt`](llms.txt): índice superior compacto para carga rápida de contexto.

Indica siempre a tu asistente los archivos de tu instantánea exacta de PGX y
compila y prueba en Unreal Engine cada cambio sugerido antes de integrarlo.

## Documentación

**Diagramas por plugin:** [catálogo en español](docs/plugins/catalog.es.md) · [catálogo en inglés](docs/plugins/catalog.md). Cada guía muestra los módulos, las dependencias y el límite de la versión; para un recorrido completo, consulta [cómo se guarda una partida](docs/plugins/pgxsave/README.es.md).


La documentación de cada versión se distribuye junto al código fuente público
correspondiente siempre que es posible. De este modo, la guía arquitectónica y de
API permanece vinculada a la instantánea que describe.

Empieza por:

- [`docs/getting-started/quickstart.md`](docs/getting-started/quickstart.md): lista de comprobación para evaluar la versión preliminar
- [`docs/architecture/overview.md`](docs/architecture/overview.md): estructura del monorepo y límites entre plugins
- [`docs/architecture/system-map.md`](docs/architecture/system-map.md): capas y flujos entre plugins
- [`docs/architecture/modules-and-dependencies.md`](docs/architecture/modules-and-dependencies.md): topología exacta de plugins y módulos
- [`docs/plugins/catalog.md`](docs/plugins/catalog.md): responsabilidades implementadas y límites de los 26 plugins
- [`docs/validation/verification.md`](docs/validation/verification.md): comprobaciones realizadas y sus límites
- [Wiki del proyecto](https://platanogames.github.io/PGXFramework/es/wiki/): arquitectura y flujos de trabajo ampliados
- [`Plugins/`](Plugins/): descriptores, código fuente y documentación incluida
- [`Samples/PGXDemo/`](Samples/PGXDemo/): proyecto de ejemplo configurado
- [`CHANGELOG.md`](CHANGELOG.md): cambios públicos e historial de versiones
- [`KNOWN_ISSUES.md`](KNOWN_ISSUES.md): limitaciones verificadas de la versión preliminar
- [`ROADMAP.md`](ROADMAP.md): hitos públicos hacia un contrato estable
- [`docs/releasing/public-release-model.md`](docs/releasing/public-release-model.md): controles y política de instantáneas
- [`CONTRIBUTING.md`](CONTRIBUTING.md): flujo de contribución
- [`SUPPORT.md`](SUPPORT.md): información necesaria para solicitudes útiles
- [`SECURITY.md`](SECURITY.md): guía para informar vulnerabilidades de forma privada

## Camino hacia 1.0

La serie `0.x` es el periodo en el que PGX consolidará su contrato público. El
trabajo hacia `1.0` incluye:

- instalación reproducible desde un clon limpio;
- una matriz de compatibilidad de Unreal Engine respaldada por evidencia;
- ejemplos y flujos de validación mantenidos;
- una API pública y una política de deprecación documentadas;
- procesos estables de contribución y publicación;
- notas de migración para cambios incompatibles.

`1.0` significará que el contrato público seleccionado es estable. No significará
que todos los sistemas o extensiones futuras imaginables para PGX estén terminados.

## Contribuir

PGX se publica antes de `1.0` para que otros desarrolladores revisen la
arquitectura y las API antes de que esos cambios resulten costosos.

Antes de abrir una incidencia o pull request, lee [`CONTRIBUTING.md`](CONTRIBUTING.md).
Mantén los informes reproducibles y elimina credenciales, código privado de otros
proyectos, recursos con licencia y registros no relacionados de los ejemplos.

## Seguridad y soporte

No publiques posibles vulnerabilidades en una incidencia pública. Sigue
[`SECURITY.md`](SECURITY.md) para utilizar el canal privado.

Para preguntas de integración y solicitudes de soporte, sigue
[`SUPPORT.md`](SUPPORT.md) e incluye la revisión exacta de PGX, la versión de
Unreal Engine, la plataforma objetivo, los pasos de reproducción, el resultado
esperado y el resultado observado.

## Licencia y procedencia

PGX Framework se distribuye bajo la [Apache License 2.0](LICENSE.md).

El material de terceros, cuando exista, continúa regido por sus términos
respectivos. Consulta [`NOTICE`](NOTICE) y las cabeceras de cada archivo para
conocer la atribución y el límite de licencia aplicables.

Copyright 2024-2026 Platano Games.
