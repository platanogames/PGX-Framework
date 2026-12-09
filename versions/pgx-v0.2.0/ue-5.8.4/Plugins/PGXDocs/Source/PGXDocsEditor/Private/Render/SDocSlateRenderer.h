// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"
#include "PGXDocTypes.h"
#include "PGXDocsConfig.h"
#include "UObject/WeakObjectPtr.h"

class SScrollBox;
class FSlateStyleSet;

/**
 * EN: Native Slate renderer for parsed Markdown documents.
 *     Receives an FDocElement tree (parsed by FDocSystem::ParseMarkdownToTree)
 *     and builds a scrollable widget hierarchy using SRichTextBlock, STextBlock,
 *     SBorder, SGridPanel, etc.
 *
 * ES: Renderer Slate nativo para documentos Markdown parseados.
 *     Recibe un arbol FDocElement (parseado por FDocSystem::ParseMarkdownToTree)
 *     y construye una jerarquia de widgets scrollable usando SRichTextBlock,
 *     STextBlock, SBorder, SGridPanel, etc.
 */
class SDocSlateRenderer : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SDocSlateRenderer) {}
		SLATE_ARGUMENT(const UPGXDocsConfig*, Config)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	~SDocSlateRenderer() override;

	/** EN: Set the content to render / ES: Establecer el contenido a renderizar */
	void SetContent(const TArray<FDocElement>& Elements, const FString& DocTitle);

	/** EN: Clear all rendered content / ES: Limpiar todo el contenido renderizado */
	void Clear();

	/** EN: Scroll to the top of the document / ES: Scrollear al inicio del documento */
	void ScrollToTop();

	/** EN: Get current scroll offset for position memory / ES: Obtener offset de scroll actual para memoria de posicion */
	float GetScrollOffset() const;

	/** EN: Restore scroll offset / ES: Restaurar offset de scroll */
	void SetScrollOffset(float Offset);

	/** EN: Extract TOC from the current document {heading text, level} / ES: Extraer TOC del documento actual {texto heading, nivel} */
	TArray<TPair<FString, int32>> GetTOC() const;

	/** EN: Convert inline runs to SRichTextBlock-compatible XML-escaped markup / ES: Convertir runs inline a markup SRichTextBlock escapado */
	FString RunsToRichText(const TArray<FDocTextRun>& Runs) const;

	/** EN: Simulate a hyperlink click callback (used by Slate and tests) / ES: Simular callback de click de enlace */
	void DispatchHyperlinkClick(const FString& Url) const;

	// EN: Delegate fired when a doc link is clicked / ES: Delegado disparado cuando se hace click en un link de doc
	DECLARE_DELEGATE_OneParam(FOnDocLinkClicked, const FString& /*Url*/);
	FOnDocLinkClicked OnLinkClicked;

private:
	static constexpr int32 MaxRenderDepth = 64;

	// EN: Build all widgets from the element tree / ES: Construir todos los widgets del arbol de elementos
	void BuildWidgets(const TArray<FDocElement>& Elements);

	// EN: Build a single block element widget with depth guard / ES: Construir widget de bloque con guardia de profundidad
	TSharedRef<SWidget> BuildBlock(const FDocElement& Element, int32 Depth = 0);

	// EN: Per-type builders / ES: Builders por tipo
	TSharedRef<SWidget> BuildParagraph(const FDocElement& Element, int32 Depth);
	TSharedRef<SWidget> BuildHeading(const FDocElement& Element);
	TSharedRef<SWidget> BuildCodeBlock(const FDocElement& Element);
	TSharedRef<SWidget> BuildBlockquote(const FDocElement& Element, int32 Depth);
	TSharedRef<SWidget> BuildHorizontalRule();
	TSharedRef<SWidget> BuildList(const FDocElement& Element, int32 Depth);
	TSharedRef<SWidget> BuildListItem(const FDocElement& Element, bool bOrdered, int32 Index, int32 Depth);
	TSharedRef<SWidget> BuildTable(const FDocElement& Element);

	// EN: Build an inline text widget from runs / ES: Construir widget de texto inline desde runs
	TSharedRef<SWidget> BuildInlineText(const TArray<FDocTextRun>& Runs) const;

	// EN: Get the configured or default font size / ES: Obtener el tamano de fuente configurado o por defecto
	int32 GetBaseFontSize() const;

	// EN: Get resolved theme palette / ES: Obtener paleta de tema resuelta
	bool ShouldUseLightTheme() const;

	// EN: Handle hyperlink click / ES: Manejar click de hyperlink
	void HandleHyperlinkClick(const TMap<FString, FString>& Metadata) const;

	// EN: Initialize the rich text style set / ES: Inicializar el style set de rich text
	void InitStyleSet();

	// EN: DocStyleSet MUST be declared BEFORE ScrollBox so ScrollBox and its children destroy first
	// ES: DocStyleSet DEBE declararse ANTES de ScrollBox para que ScrollBox y sus hijos se destruyan primero
	TSharedPtr<FSlateStyleSet> DocStyleSet;
	TSharedPtr<SScrollBox> ScrollBox;
	TWeakObjectPtr<const UPGXDocsConfig> CachedConfig;
	FPGXDocsConfigSnapshot ConfigSnapshot;

	// EN: Cached headings for TOC extraction / ES: Headings cacheados para extraccion TOC
	TArray<TPair<FString, int32>> CachedHeadings;
};
