# Release history

This root index tracks the version catalog. Detailed notes remain inside each version snapshot.

## Unreleased / En desarrollo

**Development update · Avance de desarrollo · 2026-12-08.** The candidate has completed Windows validation; it is not a new download. La candidata está verificada en Windows; estos cambios **no** forman parte del ZIP publicado de `v0.1.1`.

### Avances de desarrollo

- **Guardado y flujo.** En la candidata, PGXDemo separa las partidas de prueba de las del jugador, incluso cuando la partida ya ocupa el único slot disponible. Si se rechaza una escritura, el contador y el estado de la demo vuelven juntos al punto anterior.
- **Herramientas de Unreal.** El visor de documentación incluye su capítulo de bienvenida. Las pruebas liberan los mundos temporales que crean; el ejemplo de GameFlow se comprueba con reglas propias en vez de cambiar las del proyecto.
- **Sistemas reutilizables.** Se ha afinado la resolución de subsistemas configurados, la coordinación de carga y estados, los intercambios de inventario y la selección de objetivos en coordenadas grandes. Crafting incorpora una biblioteca para Blueprints.
- **Distribución.** Se comprueba la procedencia del mapa y sus seis recursos. La exportación conserva sus binarios e incluye en el `NOTICE` público la nota sobre la modificación local de MD4C.

**Verificación de esta candidata (Win64):** los 26 plugins públicos compilaron en Editor y Shipping en UE **5.6.1, 5.7.4 y 5.8.4**. Pasaron 421/421 pruebas públicas en cada motor, con avisos y sin fallos ni omisiones. Un segundo proceso del Editor leyó el contador antes de incrementarlo; la partida de control se mantuvo intacta. Las tres demos Shipping se empaquetaron y arrancaron sin ventana; no se comprobaron imagen ni controles interactivos en los paquetes. También pasaron las 69 pruebas de scripts y se verificó la exportación pública.

### Development updates

- **Saving and game flow.** In the candidate, PGXDemo keeps test saves separate from player saves, even when the player already occupies the only available slot. If a write is rejected, the counter and the demo’s flow state both return to their previous values.
- **Unreal tooling.** The documentation viewer includes its welcome chapter. Tests release the temporary worlds they create; the GameFlow example uses its own test rules instead of changing the project’s rules.
- **Reusable systems.** Changes cover configured subsystem resolution, coordination between loading and game flow, inventory exchanges, and target selection at large world coordinates. Crafting gains a Blueprint library.
- **Distribution.** The sample map and its six configuration assets have provenance checks. The export preserves the binary assets and includes the note about the local MD4C change in the public `NOTICE`.

**Verification of this candidate (Win64):** the 26 public plugins built for Editor and Shipping on UE **5.6.1, 5.7.4 and 5.8.4**. All 421 public automation tests passed on each engine, with warnings but no failures or skipped tests. A second editor process read the saved counter before incrementing it; the control save was unchanged. All three Shipping demos were packaged and started headlessly. Visual rendering and player controls in the packages were not tested. All 69 script tests and the public export check also passed.

## Published

### [`v0.1.1`](versions/pgx-v0.1.1/ue-5.7.4/CHANGELOG.md) — 2026-08-10

Development Preview snapshot for Unreal Engine 5.7.4, including 26 plugins and the PGXDemo sample project. The [GitHub pre-release](https://github.com/platanogames/PGX-Framework/releases/tag/v0.1.1) includes the validated archive.

### [`v0.1.0`](versions/pgx-v0.1.0/ue-5.6/CHANGELOG.md) — 2026-08-09

First source-bearing Development Preview release for Unreal Engine 5.6.
