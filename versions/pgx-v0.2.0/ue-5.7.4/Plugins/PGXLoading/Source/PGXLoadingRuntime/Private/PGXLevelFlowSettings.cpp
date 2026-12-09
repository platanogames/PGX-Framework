// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "PGXLevelFlowSettings.h"
#include "Observability/PGXCoreObservability.h"

FPGXJsonValue UPGXLevelFlowSettings::ToJson() const
{
	return PGXCoreObservability::MakeJsonEnvelope(this, GetSchemaVersion());
}

FPGXValidationResult UPGXLevelFlowSettings::FromJson(const FPGXJsonValue& Json)
{
	return PGXCoreObservability::ValidateJsonEnvelope(Json);
}

FName UPGXLevelFlowSettings::GetSchemaVersion() const
{
	return FName(TEXT("1.0"));
}

FPGXSchemaDescriptor UPGXLevelFlowSettings::GetSchemaDescriptor() const
{
	return PGXCoreObservability::MakeSchemaDescriptor(this, GetSchemaVersion());
}
