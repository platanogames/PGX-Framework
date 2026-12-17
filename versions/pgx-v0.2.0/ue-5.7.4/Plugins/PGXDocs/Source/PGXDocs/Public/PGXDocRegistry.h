// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#pragma once

#include "CoreMinimal.h"
#include "PGXDocTypes.h"
#include "PGXDocsConfig.h"
#include "UObject/WeakObjectPtr.h"

/**
 * EN: Metadata for a documentation root directory.
 * ES: Metadata para un directorio raiz de documentacion.
 */
struct PGXDOCS_API FDocRootInfo
{
	/** EN: Absolute filesystem path / ES: Ruta absoluta en filesystem */
	FString Path;

	/** EN: Lowercase ID used as DocId prefix (e.g. "pgxaudio") / ES: ID en minusculas usado como prefijo de DocId (e.g. "pgxaudio") */
	FString ModuleId;

	/** EN: Display name for tree UI (e.g. "PGXAudio") / ES: Nombre para mostrar en el arbol UI (e.g. "PGXAudio") */
	FString DisplayName;

	/** EN: Optional explicit manifest path / ES: Ruta opcional explicita al manifest */
	FString ManifestPath;

	/** EN: Priority order for sorting roots (lower comes first) / ES: Prioridad para ordenar raices */
	int32 Priority = 100;
};

/**
 * EN: Optional per-document metadata extracted from module.manifest.json.
 * ES: Metadata opcional por documento extraida de module.manifest.json.
 */
struct PGXDOCS_API FDocEntryMeta
{
	FString Title;
	TArray<FString> Tags;
	int32 Order = 0;
};

/**
 * EN: Scans documentation roots, builds the navigation tree, and maintains
 *     bidirectional DocId <-> AbsPath mapping. Supports optional manifests.
 *
 * ES: Escanea raices de documentacion, construye el arbol de navegacion,
 *     y mantiene mapeo bidireccional DocId <-> AbsPath. Soporta manifests opcionales.
 */
class PGXDOCS_API FDocRegistry
{
public:
	/**
	 * EN: Initialize the registry — scan all configured roots.
	 * ES: Inicializar el registry — escanear todas las raices configuradas.
	 */
	void Initialize(const UPGXDocsConfig* Config);
	void Initialize(const FPGXDocsConfigSnapshot& InConfigSnapshot);

	/**
	 * EN: Rebuild tree from scratch. Called when roots change or on explicit reload.
	 * ES: Reconstruir arbol desde cero. Llamado cuando cambian raices o en reload explicito.
	 */
	void Rebuild();

	/**
	 * EN: Clear all registered roots, tree nodes, and path mappings.
	 * ES: Limpiar todas las raices, nodos de arbol y mapeos registrados.
	 */
	void Clear();

	/** EN: Register an IPGXDocumentationProvider UObject / ES: Registrar un UObject IPGXDocumentationProvider */
	void RegisterProvider(UObject* Provider);

	/** EN: Unregister an IPGXDocumentationProvider UObject / ES: Desregistrar un UObject IPGXDocumentationProvider */
	void UnregisterProvider(UObject* Provider);

	/** EN: Get the root navigation tree / ES: Obtener el arbol de navegacion raiz */
	const TArray<TSharedPtr<FDocNode>>& GetRootTree() const { return RootNodes; }

	/** EN: Resolve a DocId to absolute file path / ES: Resolver un DocId a ruta absoluta */
	FString ResolveDocId(const FString& DocId) const;

	/** EN: Get DocId from absolute file path / ES: Obtener DocId de ruta absoluta */
	FString GetDocIdForPath(const FString& AbsPath) const;

	/** EN: Get optional manifest metadata for a DocId / ES: Obtener metadata opcional del manifest para un DocId */
	bool TryGetDocMetadata(const FString& DocId, FDocEntryMeta& OutMetadata) const;

	/** EN: Check whether CandidatePath resolves strictly beneath any active doc root / ES: Verificar si CandidatePath reside estrictamente bajo alguna raiz activa */
	bool IsPathUnderAnyRoot(const FString& CandidatePath, FString& OutNormalizedPath, FString* OutError = nullptr) const;

	/** EN: Get all registered DocIds / ES: Obtener todos los DocIds registrados */
	TArray<FString> GetAllDocIds() const;

	/** EN: Reload a specific document by path / ES: Recargar un documento especifico por ruta */
	void ReloadDocument(const FString& AbsPath);

	/** EN: Get number of registered documents / ES: Obtener numero de documentos registrados */
	int32 GetDocCount() const { return DocIdToPath.Num(); }

	/** EN: Get all doc root directory paths (for file watcher) / ES: Obtener todas las rutas de directorios raiz (para file watcher) */
	TArray<FString> GetDocRootPaths() const
	{
		TArray<FString> Paths;
		Paths.Reserve(DocRoots.Num());
		for (const FDocRootInfo& Root : DocRoots)
		{
			Paths.Add(Root.Path);
		}
		return Paths;
	}

private:
	// EN: Add a root if its path is valid and not already registered / ES: Agregar raiz si su ruta es valida y no duplicada
	void AddUniqueDocRoot(FDocRootInfo Candidate, TSet<FString>& SeenPaths, TSet<FString>& SeenModuleIds);

	// EN: Discover manifest roots beneath a plugin Docs directory / ES: Descubrir raices con manifest bajo Docs de un plugin
	void DiscoverRootAndSubManifests(
		const FString& BaseDocsDir,
		const FString& BaseModuleId,
		const FString& BaseDisplayName,
		int32 Priority,
		TSet<FString>& SeenPaths,
		TSet<FString>& SeenModuleIds);

	// EN: Find or create a root FDocNode for a module / ES: Encontrar o crear nodo raiz FDocNode para un modulo
	TSharedPtr<FDocNode> FindOrCreateRootNode(const FDocRootInfo& RootInfo, const FString& OverrideTitle = FString(), int32 OverrideOrder = 0);

	// EN: Scan a single root directory for .md files / ES: Escanear un directorio raiz para archivos .md
	void ScanRoot(const FDocRootInfo& RootInfo);

	// EN: Parse a module.manifest.json file / ES: Parsear un archivo module.manifest.json
	void ParseManifest(const FString& ManifestPath, const FDocRootInfo& RootInfo);

	// EN: Register a bounded Markdown file in both lookup maps / ES: Registrar un Markdown limitado en ambos mapas
	bool TryRegisterDocument(const FString& DocId, const FString& SafeAbsPath);

	// EN: Check if a file should be excluded by config patterns / ES: Verificar si un archivo debe excluirse por patrones de config
	bool ShouldExclude(const FString& FilePath) const;

	// EN: Sort children of all nodes by order then alphabetically / ES: Ordenar hijos de todos los nodos por orden y luego alfabeticamente
	void SortTree(TArray<TSharedPtr<FDocNode>>& Nodes);

	/** EN: All configured root directories with metadata / ES: Todos los directorios raiz configurados con metadata */
	TArray<FDocRootInfo> DocRoots;

	/** EN: DocId -> Absolute path / ES: DocId -> Ruta absoluta */
	TMap<FString, FString> DocIdToPath;

	/** EN: Absolute path -> DocId / ES: Ruta absoluta -> DocId */
	TMap<FString, FString> PathToDocId;

	/** EN: Optional per-DocId manifest metadata / ES: Metadata opcional de manifest por DocId */
	TMap<FString, FDocEntryMeta> DocMetadata;

	/** EN: Root tree nodes / ES: Nodos raiz del arbol */
	TArray<TSharedPtr<FDocNode>> RootNodes;

	/** EN: Aggregate resource accounting for the current rebuild / ES: Contabilidad agregada de recursos del rebuild actual */
	int64 RegisteredMarkdownBytes = 0;
	int32 DiscoveredManifestCount = 0;
	int32 ScannedFilesystemEntryCount = 0;

	/** EN: Registered documentation provider UObjects / ES: UObjects proveedores de documentacion registrados */
	TArray<TWeakObjectPtr<UObject>> RegisteredProviders;

	/** EN: GC-safe weak config reference + value snapshot / ES: Referencia weak segura ante GC + copia por valor */
	TWeakObjectPtr<const UPGXDocsConfig> CachedConfig;
	FPGXDocsConfigSnapshot ConfigSnapshot;
};
