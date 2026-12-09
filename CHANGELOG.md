# Release history

This root index tracks the version catalog. Detailed notes remain inside each version snapshot.

## Unreleased / En desarrollo

**Development update · Avance de desarrollo · 2026-12-08.** The candidate has completed Windows validation; it is not a new download. La candidata está verificada en Windows; estos cambios **no** forman parte del ZIP publicado de `v0.1.1`.

### Avances de desarrollo

- **Guías de plugins con diagramas.** Las [26 guías EN/ES](development-reference/docs/plugins/catalog.es.md) integran sus mapas de módulos y dependencias, las fuentes Mermaid y tres recorridos: reglas de GameFlow, persistencia de Save y el contador de la demo. La ficha de GameFlow distingue pasar el filtro sin regla de origen de aceptar la transición completa. Documentación para programar con o sin asistente de IA; no modifica el ZIP v0.1.1.
- **Guardado y flujo.** En la candidata, PGXDemo separa las partidas de prueba de las del jugador, incluso cuando la partida ya ocupa el único slot disponible. Si se rechaza una escritura, el contador y el estado de la demo vuelven juntos al punto anterior.
- **Herramientas de Unreal.** El visor de documentación incluye su capítulo de bienvenida. Las pruebas liberan los mundos temporales que crean; el ejemplo de GameFlow se comprueba con reglas propias en vez de cambiar las del proyecto.
- **Sistemas reutilizables.** Se ha afinado la resolución de subsistemas configurados, la coordinación de carga y estados, los intercambios de inventario y la selección de objetivos en coordenadas grandes. Crafting incorpora una biblioteca para Blueprints.
- **Distribución.** Se comprueba la procedencia del mapa y sus seis recursos. La exportación conserva sus binarios e incluye en el `NOTICE` público la nota sobre la modificación local de MD4C.

**Verificación de esta candidata (Win64):** los 26 plugins públicos compilaron en Editor y Shipping en UE **5.6.1, 5.7.4 y 5.8.4**. Pasaron 421/421 pruebas públicas en cada motor, con avisos y sin fallos ni omisiones. Un segundo proceso del Editor leyó el contador antes de incrementarlo; la partida de control se mantuvo intacta. Las tres demos Shipping se empaquetaron y arrancaron sin ventana; no se comprobaron imagen ni controles interactivos en los paquetes. En la candidata con los diagramas pasaron 93/93 pruebas de scripts y se verificó la exportación pública de 1.624 archivos.

### Development updates

- **Plugin guides with diagrams.** All [26 EN/ES guides](development-reference/docs/plugins/catalog.md) embed their module and dependency maps and link the Mermaid sources. Three walkthroughs cover GameFlow rules, Save persistence and the sample counter. GameFlow now distinguishes a missing source-state rule from acceptance of the overall transition. Developer documentation, with or without a coding assistant; no change to the v0.1.1 ZIP.
- **Saving and game flow.** In the candidate, PGXDemo keeps test saves separate from player saves, even when the player already occupies the only available slot. If a write is rejected, the counter and the demo’s flow state both return to their previous values.
- **Unreal tooling.** The documentation viewer includes its welcome chapter. Tests release the temporary worlds they create; the GameFlow example uses its own test rules instead of changing the project’s rules.
- **Reusable systems.** Changes cover configured subsystem resolution, coordination between loading and game flow, inventory exchanges, and target selection at large world coordinates. Crafting gains a Blueprint library.
- **Distribution.** The sample map and its six configuration assets have provenance checks. The export preserves the binary assets and includes the note about the local MD4C change in the public `NOTICE`.

**Verification of this candidate (Win64):** the 26 public plugins built for Editor and Shipping on UE **5.6.1, 5.7.4 and 5.8.4**. All 421 public automation tests passed on each engine, with warnings but no failures or skipped tests. A second editor process read the saved counter before incrementing it; the control save was unchanged. All three Shipping demos were packaged and started headlessly. Visual rendering and player controls in the packages were not tested. On the candidate with integrated diagrams all 93 script tests passed; the 1,624-file public export was verified.

## v0.2.0 Development Preview — prepared / preparada

One source release, three exact engine patches. One source package covers all three; a runnable demo is a separate artifact and is not listed until verified on the GitHub Release. **95/95** release-tool tests passed; the sanitized export contains **1,627** files. [Full notes](versions/pgx-v0.2.0/ue-5.7.4/docs/releasing/v0.2.0.md).

Una sola entrega de fuentes para UE 5.6.1, 5.7.4 y 5.8.4. Las demos ejecutables son descargas separadas: no se anuncian antes de comprobarlas en la publicación. [Notas completas en español](versions/pgx-v0.2.0/ue-5.7.4/docs/releasing/v0.2.0.es.md).

**Windows demo prerequisite / Requisito de la demo Windows (UE 5.6.1).** On three clean Windows installations the candidate launcher requested the Microsoft Visual C++ 2015–2022 Redistributable (x64); the Shipping process did not start without it. The prepared x64 installer is signed by Microsoft. This is not a new public download or an Unreal Editor installation.

En tres Windows limpios, el lanzador de la candidata pidió el redistribuible Visual C++ x64; el juego no arrancó sin él. El instalador x64 preparado es el oficial de Microsoft. El arranque tras instalarlo no se da por verificado y v0.1.1 sigue siendo la descarga pública comprobada.

## Published

### [`v0.1.1`](versions/pgx-v0.1.1/ue-5.7.4/CHANGELOG.md) — 2026-08-10

Development Preview snapshot for Unreal Engine 5.7.4, including 26 plugins and the PGXDemo sample project. The [GitHub pre-release](https://github.com/platanogames/PGX-Framework/releases/tag/v0.1.1) includes the validated archive.

### [`v0.1.0`](versions/pgx-v0.1.0/ue-5.6/CHANGELOG.md) — 2026-08-09

First source-bearing Development Preview release for Unreal Engine 5.6.
