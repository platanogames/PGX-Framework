# Verification and Compatibility

**What counts as a save check?** In a disposable copy, save a value, close the test process and read that same value in a new process *before* changing it. Then increment it once. A successful build, a file on disk or a save/load in the same process does not prove this round trip. Keep the engine patch, target and snapshot together when reporting a result.

## Evidence for the v0.2.0 runtime

The public selection contains 26 plugins and 48 Unreal modules. For each of Unreal Engine 5.6.1, 5.7.4 and 5.8.4 on Windows, the runtime passed Editor/Shipping builds and 421/421 public automation tests (207 clean and 214 with warnings, no failures or skips). A second editor process read an existing isolated counter before incrementing it; the control save remained byte-identical. The packaged demo was started headlessly. No claim is made for visual rendering, human input, other platforms or other engine patches.

The sample exercises messages, flow, input and persistence. Loading/linking another plugin is not proof of every one of its features. Distribution archives require separate post-pack integrity, runtime smoke and provenance checks.

## What this does not establish

- Visible rendering and interactive device input in all packaged configurations.
- Other operating systems, untested engine patches, arbitrary plugin subsets or stable ABI across the 0.x series.
- A ready-made binary SDK for every consumer solely because Editor and Shipping built successfully.

## Reporting a result

When opening an issue, include:

1. PGX tag or commit;
2. Unreal Engine version and source/launcher distribution;
3. platform, target and configuration;
4. enabled plugin list;
5. clean reproduction steps;
6. expected and observed behavior;
7. a focused log with private paths, credentials and project code removed.

See [Known Issues](../../KNOWN_ISSUES.md) for the current preview limits.
