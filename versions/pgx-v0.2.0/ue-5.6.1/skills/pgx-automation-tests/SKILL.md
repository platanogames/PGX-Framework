---
name: pgx-automation-tests
description: Author and execute safe, isolated Unreal Engine C++ automation tests for PGX plugins without leaking standalone worlds or touching player save slots.
---

# Workflow: Write and Run PGX Automation Tests

Use this workflow when running existing PGX tests or writing new regression tests for PGX plugins and game integrations.

## 1. Find the Exact Test Prefix

1. Look up `automation_test_prefixes` and `automation_test_count` in `ai/manifest.json` or Section 7 ("Verification & Tests") of `ai/plugins/<Plugin>.md`.
2. Never guess a test prefix; if a plugin currently has `0` dedicated automation tests, verify whether its coverage lives in `PGXCore` or `PGXSimHarness`, or add a new test suite under `PGX.<Plugin>.*`.

## 2. Run Tests Headless on Windows

Replace `<UE_ROOT>` and `<PROJECT>` (for example `Samples/PGXDemo/PGXDemo.uproject`):

```powershell
& "<UE_ROOT>\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "<PROJECT>" `
  -ExecCmds="Automation RunTests PGX.Core; Quit" `
  -unattended -nop4 -NullRHI -nosplash -stdout -FullStdOutLogOutput
```

- Run one Unreal Editor process at a time against a given project directory to avoid DDC, lock, or saved-directory contention.
- For two-session persistence checks on `PGXDemo`, follow the exact `-PGXDemoProofId=<32-hex-GUID>` + `-PGXDemoProofWrite` / `-PGXDemoProofRead` protocol in `Samples/PGXDemo/README.md`.

## 3. Mandatory Test Authoring Safety Rules

1. **Wrap test code in `#if WITH_DEV_AUTOMATION_TESTS`** so Shipping targets never compile test fixtures or helpers.
2. **Release every standalone world you create:** when a test allocates a standalone `UWorld` (outside PIE), wrap it with `FScopedStandaloneWorldCleanup` from `Plugins/PGXCore/Source/PGXCoreRuntime/Public/Testing/PGXStandaloneWorldCleanup.h` (or equivalent deterministic teardown) and assert that the world context is released. Leaked standalone worlds can pass individually and then abort Unreal Editor when a later test loads a map.
3. **Never touch real player save slots:** save/load tests must inject an isolated temporary save directory or dedicated test slot name (for example `SaveGames/PGXDemo/Automation` or a per-run GUID slot), restore original settings on teardown, and delete only test-owned artifacts.
4. **Stay NullRHI / headless safe:** never assume a valid viewport, window handle, or initialized Slate renderer inside headless tests unless explicitly gated.
5. **Avoid assigning invalid transforms to Unreal actors:** when testing NaN/Inf coordinate rejection (for example in `PGXInteraction` or `PGXInputBuffer`), exercise the PGX validation/filtering API directly with non-finite values rather than feeding `NaN` into `AActor::SetActorLocation` (which triggers engine ensure/check failures).
6. **Keep tests self-contained:** build explicit local rules/configs (for example local `UPGXFlowRulesConfig` state rules) instead of relying on global project state.

## 4. Report Results Honestly

Always distinguish:
- clean Editor vs Game vs Shipping builds;
- Editor Automation vs Game Automation vs packaged runtime checks;
- exact Unreal Engine version and platform tested.
