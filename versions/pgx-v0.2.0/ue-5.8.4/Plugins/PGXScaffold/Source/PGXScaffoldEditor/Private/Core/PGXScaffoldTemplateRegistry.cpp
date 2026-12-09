// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "Core/PGXScaffoldTemplateRegistry.h"
#include "PGXScaffoldEditor.h"
#include "Logging/PGXLogMacros.h"

TUniquePtr<FPGXScaffoldTemplateRegistry> FPGXScaffoldTemplateRegistry::Instance;

FPGXScaffoldTemplateRegistry& FPGXScaffoldTemplateRegistry::Get()
{
	if (!Instance.IsValid())
	{
		Instance = MakeUnique<FPGXScaffoldTemplateRegistry>();
	}
	return *Instance;
}

void FPGXScaffoldTemplateRegistry::Shutdown()
{
	if (Instance.IsValid())
	{
		Instance->Reset();
		Instance.Reset();
	}
}

void FPGXScaffoldTemplateRegistry::Reset()
{
	Templates.Reset();
	StoredTemplates.Reset();
}

void FPGXScaffoldTemplateRegistry::RegisterTemplate(const FPGXScaffoldTemplate& Template)
{
	if (Template.TemplateId.IsNone())
	{
		PGX_LOG_WARNING(LogPGXScaffold, TEXT("FPGXScaffoldTemplateRegistry: Ignoring template with empty TemplateId"));
		return;
	}

	// EN: Prevent duplicate registrations / ES: Prevenir registros duplicados
	for (const TSharedPtr<FPGXScaffoldTemplate>& Existing : StoredTemplates)
	{
		if (Existing.IsValid() && Existing->TemplateId == Template.TemplateId)
		{
			PGX_LOG_WARNING(LogPGXScaffold, TEXT("FPGXScaffoldTemplateRegistry: Template '%s' already registered, skipping"),
				*Template.TemplateId.ToString());
			return;
		}
	}

	TSharedPtr<FPGXScaffoldTemplate> Entry = MakeShared<FPGXScaffoldTemplate>(Template);
	StoredTemplates.Add(Entry);
	Templates.Add(Template);
	PGX_LOG_INFO(LogPGXScaffold, TEXT("FPGXScaffoldTemplateRegistry: Registered template '%s' (%d items)"),
		*Template.TemplateId.ToString(), Template.Items.Num());
}

const FPGXScaffoldTemplate* FPGXScaffoldTemplateRegistry::FindTemplate(FName TemplateId) const
{
	for (const TSharedPtr<FPGXScaffoldTemplate>& Template : StoredTemplates)
	{
		if (Template.IsValid() && Template->TemplateId == TemplateId)
		{
			return Template.Get();
		}
	}
	return nullptr;
}

TSharedPtr<const FPGXScaffoldTemplate> FPGXScaffoldTemplateRegistry::FindTemplateShared(FName TemplateId) const
{
	for (const TSharedPtr<FPGXScaffoldTemplate>& Template : StoredTemplates)
	{
		if (Template.IsValid() && Template->TemplateId == TemplateId)
		{
			return Template;
		}
	}
	return nullptr;
}

TArray<FName> FPGXScaffoldTemplateRegistry::GetCategories() const
{
	TArray<FName> Categories;
	for (const TSharedPtr<FPGXScaffoldTemplate>& Template : StoredTemplates)
	{
		if (Template.IsValid())
		{
			Categories.AddUnique(Template->Category);
		}
	}
	return Categories;
}

TArray<const FPGXScaffoldTemplate*> FPGXScaffoldTemplateRegistry::GetTemplatesByCategory(FName Category) const
{
	TArray<const FPGXScaffoldTemplate*> Result;
	for (const TSharedPtr<FPGXScaffoldTemplate>& Template : StoredTemplates)
	{
		if (Template.IsValid() && Template->Category == Category)
		{
			Result.Add(Template.Get());
		}
	}
	return Result;
}
