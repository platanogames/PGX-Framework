// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#pragma once

#include "CoreMinimal.h"
#include "PGXTutorialTypes.h"
#include "Tutorials/PGXOnboardingTutorials.h"
#include "Tutorials/PGXSystemTutorials.h"
#include "Style/PGXVisualTokens.h"

/**
 * EN: Canonical catalog entry for every onboarding and system tutorial.
 *     Single source of truth for Hub cards, step counts, console aliases, and generator dispatch.
 * ES: Entrada canonica del catalogo para cada tutorial de onboarding y sistema.
 *     Fuente unica de verdad para cards del Hub, conteo de pasos, aliases de consola y despacho.
 */
struct FPGXTutorialCatalogEntry
{
	const TCHAR* Id;
	const TCHAR* ConsoleCommand;
	const TCHAR* ConsoleHelp;
	const TCHAR* TitleEN;
	const TCHAR* TitleES;
	const TCHAR* DescEN;
	const TCHAR* DescES;
	FLinearColor Color;
	EPGXTutorialAgentType AgentType;
	const TCHAR* RequiredRuntimeModule;
	TArray<FPGXTutorialStep> (*Generator)(EPGXTutorialLanguage);
};

namespace PGX::Tutorials::Catalog
{
	inline const TArray<FPGXTutorialCatalogEntry>& GetAllEntries()
	{
		static const TArray<FPGXTutorialCatalogEntry> Entries = {
			// ─── Onboarding (T1-T5) ───
			{ TEXT("T1"), TEXT("pgx.tutorials.hub.t1"), TEXT("Hub alias for T1: What is PGX?"),
			  TEXT("What is PGX?"), TEXT("\u00bfQu\u00e9 es PGX?"),
			  TEXT("Complete tour of every PGX editor tool"), TEXT("Tour completo de cada herramienta del editor PGX"),
			  PGX::Semantic::Info, EPGXTutorialAgentType::Guide, nullptr,
			  &PGXOnboardingTutorials::GetT1_WhatIsPGX },

			{ TEXT("T2"), TEXT("pgx.tutorials.hub.t2"), TEXT("Hub alias for T2: Zero-Config Game Loop"),
			  TEXT("Zero-Config Game Loop"), TEXT("Game Loop Sin C\u00f3digo"),
			  TEXT("Set up a full game loop with 3 DataAssets"), TEXT("Configura un game loop completo con 3 DataAssets"),
			  PGX::System::GameFlow, EPGXTutorialAgentType::Constructor, TEXT("PGXGameFlowRuntime"),
			  &PGXOnboardingTutorials::GetT2_ZeroConfigGameLoop },

			{ TEXT("T3"), TEXT("pgx.tutorials.hub.t3"), TEXT("Hub alias for T3: Data-Driven Workflow"),
			  TEXT("Data-Driven Workflow"), TEXT("Flujo Data-Driven"),
			  TEXT("How everything in PGX is configured via DataAssets"), TEXT("C\u00f3mo todo en PGX se configura v\u00eda DataAssets"),
			  PGX::System::Construction, EPGXTutorialAgentType::Constructor, TEXT("PGXCoreRuntime"),
			  &PGXOnboardingTutorials::GetT3_DataDrivenWorkflow },

			{ TEXT("T4"), TEXT("pgx.tutorials.hub.t4"), TEXT("Hub alias for T4: Full Observability"),
			  TEXT("Full Observability"), TEXT("Observabilidad Total"),
			  TEXT("Monitor every system in real time"), TEXT("Monitoriza cada sistema en tiempo real"),
			  PGX::System::Log, EPGXTutorialAgentType::Guide, nullptr,
			  &PGXOnboardingTutorials::GetT4_FullObservability },

			{ TEXT("T5"), TEXT("pgx.tutorials.hub.t5"), TEXT("Hub alias for T5: Decoupled Architecture"),
			  TEXT("Decoupled Architecture"), TEXT("Arquitectura Desacoplada"),
			  TEXT("How systems communicate without dependencies"), TEXT("C\u00f3mo los sistemas se comunican sin dependencias"),
			  PGX::System::Message, EPGXTutorialAgentType::Guide, nullptr,
			  &PGXOnboardingTutorials::GetT5_DecoupledArchitecture },

			// ─── Systems (S1-S15) ───
			{ TEXT("S1"), TEXT("pgx.tutorials.hub.profile"), TEXT("Hub alias for S1: Profile System"),
			  TEXT("Profile System"), TEXT("Sistema Profile"),
			  TEXT("Project constitution, platforms, budgets"), TEXT("Constituci\u00f3n del proyecto, plataformas, budgets"),
			  PGX::System::Profile, EPGXTutorialAgentType::Constructor, TEXT("PGXCoreRuntime"),
			  &PGXSystemTutorials::GetS1_Profile },

			{ TEXT("S2"), TEXT("pgx.tutorials.hub.gameflow"), TEXT("Hub alias for S2: GameFlow System"),
			  TEXT("GameFlow System"), TEXT("Sistema GameFlow"),
			  TEXT("Game states, transitions, history"), TEXT("Estados de juego, transiciones, historial"),
			  PGX::System::GameFlow, EPGXTutorialAgentType::Constructor, TEXT("PGXGameFlowRuntime"),
			  &PGXSystemTutorials::GetS2_GameFlow },

			{ TEXT("S3"), TEXT("pgx.tutorials.hub.save"), TEXT("Hub alias for S3: Save System"),
			  TEXT("Save System"), TEXT("Sistema Save"),
			  TEXT("Persistence, slots, domains, auto-save"), TEXT("Persistencia, slots, dominios, auto-guardado"),
			  PGX::System::Save, EPGXTutorialAgentType::Constructor, TEXT("PGXSaveRuntime"),
			  &PGXSystemTutorials::GetS3_Save },

			{ TEXT("S4"), TEXT("pgx.tutorials.hub.pso"), TEXT("Hub alias for S4: PSO System"),
			  TEXT("PSO System"), TEXT("Sistema PSO"),
			  TEXT("Pipeline State Objects, precache, recording"), TEXT("Pipeline State Objects, precache, recording"),
			  PGX::System::PSO, EPGXTutorialAgentType::Constructor, TEXT("PGXPSORuntime"),
			  &PGXSystemTutorials::GetS4_PSO },

			{ TEXT("S5"), TEXT("pgx.tutorials.hub.loading"), TEXT("Hub alias for S5: Loading System"),
			  TEXT("Loading System"), TEXT("Sistema Loading"),
			  TEXT("Loading screens, strategies, progress"), TEXT("Pantallas de carga, estrategias, progreso"),
			  PGX::System::Loading, EPGXTutorialAgentType::Constructor, TEXT("PGXLoadingRuntime"),
			  &PGXSystemTutorials::GetS5_Loading },

			{ TEXT("S6"), TEXT("pgx.tutorials.hub.levelflow"), TEXT("Hub alias for S6: LevelFlow System"),
			  TEXT("LevelFlow System"), TEXT("Sistema LevelFlow"),
			  TEXT("Level management, streaming, transitions"), TEXT("Gesti\u00f3n de niveles, streaming, transiciones"),
			  PGX::System::LevelFlow, EPGXTutorialAgentType::Constructor, TEXT("PGXLoadingRuntime"),
			  &PGXSystemTutorials::GetS6_LevelFlow },

			{ TEXT("S7"), TEXT("pgx.tutorials.hub.audio"), TEXT("Hub alias for S7: Audio System"),
			  TEXT("Audio System"), TEXT("Sistema Audio"),
			  TEXT("Dual-backend, channels, mix, ducking"), TEXT("Dual-backend, canales, mix, ducking"),
			  PGX::System::Audio, EPGXTutorialAgentType::Constructor, TEXT("PGXAudioRuntime"),
			  &PGXSystemTutorials::GetS7_Audio },

			{ TEXT("S8"), TEXT("pgx.tutorials.hub.log"), TEXT("Hub alias for S8: Log System"),
			  TEXT("Log System"), TEXT("Sistema Log"),
			  TEXT("Polymorphic observability, sinks, domains"), TEXT("Observabilidad polim\u00f3rfica, sinks, dominios"),
			  PGX::System::Log, EPGXTutorialAgentType::Constructor, TEXT("PGXCoreRuntime"),
			  &PGXSystemTutorials::GetS8_Log },

			{ TEXT("S9"), TEXT("pgx.tutorials.hub.registry"), TEXT("Hub alias for S9: Data Registry"),
			  TEXT("Data Registry"), TEXT("Data Registry"),
			  TEXT("Typed data catalog, queries, cache"), TEXT("Cat\u00e1logo de datos tipado, queries, cache"),
			  PGX::System::DataRegistry, EPGXTutorialAgentType::Constructor, TEXT("PGXCoreRuntime"),
			  &PGXSystemTutorials::GetS9_DataRegistry },

			{ TEXT("S10"), TEXT("pgx.tutorials.hub.construction"), TEXT("Hub alias for S10: Construction System"),
			  TEXT("Construction System"), TEXT("Sistema Construction"),
			  TEXT("Class override pattern, 8 Construction DA types"), TEXT("Patr\u00f3n class override, 8 tipos de DA"),
			  PGX::System::Construction, EPGXTutorialAgentType::Constructor, TEXT("PGXCoreRuntime"),
			  &PGXSystemTutorials::GetS10_Construction },

			{ TEXT("S11"), TEXT("pgx.tutorials.hub.message"), TEXT("Hub alias for S11: Message System"),
			  TEXT("Message System"), TEXT("Sistema Message"),
			  TEXT("Pub/sub bus, channels, listeners"), TEXT("Bus pub/sub, canales, listeners"),
			  PGX::System::Message, EPGXTutorialAgentType::Constructor, TEXT("PGXCoreRuntime"),
			  &PGXSystemTutorials::GetS11_Message },

			{ TEXT("S12"), TEXT("pgx.tutorials.hub.eventhandler"), TEXT("Hub alias for S12: EventHandler System"),
			  TEXT("EventHandler System"), TEXT("Sistema EventHandler"),
			  TEXT("Handler resolution, priorities, telemetry"), TEXT("Resoluci\u00f3n de handlers, prioridades, telemetr\u00eda"),
			  PGX::System::EventHandler, EPGXTutorialAgentType::Constructor, TEXT("PGXCoreRuntime"),
			  &PGXSystemTutorials::GetS12_EventHandler },

			{ TEXT("S13"), TEXT("pgx.tutorials.hub.mgos"), TEXT("Hub alias for S13: MGOS System"),
			  TEXT("MGOS System"), TEXT("Sistema MGOS"),
			  TEXT("Memory & GC observability, profiles"), TEXT("Observabilidad de memoria y GC, perfiles"),
			  PGX::System::MGOS, EPGXTutorialAgentType::Constructor, TEXT("PGXMGOSRuntime"),
			  &PGXSystemTutorials::GetS13_MGOS },

			{ TEXT("S14"), TEXT("pgx.tutorials.hub.trade"), TEXT("Hub alias for S14: Trade System"),
			  TEXT("Trade System"), TEXT("Sistema Trade"),
			  TEXT("Trade actors, offers, reputation, economy"), TEXT("Actores de comercio, ofertas, reputaci\u00f3n, econom\u00eda"),
			  PGX::System::Trade, EPGXTutorialAgentType::Constructor, TEXT("PGXTradeRuntime"),
			  &PGXSystemTutorials::GetS14_Trade },

			{ TEXT("S15"), TEXT("pgx.tutorials.hub.crafting"), TEXT("Hub alias for S15: Crafting System"),
			  TEXT("Crafting System"), TEXT("Sistema Crafting"),
			  TEXT("Recipe definitions, register-driven crafting"), TEXT("Definiciones de recetas, crafting register-driven"),
			  PGX::Semantic::Info, EPGXTutorialAgentType::Constructor, TEXT("PGXCraftingRuntime"),
			  &PGXSystemTutorials::GetS15_Crafting },
		};
		return Entries;
	}

	inline const FPGXTutorialCatalogEntry* FindById(const FString& TutorialId)
	{
		for (const FPGXTutorialCatalogEntry& Entry : GetAllEntries())
		{
			if (TutorialId.Equals(Entry.Id, ESearchCase::IgnoreCase))
			{
				return &Entry;
			}
		}
		return nullptr;
	}
} // namespace PGX::Tutorials::Catalog
