# Welcome to PGX Documentation Viewer

Welcome to the **PGX Documentation Viewer** — your in-editor documentation browser for the PGX Framework.

## Features

| Feature | Status |
|---------|--------|
| Markdown rendering | Active |
| Tables support | Active |
| Code blocks | Active |
| Search | Active |
| Live reload | Active |
| Cross-references | Active |
| Validation | Active |

## Quick Start

1. Browse the **tree view** on the left to navigate documentation
2. Use the **search bar** at the top to find specific topics
3. Click on any document to view it in the content panel
4. Use **[[Doc:...]]** syntax in your .md files for cross-references

## Cross-Reference Examples

- Link to another doc: `[[Doc:docs/overview]]`
- Link to a C++ class: `[[Class:UPGXGameFlowSubsystem]]`
- Link to a Blueprint: `[[BP:/Game/PGX/BP_Example]]`

## Code Example

```cpp
// EN: Get the PGX GameFlow subsystem
// ES: Obtener el subsistema PGX GameFlow
if (const UPGXGameFlowSubsystem* Flow = GetGameInstance()->GetSubsystem<UPGXGameFlowSubsystem>())
{
    const FGameplayTag Current = Flow->GetCurrentFlowTag(EPGXFlowChannel::Global);
    // Inspect Current; transitions must respect the rules authored for this project.
}
```

## Configuration

Configure the viewer via:
- **Project Settings** > PGX > Docs (basic toggles)
- **Config DataAsset** (rich configuration — create via Content Browser > PGX Framework > Documentation)

---

For supported engines and targets, use the release notes for your PGX snapshot.
