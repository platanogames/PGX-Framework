# Release history

This root index tracks the version catalog. Detailed notes remain inside each version snapshot.

## Development history leading up to v0.2.0 / Desarrollo previo a v0.2.0

**Development update · Avance de desarrollo · 2026-12-09.** The Win64 builds and automated tests below cover the release candidate, not the public `v0.1.1` ZIP. Las pruebas de arranque en Windows sin Unreal se detallan por parche en la sección v0.2.0.

### Avances de desarrollo

- **Guías de plugins con diagramas.** Las [26 guías EN/ES](development-reference/docs/plugins/catalog.es.md) integran sus mapas de módulos y dependencias, las fuentes Mermaid y tres recorridos: reglas de GameFlow, persistencia de Save y el contador de la demo. La ficha de GameFlow distingue pasar el filtro sin regla de origen de aceptar la transición completa. Documentación para programar con o sin asistente de IA; no modifica el ZIP v0.1.1.
- **Guardado y flujo.** En la candidata, PGXDemo separa las partidas de prueba de las del jugador, incluso cuando la partida ya ocupa el único slot disponible. Si se rechaza una escritura, el contador y el estado de la demo vuelven juntos al punto anterior.
- **Herramientas de Unreal.** El visor de documentación incluye su capítulo de bienvenida. Las pruebas liberan los mundos temporales que crean; el ejemplo de GameFlow se comprueba con reglas propias en vez de cambiar las del proyecto.
- **Sistemas reutilizables.** Se ha afinado la resolución de subsistemas configurados, la coordinación de carga y estados, los intercambios de inventario y la selección de objetivos en coordenadas grandes. Crafting incorpora una biblioteca para Blueprints.
- **Distribución.** Se comprueba la procedencia del mapa y sus seis recursos. La exportación conserva sus binarios e incluye en el `NOTICE` público la nota sobre la modificación local de MD4C.

**Verificación de esta candidata (Win64):** los 26 plugins públicos compilaron en Editor y Shipping en UE **5.6.1, 5.7.4 y 5.8.4**. Pasaron 421/421 pruebas públicas en cada motor, con avisos y sin fallos ni omisiones. Un segundo proceso del Editor leyó el contador antes de incrementarlo; la partida de control se mantuvo intacta. En el entorno de compilación, las tres demos Shipping se empaquetaron y arrancaron sin ventana. Consulta por separado las pruebas en Windows sin Unreal que se detallan más abajo; no se comprobaron imagen ni controles interactivos. En la candidata con los diagramas pasaron 93/93 pruebas de scripts y se verificó la exportación pública de 1.624 archivos.

### Development updates

- **Plugin guides with diagrams.** All [26 EN/ES guides](development-reference/docs/plugins/catalog.md) embed their module and dependency maps and link the Mermaid sources. Three walkthroughs cover GameFlow rules, Save persistence and the sample counter. GameFlow now distinguishes a missing source-state rule from acceptance of the overall transition. Developer documentation, with or without a coding assistant; no change to the v0.1.1 ZIP.
- **Saving and game flow.** In the candidate, PGXDemo keeps test saves separate from player saves, even when the player already occupies the only available slot. If a write is rejected, the counter and the demo’s flow state both return to their previous values.
- **Unreal tooling.** The documentation viewer includes its welcome chapter. Tests release the temporary worlds they create; the GameFlow example uses its own test rules instead of changing the project’s rules.
- **Reusable systems.** Changes cover configured subsystem resolution, coordination between loading and game flow, inventory exchanges, and target selection at large world coordinates. Crafting gains a Blueprint library.
- **Distribution.** The sample map and its six configuration assets have provenance checks. The export preserves the binary assets and includes the note about the local MD4C change in the public `NOTICE`.

**Verification of this candidate (Win64):** the 26 public plugins built for Editor and Shipping on UE **5.6.1, 5.7.4 and 5.8.4**. All 421 public automation tests passed on each engine, with warnings but no failures or skipped tests. A second editor process read the saved counter before incrementing it; the control save was unchanged. All three Shipping demos were packaged and started headlessly on the build system. See the separate clean-Windows results below. Visual rendering and player controls were not tested. On the candidate with integrated diagrams all 93 script tests passed; the 1,624-file public export was verified.

## v0.2.0 Development Preview — 2026-12-09

One source package for UE 5.6.1, 5.7.4 and 5.8.4. [Source ZIP](https://github.com/platanogames/PGX-Framework/releases/download/v0.2.0/PGX-Framework-v0.2.0-Sources.zip) · We are preparing a usable demo with everything new in v0.2.0, which we will publish together with the harness so you can try it out. This changelog already lists all improvements and fixes. [Full notes](versions/pgx-v0.2.0/ue-5.7.4/docs/releasing/v0.2.0.md).

Una entrega de fuentes para los tres parches de Unreal. [ZIP de fuentes](https://github.com/platanogames/PGX-Framework/releases/download/v0.2.0/PGX-Framework-v0.2.0-Sources.zip) · Estamos preparando una demo usable con todo lo nuevo de v0.2.0, que publicaremos junto con el harness para que puedas probarlo. Este changelog ya recoge todas las mejoras y los arreglos. [Notas completas](versions/pgx-v0.2.0/ue-5.7.4/docs/releasing/v0.2.0.es.md).

**Win64 demos on Windows without Unreal.** Three private candidate ZIPs were built. UE 5.6.1 (three fresh systems) and 5.7.4 (one) requested the Microsoft Visual C++ 2015–2022 Redistributable (x64) before the game started. A launch after installing that prerequisite has not yet been verified. UE 5.8.4 started without running an installer and opened its three packaged data files (PAK, UTOC and UCAS). This was a headless test, not a graphics or input test.

**What comes with each candidate ZIP.** The README now gives the startup result for that engine patch. The package includes the producer notices for Noto, Roboto and the matching oneTBB version. The packaging change leaves the verified game files unchanged; it does not announce a public download.

**Demos Win64 en Windows sin Unreal.** Se prepararon tres ZIP candidatos en privado. UE 5.6.1 (tres sistemas limpios) y 5.7.4 (uno) pidieron el redistribuible Microsoft Visual C++ 2015–2022 (x64) antes de abrir el juego. Aún no se ha comprobado el arranque tras instalarlo. UE 5.8.4 arrancó sin ejecutar ningún instalador y abrió sus tres archivos de datos (PAK, UTOC y UCAS). Fue una prueba sin ventana, no de gráficos ni de controles.

**Qué incluye cada ZIP candidato.** El README indica el resultado de arranque de ese parche. El paquete incorpora los avisos del proveedor de Noto, Roboto y la versión de oneTBB correspondiente. Los archivos de juego verificados no cambian; esto no anuncia una descarga pública.

## Published

### [`v0.1.1`](versions/pgx-v0.1.1/ue-5.7.4/CHANGELOG.md) — 2026-08-10

Development Preview snapshot for Unreal Engine 5.7.4, including 26 plugins and the PGXDemo sample project. The [GitHub pre-release](https://github.com/platanogames/PGX-Framework/releases/tag/v0.1.1) includes the validated archive.

### [`v0.1.0`](versions/pgx-v0.1.0/ue-5.6/CHANGELOG.md) — 2026-08-09

First source-bearing Development Preview release for Unreal Engine 5.6.
