// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "Wizards/FPGXCodeGenerator.h"
#include "PGXEditorToolsEditor.h"

// EN: Code generator implementation
// ES: Implementacion del generador de codigo

bool FPGXCodeGenerator::GenerateObjectDACategory(const FString& CategoryName, const FString& OutputPath)
{
	UE_LOG(LogPGXEditorTools, Warning,
		TEXT("FPGXCodeGenerator::GenerateObjectDACategory(%s, %s) is not implemented in this release."),
		*CategoryName, *OutputPath);
	return false;
}

bool FPGXCodeGenerator::GenerateConfigDA(const FString& ConfigName, const FString& OutputPath)
{
	UE_LOG(LogPGXEditorTools, Warning,
		TEXT("FPGXCodeGenerator::GenerateConfigDA(%s, %s) is not implemented in this release."),
		*ConfigName, *OutputPath);
	return false;
}
