# Release history

This root index tracks the version catalog. Detailed notes remain inside each version snapshot.

## Unreleased / En desarrollo

**Development update · Avance de desarrollo · 2026-12-08.** These changes are under validation, not a new download. Estos cambios están en validación y **no** forman parte del ZIP publicado de `v0.1.1`.

### Avances de desarrollo

- **Guardado y flujo.** En la candidata, PGXDemo separa las partidas de prueba de las del jugador, incluso cuando la partida ya ocupa el único slot disponible. Si se rechaza una escritura, el contador y el estado de la demo vuelven juntos al punto anterior.
- **Herramientas de Unreal.** El visor de documentación incluye su capítulo de bienvenida. Las pruebas liberan los mundos temporales que crean; el ejemplo de GameFlow se comprueba con reglas propias en vez de cambiar las del proyecto.
- **Sistemas reutilizables.** Se ha afinado la resolución de subsistemas configurados, la coordinación de carga y estados, los intercambios de inventario y la selección de objetivos en coordenadas grandes. Crafting incorpora una biblioteca para Blueprints.
- **Distribución.** Se comprueba la procedencia del mapa y sus seis recursos. La exportación conserva sus binarios e incluye en el `NOTICE` público la nota sobre la modificación local de MD4C.

**Evidencia a esta fecha:** pasaron las comprobaciones focalizadas en UE 5.6.1 (Windows), incluida la lectura del contador en un segundo proceso del Editor. También pasaron 69 pruebas de scripts y la comprobación de la exportación. No se anuncia compatibilidad adicional ni una nueva versión antes de cerrar las pruebas Win64 sobre la misma candidata.

### Development updates

- **Saving and game flow.** In the candidate, PGXDemo keeps test saves separate from player saves, even when the player already occupies the only available slot. If a write is rejected, the counter and the demo’s flow state both return to their previous values.
- **Unreal tooling.** The documentation viewer includes its welcome chapter. Tests release the temporary worlds they create; the GameFlow example uses its own test rules instead of changing the project’s rules.
- **Reusable systems.** Changes cover configured subsystem resolution, coordination between loading and game flow, inventory exchanges, and target selection at large world coordinates. Crafting gains a Blueprint library.
- **Distribution.** The sample map and its six configuration assets have provenance checks. The export preserves the binary assets and includes the note about the local MD4C change in the public `NOTICE`.

**Evidence as of this update:** focused tests passed on UE 5.6.1 (Windows), including reading the counter in a second editor process. The 69 script tests and the public export check also passed. No additional engine support or new release is announced ahead of Win64 verification of the same candidate.

## Published

### [`v0.1.1`](versions/pgx-v0.1.1/ue-5.7.4/CHANGELOG.md) — 2026-08-10

Development Preview snapshot for Unreal Engine 5.7.4, including 26 plugins and the PGXDemo sample project. The [GitHub pre-release](https://github.com/platanogames/PGX-Framework/releases/tag/v0.1.1) includes the validated archive.

### [`v0.1.0`](versions/pgx-v0.1.0/ue-5.6/CHANGELOG.md) — 2026-08-09

First source-bearing Development Preview release for Unreal Engine 5.6.
