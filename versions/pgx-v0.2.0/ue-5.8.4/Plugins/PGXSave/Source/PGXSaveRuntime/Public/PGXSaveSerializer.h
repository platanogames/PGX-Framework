// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#pragma once

#include "CoreMinimal.h"
#include "UObject/NoExportTypes.h"
#include "GameplayTagContainer.h"
#include "PGXSaveTypes.h"
#include "PGXSaveSerializer.generated.h"

class UPGXSaveGame;
class UPGXSaveConfig;

/**
 * EN: Static utility class for save data serialization, bounded compression, and integrity.
 *     Converts between UPGXSaveGame objects and raw/container byte arrays.
 *     Handles bounded zlib compression, class validation, and CRC32 checksum generation/validation.
 *     Also resolves confined file paths based on save mode and context configuration.
 *
 * ES: Clase utilitaria estatica para serializacion, compresion acotada e integridad de guardado.
 *     Convierte entre objetos UPGXSaveGame y arrays de bytes crudos/contenedor.
 *     Maneja compresion zlib acotada, validacion de clase y checksum CRC32.
 */
UCLASS()
class PGXSAVERUNTIME_API UPGXSaveSerializer : public UObject
{
	GENERATED_BODY()

public:
	/** EN: Maximum readable / compressed / decompressed save payload size (64 MiB) / ES: Limite maximo de payload (64 MiB) */
	static constexpr int32 MaxSavePayloadBytes = 64 * 1024 * 1024;
	static constexpr int32 MaxCompressionExpansionRatio = 128;
	static constexpr int32 SmallCompressionBypassBytes = 65536;

	// ========================================================================
	// EN: Validation helpers
	// ES: Helpers de validacion
	// ========================================================================

	/** EN: Strictly verify candidate class is non-null, concrete, non-abstract, and derives from UPGXSaveGame (and USaveGame) / ES: Validar estrictamente clase SaveGame */
	static bool IsValidSaveGameClass(const UClass* CandidateClass);

	/** EN: Strictly validate slot name (rejects empty, traversal, invalid path chars, reserved device names) / ES: Validar nombre de slot */
	static bool IsValidSlotName(const FString& SlotName, FString* OutReason = nullptr);

	// ========================================================================
	// EN: Serialization (SaveGame <-> bytes)
	// ES: Serializacion (SaveGame <-> bytes)
	// ========================================================================

	/**
	 * EN: Serialize a SaveGame object to raw UE memory bytes.
	 * ES: Serializar un objeto SaveGame a bytes crudos de UE.
	 */
	static bool SerializeToMemory(UPGXSaveGame* SaveGame, TArray<uint8>& OutBytes);

	/**
	 * EN: Serialize a SaveGame object into a bounded, class-tagged storage container (optional zlib).
	 * ES: Serializar un objeto SaveGame en un contenedor acotado con clase embebida (zlib opcional).
	 */
	static bool SerializeForStorage(UPGXSaveGame* SaveGame, bool bCompress, TArray<uint8>& OutBytes, FString* OutError = nullptr);

	/**
	 * EN: Deserialize a raw or container byte array back into a SaveGame object.
	 * ES: Deserializar un array de bytes crudos o contenedor de vuelta a un objeto SaveGame.
	 */
	static UPGXSaveGame* DeserializeFromMemory(const TArray<uint8>& Bytes);

	/**
	 * EN: Deserialize bytes validating expected concrete SaveGameClass (and optional DomainTag) before instantiation.
	 * ES: Deserializar bytes validando la clase SaveGameClass esperada (y DomainTag opcional) antes de instanciar.
	 */
	static UPGXSaveGame* DeserializeFromMemory(
		const TArray<uint8>& Bytes,
		TSubclassOf<UPGXSaveGame> ExpectedClass,
		FGameplayTag ExpectedDomainTag = FGameplayTag(),
		FString* OutFailureReason = nullptr);

	// ========================================================================
	// EN: Compression (optional zlib)
	// ES: Compresion (zlib opcional)
	// ========================================================================

	/**
	 * EN: Compress a byte array using zlib. Prepends uncompressed size header (4 bytes).
	 * ES: Comprimir un array de bytes usando zlib. Antepone header de tamano sin comprimir (4 bytes).
	 *
	 * @param InBytes   EN: Uncompressed data / ES: Datos sin comprimir
	 * @param OutBytes  EN: Compressed output / ES: Salida comprimida
	 * @return          EN: True if compression succeeded / ES: True si la compresion fue exitosa
	 */
	static bool Compress(const TArray<uint8>& InBytes, TArray<uint8>& OutBytes);

	/**
	 * EN: Decompress a previously compressed byte array.
	 * ES: Descomprimir un array de bytes previamente comprimido.
	 *
	 * @param InBytes   EN: Compressed data (with size header) / ES: Datos comprimidos (con header de tamano)
	 * @param OutBytes  EN: Decompressed output / ES: Salida descomprimida
	 * @return          EN: True if decompression succeeded / ES: True si la descompresion fue exitosa
	 */
	static bool Decompress(const TArray<uint8>& InBytes, TArray<uint8>& OutBytes);

	// ========================================================================
	// EN: Integrity (CRC32 checksum)
	// ES: Integridad (checksum CRC32)
	// ========================================================================

	/**
	 * EN: Generate a CRC32 checksum string from raw byte data.
	 * ES: Generar un string de checksum CRC32 desde datos de bytes crudos.
	 */
	static FString GenerateChecksum(const TArray<uint8>& Data);

	/**
	 * EN: Validate that a byte array matches the expected checksum.
	 * ES: Validar que un array de bytes coincida con el checksum esperado.
	 */
	static bool ValidateChecksum(const TArray<uint8>& Data, const FString& ExpectedChecksum);

	// ========================================================================
	// EN: Path resolution (mode-aware)
	// ES: Resolucion de paths (consciente del modo)
	// ========================================================================

	/**
	 * EN: Resolve the full file path for a domain save file.
	 *     Path depends on SaveMode:
	 *       SingleSlot:   {Base}/{Context}/{Domain}.sav
	 *       MultiSlot:    {Base}/{Context}/{SlotName}/{Domain}.sav
	 *       SessionBased: {Base}/{Context}/{SlotName}/{Domain}.sav
	 *
	 * ES: Resolver el path completo de archivo para un archivo de guardado de dominio.
	 *     El path depende del SaveMode:
	 *       SingleSlot:   {Base}/{Context}/{Domain}.sav
	 *       MultiSlot:    {Base}/{Context}/{SlotName}/{Domain}.sav
	 *       SessionBased: {Base}/{Context}/{SlotName}/{Domain}.sav
	 *
	 * @param Config       EN: The SaveConfig DA / ES: El DA de SaveConfig
	 * @param BasePath     EN: Provider base directory / ES: Directorio base del provider
	 * @param SlotName     EN: Slot name (ignored for SingleSlot) / ES: Nombre del slot (ignorado para SingleSlot)
	 * @param DomainTag    EN: Domain identifier / ES: Identificador de dominio
	 * @return             EN: Full absolute file path / ES: Path absoluto completo del archivo
	 */
	static FString ResolveContextDirectory(const UPGXSaveConfig* Config, const FString& BasePath,
		const FString& IsolationSubdir = TEXT(""));

	static FString ResolveSavePath(const UPGXSaveConfig* Config, const FString& BasePath,
		const FString& SlotName, FGameplayTag DomainTag);

	static FString ResolveSavePathScoped(const UPGXSaveConfig* Config, const FString& BasePath,
		const FString& IsolationSubdir, const FString& SlotName, FGameplayTag DomainTag);

	/**
	 * EN: Resolve the path for the master index file of a context.
	 * ES: Resolver el path para el archivo de indice maestro de un contexto.
	 */
	static FString ResolveIndexPath(const UPGXSaveConfig* Config, const FString& BasePath,
		const FString& IsolationSubdir = TEXT(""));

	/**
	 * EN: Resolve the directory path for a specific slot.
	 * ES: Resolver el path de directorio para un slot especifico.
	 */
	static FString ResolveSlotDirectory(const UPGXSaveConfig* Config, const FString& BasePath,
		const FString& SlotName, const FString& IsolationSubdir = TEXT(""));

	/**
	 * EN: Generate a collision-free UTC session slot name using timestamp + monotonic counter.
	 * ES: Generar un nombre de slot de sesion UTC libre de colisiones usando timestamp + contador monotonico.
	 */
	static FString GenerateSessionSlotName();
};
