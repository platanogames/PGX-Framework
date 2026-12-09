// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "Render/SDocSlateRenderer.h"
#include "PGXDocSystem.h"
#include "PGXDocsConfig.h"

#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SSeparator.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SGridPanel.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Text/SRichTextBlock.h"
#include "Widgets/Text/SMultiLineEditableText.h"
#include "Widgets/SBoxPanel.h"
#include "Framework/Text/SlateHyperlinkRun.h"
#include "Styling/SlateStyle.h"
#include "Styling/CoreStyle.h"
#include "Styling/AppStyle.h"
#include "Misc/Paths.h"

#define LOCTEXT_NAMESPACE "PGXDocs"

namespace DocColors
{
	// Dark theme
	static const FLinearColor Background(0.118f, 0.118f, 0.118f);
	static const FLinearColor Text(0.831f, 0.831f, 0.831f);
	static const FLinearColor Link(0.306f, 0.788f, 0.690f);
	static const FLinearColor CodeBg(0.176f, 0.176f, 0.176f);
	static const FLinearColor Border(0.243f, 0.243f, 0.243f);
	static const FLinearColor BlockquoteBorder(0.337f, 0.612f, 0.839f);
	static const FLinearColor InlineCode(0.863f, 0.863f, 0.667f);
	static const FLinearColor CodeText(0.808f, 0.867f, 0.910f);

	// Light theme
	static const FLinearColor LightText(0.12f, 0.12f, 0.14f);
	static const FLinearColor LightLink(0.04f, 0.42f, 0.68f);
	static const FLinearColor LightCodeBg(0.92f, 0.93f, 0.95f);
	static const FLinearColor LightInlineCode(0.55f, 0.18f, 0.12f);
	static const FLinearColor LightCodeText(0.15f, 0.17f, 0.22f);

	// Headings
	static const FLinearColor H1(0.878f, 0.918f, 0.976f);
	static const FLinearColor H2(0.400f, 0.667f, 0.878f);
	static const FLinearColor H3(0.380f, 0.710f, 0.659f);
	static const FLinearColor H4(0.620f, 0.690f, 0.749f);
	static const FLinearColor H56(0.580f, 0.610f, 0.640f);

	// Table
	static const FLinearColor TableHeaderBg(0.145f, 0.192f, 0.255f);
	static const FLinearColor TableHeaderText(0.900f, 0.930f, 0.970f);
	static const FLinearColor TableRowEven(0.137f, 0.137f, 0.145f);
	static const FLinearColor TableRowOdd(0.169f, 0.173f, 0.184f);
	static const FLinearColor TableBorder(0.200f, 0.216f, 0.243f);
}

namespace
{
	FString EscapeRichTextXml(const FString& Input)
	{
		FString Out;
		Out.Reserve(Input.Len() + 16);
		for (const TCHAR Ch : Input)
		{
			switch (Ch)
			{
			case TEXT('&'):  Out.Append(TEXT("&amp;")); break;
			case TEXT('<'):  Out.Append(TEXT("&lt;")); break;
			case TEXT('>'):  Out.Append(TEXT("&gt;")); break;
			case TEXT('"'):  Out.Append(TEXT("&quot;")); break;
			case TEXT('\''): Out.Append(TEXT("&#39;")); break;
			default:         Out.AppendChar(Ch); break;
			}
		}
		return Out;
	}
}

void SDocSlateRenderer::Construct(const FArguments& InArgs)
{
	CachedConfig = InArgs._Config;
	if (CachedConfig.IsValid())
	{
		ConfigSnapshot = FPGXDocsConfigSnapshot::FromConfig(CachedConfig.Get());
	}
	else if (FDocSystem::Get().IsInitialized())
	{
		ConfigSnapshot = FDocSystem::Get().GetConfigSnapshot();
	}

	InitStyleSet();

	ChildSlot
	[
		SAssignNew(ScrollBox, SScrollBox)
	];
}

SDocSlateRenderer::~SDocSlateRenderer()
{
	// EN: Explicitly clear child widgets before DocStyleSet is released
	// ES: Limpiar widgets hijos explicitamente antes de liberar DocStyleSet
	OnLinkClicked.Unbind();
	Clear();
	ChildSlot.DetachWidget();
	DocStyleSet.Reset();
}

bool SDocSlateRenderer::ShouldUseLightTheme() const
{
	if (ConfigSnapshot.Theme == EPGXDocsTheme::Light)
	{
		return true;
	}
	if (ConfigSnapshot.Theme == EPGXDocsTheme::System)
	{
		const FLinearColor AppText = FAppStyle::Get().GetSlateColor("Colors.Foreground").GetSpecifiedColor();
		const float Luminance = 0.2126f * AppText.R + 0.7152f * AppText.G + 0.0722f * AppText.B;
		return Luminance < 0.4f;
	}
	return false;
}

void SDocSlateRenderer::InitStyleSet()
{
	static const FName StyleSetName(TEXT("PGXDocsRichText"));

	// EN: Always construct and populate a dedicated style set owned by this renderer
	// ES: Siempre construir y poblar un style set dedicado propiedad de este renderer
	DocStyleSet = MakeShareable(new FSlateStyleSet(StyleSetName));

	const int32 FontSize = GetBaseFontSize();
	const bool bLight = ShouldUseLightTheme();
	const FLinearColor BaseTextColor = bLight ? DocColors::LightText : DocColors::Text;
	const FLinearColor LinkTextColor = bLight ? DocColors::LightLink : DocColors::Link;
	const FLinearColor InlineCodeColor = bLight ? DocColors::LightInlineCode : DocColors::InlineCode;
	const FLinearColor BlockCodeColor = bLight ? DocColors::LightCodeText : DocColors::CodeText;

	FTextBlockStyle NormalStyle = FTextBlockStyle()
		.SetFont(FCoreStyle::GetDefaultFontStyle("Regular", static_cast<float>(FontSize)))
		.SetColorAndOpacity(FSlateColor(BaseTextColor));

	FTextBlockStyle BoldStyle = FTextBlockStyle(NormalStyle)
		.SetFont(FCoreStyle::GetDefaultFontStyle("Bold", static_cast<float>(FontSize)));

	FTextBlockStyle ItalicStyle = FTextBlockStyle(NormalStyle)
		.SetFont(FCoreStyle::GetDefaultFontStyle("Italic", static_cast<float>(FontSize)));

	FTextBlockStyle BoldItalicStyle = FTextBlockStyle(NormalStyle)
		.SetFont(FCoreStyle::GetDefaultFontStyle("BoldItalic", static_cast<float>(FontSize)));

	FTextBlockStyle CodeStyle = FTextBlockStyle(NormalStyle)
		.SetFont(FCoreStyle::GetDefaultFontStyle("Mono", static_cast<float>(FontSize)))
		.SetColorAndOpacity(FSlateColor(InlineCodeColor));

	FTextBlockStyle StrikeStyle = FTextBlockStyle(NormalStyle)
		.SetStrikeBrush(*FCoreStyle::Get().GetBrush("DefaultTextUnderline"));

	FTextBlockStyle UnderlineStyle = FTextBlockStyle(NormalStyle)
		.SetUnderlineBrush(*FCoreStyle::Get().GetBrush("DefaultTextUnderline"));

	FTextBlockStyle LinkStyle = FTextBlockStyle(NormalStyle)
		.SetColorAndOpacity(FSlateColor(LinkTextColor))
		.SetUnderlineBrush(*FCoreStyle::Get().GetBrush("DefaultTextUnderline"));

	DocStyleSet->Set("RichText.Default", NormalStyle);
	DocStyleSet->Set("RichText.Bold", BoldStyle);
	DocStyleSet->Set("RichText.Italic", ItalicStyle);
	DocStyleSet->Set("RichText.BoldItalic", BoldItalicStyle);
	DocStyleSet->Set("RichText.Code", CodeStyle);
	DocStyleSet->Set("RichText.Strikethrough", StrikeStyle);
	DocStyleSet->Set("RichText.Underline", UnderlineStyle);

	FTextBlockStyle CodeBlockStyle = FTextBlockStyle()
		.SetFont(FCoreStyle::GetDefaultFontStyle("Mono", static_cast<float>(FontSize)))
		.SetColorAndOpacity(FSlateColor(BlockCodeColor));
	DocStyleSet->Set("CodeBlock.Text", CodeBlockStyle);

	FHyperlinkStyle HyperlinkStyle;
	HyperlinkStyle.SetUnderlineStyle(
		FButtonStyle()
		.SetNormal(FSlateNoResource())
		.SetHovered(FSlateNoResource())
		.SetPressed(FSlateNoResource())
	);
	HyperlinkStyle.SetTextStyle(LinkStyle);
	DocStyleSet->Set("RichText.Link", HyperlinkStyle);
}

void SDocSlateRenderer::SetContent(const TArray<FDocElement>& Elements, const FString& /*DocTitle*/)
{
	if (CachedConfig.IsValid())
	{
		ConfigSnapshot = FPGXDocsConfigSnapshot::FromConfig(CachedConfig.Get());
	}
	else if (FDocSystem::Get().IsInitialized())
	{
		ConfigSnapshot = FDocSystem::Get().GetConfigSnapshot();
	}

	Clear();
	BuildWidgets(Elements);
	ScrollToTop();
}

void SDocSlateRenderer::Clear()
{
	if (ScrollBox.IsValid())
	{
		ScrollBox->ClearChildren();
	}
	CachedHeadings.Empty();
}

void SDocSlateRenderer::ScrollToTop()
{
	if (ScrollBox.IsValid())
	{
		ScrollBox->SetScrollOffset(0.0f);
	}
}

float SDocSlateRenderer::GetScrollOffset() const
{
	return ScrollBox.IsValid() ? ScrollBox->GetScrollOffset() : 0.0f;
}

void SDocSlateRenderer::SetScrollOffset(float Offset)
{
	if (ScrollBox.IsValid())
	{
		ScrollBox->SetScrollOffset(Offset);
	}
}

TArray<TPair<FString, int32>> SDocSlateRenderer::GetTOC() const
{
	return CachedHeadings;
}

int32 SDocSlateRenderer::GetBaseFontSize() const
{
	if (CachedConfig.IsValid())
	{
		return FMath::Clamp(CachedConfig->BaseFontSize, 10, 24);
	}
	return FMath::Clamp(ConfigSnapshot.BaseFontSize, 10, 24);
}

void SDocSlateRenderer::BuildWidgets(const TArray<FDocElement>& Elements)
{
	if (!ScrollBox.IsValid())
	{
		return;
	}

	for (const FDocElement& Elem : Elements)
	{
		ScrollBox->AddSlot()
		.Padding(FMargin(40.0f, 5.0f, 40.0f, 5.0f))
		[
			BuildBlock(Elem, 0)
		];
	}
}

TSharedRef<SWidget> SDocSlateRenderer::BuildBlock(const FDocElement& Element, int32 Depth)
{
	if (Depth >= MaxRenderDepth)
	{
		return SNew(STextBlock)
			.Text(LOCTEXT("MaxNestingDepth", "[Nested content depth limit reached]"))
			.Font(FCoreStyle::GetDefaultFontStyle("Italic", static_cast<float>(GetBaseFontSize())))
			.ColorAndOpacity(FSlateColor(DocColors::H56));
	}

	switch (Element.Type)
	{
	case EDocElementType::Paragraph:      return BuildParagraph(Element, Depth);
	case EDocElementType::Heading:        return BuildHeading(Element);
	case EDocElementType::CodeBlock:      return BuildCodeBlock(Element);
	case EDocElementType::Blockquote:     return BuildBlockquote(Element, Depth);
	case EDocElementType::HorizontalRule: return BuildHorizontalRule();
	case EDocElementType::UnorderedList:
	case EDocElementType::OrderedList:    return BuildList(Element, Depth);
	case EDocElementType::Table:          return BuildTable(Element);
	case EDocElementType::ListItem:       return BuildListItem(Element, false, 0, Depth);
	case EDocElementType::TableRow:
	case EDocElementType::TableCell:
		return BuildParagraph(Element, Depth);
	default:
		return SNullWidget::NullWidget;
	}
}

TSharedRef<SWidget> SDocSlateRenderer::BuildParagraph(const FDocElement& Element, int32 Depth)
{
	if (Element.Runs.Num() == 0 && Element.Children.Num() == 0)
	{
		return SNullWidget::NullWidget;
	}

	if (Element.Runs.Num() == 0 && Element.Children.Num() > 0)
	{
		TSharedRef<SVerticalBox> VBox = SNew(SVerticalBox);
		for (const FDocElement& Child : Element.Children)
		{
			VBox->AddSlot()
			.AutoHeight()
			.Padding(0, 1)
			[
				BuildBlock(Child, Depth + 1)
			];
		}
		return VBox;
	}

	return BuildInlineText(Element.Runs);
}

FString SDocSlateRenderer::RunsToRichText(const TArray<FDocTextRun>& Runs) const
{
	FString Result;
	Result.Reserve(1024);

	for (const FDocTextRun& Run : Runs)
	{
		if (Run.Text.IsEmpty() && Run.ImageSrc.IsEmpty())
		{
			continue;
		}

		const FString EscapedText = EscapeRichTextXml(Run.Text);

		if (!Run.ImageSrc.IsEmpty())
		{
			FString ImageLabel = EscapeRichTextXml(FPaths::GetCleanFilename(Run.ImageSrc));
			if (ImageLabel.IsEmpty())
			{
				ImageLabel = EscapeRichTextXml(Run.ImageSrc);
			}

			FString Placeholder;
			if (!EscapedText.IsEmpty())
			{
				Placeholder = FString::Printf(TEXT("[img: %s (%s)]"), *EscapedText, *ImageLabel);
			}
			else
			{
				Placeholder = FString::Printf(TEXT("[img: %s]"), *ImageLabel);
			}

			if (!Run.LinkUrl.IsEmpty())
			{
				const FString EscapedUrl = EscapeRichTextXml(Run.LinkUrl);
				Result.Appendf(TEXT("<a id=\"href\" href=\"%s\" style=\"RichText.Link\">%s</>"), *EscapedUrl, *Placeholder);
			}
			else
			{
				Result.Appendf(TEXT("<RichText.Code>%s</>"), *Placeholder);
			}
			continue;
		}

		if (!Run.LinkUrl.IsEmpty())
		{
			const FString EscapedUrl = EscapeRichTextXml(Run.LinkUrl);
			Result.Appendf(TEXT("<a id=\"href\" href=\"%s\" style=\"RichText.Link\">%s</>"), *EscapedUrl, *EscapedText);
			continue;
		}

		FString StyleTag;
		switch (Run.Style)
		{
		case EDocTextStyle::Bold:          StyleTag = TEXT("RichText.Bold"); break;
		case EDocTextStyle::Italic:        StyleTag = TEXT("RichText.Italic"); break;
		case EDocTextStyle::BoldItalic:    StyleTag = TEXT("RichText.BoldItalic"); break;
		case EDocTextStyle::Code:          StyleTag = TEXT("RichText.Code"); break;
		case EDocTextStyle::Strikethrough: StyleTag = TEXT("RichText.Strikethrough"); break;
		case EDocTextStyle::Underline:     StyleTag = TEXT("RichText.Underline"); break;
		default:                           StyleTag = TEXT("RichText.Default"); break;
		}

		Result.Appendf(TEXT("<%s>%s</>"), *StyleTag, *EscapedText);
	}

	return Result;
}

TSharedRef<SWidget> SDocSlateRenderer::BuildInlineText(const TArray<FDocTextRun>& Runs) const
{
	if (Runs.Num() == 0)
	{
		return SNullWidget::NullWidget;
	}

	bool bHasLinks = false;
	bool bNeedsRichText = false;
	const EDocTextStyle FirstStyle = Runs[0].Style;

	for (int32 i = 0; i < Runs.Num(); ++i)
	{
		const FDocTextRun& Run = Runs[i];
		if (!Run.LinkUrl.IsEmpty())
		{
			bHasLinks = true;
			bNeedsRichText = true;
		}
		if (!Run.ImageSrc.IsEmpty())
		{
			bNeedsRichText = true;
		}
		if (Run.Style != FirstStyle
			|| Run.Style == EDocTextStyle::Strikethrough
			|| Run.Style == EDocTextStyle::Underline)
		{
			bNeedsRichText = true;
		}
	}

	if (!bNeedsRichText)
	{
		FString PlainText;
		for (const FDocTextRun& Run : Runs)
		{
			PlainText.Append(Run.Text);
		}

		const bool bLight = ShouldUseLightTheme();
		FSlateFontInfo Font;
		FSlateColor Color(bLight ? DocColors::LightText : DocColors::Text);

		switch (FirstStyle)
		{
		case EDocTextStyle::Bold:
			Font = FCoreStyle::GetDefaultFontStyle("Bold", static_cast<float>(GetBaseFontSize()));
			break;
		case EDocTextStyle::Italic:
			Font = FCoreStyle::GetDefaultFontStyle("Italic", static_cast<float>(GetBaseFontSize()));
			break;
		case EDocTextStyle::BoldItalic:
			Font = FCoreStyle::GetDefaultFontStyle("BoldItalic", static_cast<float>(GetBaseFontSize()));
			break;
		case EDocTextStyle::Code:
			Font = FCoreStyle::GetDefaultFontStyle("Mono", static_cast<float>(GetBaseFontSize()));
			Color = FSlateColor(bLight ? DocColors::LightInlineCode : DocColors::InlineCode);
			break;
		default:
			Font = FCoreStyle::GetDefaultFontStyle("Regular", static_cast<float>(GetBaseFontSize()));
			break;
		}

		return SNew(STextBlock)
			.Text(FText::FromString(PlainText))
			.Font(Font)
			.ColorAndOpacity(Color)
			.AutoWrapText(true);
	}

	const FString RichText = RunsToRichText(Runs);

	TSharedRef<SRichTextBlock> RichTextBlock = SNew(SRichTextBlock)
		.Text(FText::FromString(RichText))
		.AutoWrapText(true)
		.DecoratorStyleSet(DocStyleSet.Get())
		+ SRichTextBlock::HyperlinkDecorator(
			TEXT("href"),
			FSlateHyperlinkRun::FOnClick::CreateSP(
				const_cast<SDocSlateRenderer*>(this),
				&SDocSlateRenderer::HandleHyperlinkClick));

	(void)bHasLinks;
	return RichTextBlock;
}

TSharedRef<SWidget> SDocSlateRenderer::BuildHeading(const FDocElement& Element)
{
	const int32 Level = FMath::Clamp(Element.HeadingLevel, 1, 6);
	const int32 BaseFontSize = GetBaseFontSize();

	static const int32 HeadingSizeOffsets[] = { 10, 7, 2, 1, 0, 0 };
	const int32 FontSize = BaseFontSize + HeadingSizeOffsets[Level - 1];

	FString HeadingText;
	bool bHasRichRuns = false;
	for (const FDocTextRun& Run : Element.Runs)
	{
		if (!Run.LinkUrl.IsEmpty() || !Run.ImageSrc.IsEmpty() || Run.Style != EDocTextStyle::Normal)
		{
			bHasRichRuns = true;
		}
		if (!Run.Text.IsEmpty())
		{
			HeadingText.Append(Run.Text);
		}
		else if (!Run.ImageSrc.IsEmpty())
		{
			HeadingText.Append(FPaths::GetCleanFilename(Run.ImageSrc));
		}
	}

	if (!HeadingText.IsEmpty())
	{
		CachedHeadings.Add(TPair<FString, int32>(HeadingText, Level));
	}

	float TopPad, BottomPad;
	switch (Level)
	{
	case 1:  TopPad = 32.0f; BottomPad = 8.0f;  break;
	case 2:  TopPad = 28.0f; BottomPad = 10.0f; break;
	case 3:  TopPad = 20.0f; BottomPad = 6.0f;  break;
	case 4:  TopPad = 16.0f; BottomPad = 4.0f;  break;
	default: TopPad = 12.0f; BottomPad = 3.0f;  break;
	}

	FLinearColor HeadingColor;
	switch (Level)
	{
	case 1:  HeadingColor = ShouldUseLightTheme() ? DocColors::LightText : DocColors::H1; break;
	case 2:  HeadingColor = DocColors::H2; break;
	case 3:  HeadingColor = DocColors::H3; break;
	case 4:  HeadingColor = DocColors::H4; break;
	default: HeadingColor = DocColors::H56; break;
	}

	const ETextJustify::Type Justify = (Level <= 2) ? ETextJustify::Center : ETextJustify::Left;
	const FString FontWeight = (Level <= 2) ? TEXT("Bold") : TEXT("Regular");

	TSharedPtr<SWidget> HeadingInnerWidget;
	if (bHasRichRuns && Element.Runs.Num() > 0)
	{
		const FString RichText = RunsToRichText(Element.Runs);
		HeadingInnerWidget = SNew(SRichTextBlock)
			.Text(FText::FromString(RichText))
			.TextStyle(&FTextBlockStyle()
				.SetFont(FCoreStyle::GetDefaultFontStyle(*FontWeight, static_cast<float>(FontSize)))
				.SetColorAndOpacity(FSlateColor(HeadingColor)))
			.Justification(Justify)
			.AutoWrapText(true)
			.DecoratorStyleSet(DocStyleSet.Get())
			+ SRichTextBlock::HyperlinkDecorator(
				TEXT("href"),
				FSlateHyperlinkRun::FOnClick::CreateSP(
					const_cast<SDocSlateRenderer*>(this),
					&SDocSlateRenderer::HandleHyperlinkClick));
	}
	else
	{
		HeadingInnerWidget = SNew(STextBlock)
			.Text(FText::FromString(HeadingText))
			.Font(FCoreStyle::GetDefaultFontStyle(*FontWeight, static_cast<float>(FontSize)))
			.ColorAndOpacity(FSlateColor(HeadingColor))
			.Justification(Justify)
			.AutoWrapText(true);
	}

	TSharedRef<SWidget> HeadingTextBlock = HeadingInnerWidget.ToSharedRef();

	TSharedRef<SWidget> HeadingContent = (Level == 3 || Level == 4)
		? StaticCastSharedRef<SWidget>(
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot()
			.AutoWidth()
			[
				SNew(SBorder)
				.BorderImage(FCoreStyle::Get().GetBrush("GenericWhiteBox"))
				.BorderBackgroundColor(HeadingColor * FLinearColor(1, 1, 1, 0.5f))
				.Padding(FMargin(1.5f, 0.0f))
				[
					SNullWidget::NullWidget
				]
			]
			+ SHorizontalBox::Slot()
			.FillWidth(1.0f)
			.Padding(8.0f, 0, 0, 0)
			[
				HeadingTextBlock
			]
		)
		: HeadingTextBlock;

	TSharedRef<SVerticalBox> HeadingWidget = SNew(SVerticalBox)
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(0, TopPad, 0, BottomPad)
		[
			HeadingContent
		];

	if (Level <= 2)
	{
		const float SepThickness = (Level == 1) ? 2.0f : 1.0f;
		const FLinearColor SepColor = (Level == 1)
			? FLinearColor(DocColors::H2.R, DocColors::H2.G, DocColors::H2.B, 0.4f)
			: FLinearColor(DocColors::Border.R, DocColors::Border.G, DocColors::Border.B, 0.6f);

		HeadingWidget->AddSlot()
		.AutoHeight()
		.Padding(0, 0, 0, 10.0f)
		[
			SNew(SSeparator)
			.SeparatorImage(FCoreStyle::Get().GetBrush("GenericWhiteBox"))
			.ColorAndOpacity(SepColor)
			.Thickness(SepThickness)
		];
	}

	return HeadingWidget;
}

TSharedRef<SWidget> SDocSlateRenderer::BuildCodeBlock(const FDocElement& Element)
{
	const FTextBlockStyle& CodeBlockStyle = DocStyleSet->GetWidgetStyle<FTextBlockStyle>("CodeBlock.Text");
	const FLinearColor BgColor = ShouldUseLightTheme() ? DocColors::LightCodeBg : DocColors::CodeBg;

	return SNew(SBox)
		.Padding(FMargin(0, 8.0f, 0, 8.0f))
		[
			SNew(SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush("GenericWhiteBox"))
			.BorderBackgroundColor(BgColor)
			.Padding(FMargin(16.0f, 12.0f))
			[
				SNew(SMultiLineEditableText)
				.IsReadOnly(true)
				.AutoWrapText(false)
				.Text(FText::FromString(Element.CodeText))
				.TextStyle(&CodeBlockStyle)
				.Marshaller(nullptr)
			]
		];
}

TSharedRef<SWidget> SDocSlateRenderer::BuildBlockquote(const FDocElement& Element, int32 Depth)
{
	TSharedRef<SVerticalBox> QuoteContent = SNew(SVerticalBox);

	for (const FDocElement& Child : Element.Children)
	{
		QuoteContent->AddSlot()
		.AutoHeight()
		.Padding(0, 2)
		[
			BuildBlock(Child, Depth + 1)
		];
	}

	const FLinearColor BgColor = ShouldUseLightTheme() ? DocColors::LightCodeBg : DocColors::CodeBg;

	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot()
		.AutoWidth()
		[
			SNew(SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush("GenericWhiteBox"))
			.BorderBackgroundColor(DocColors::BlockquoteBorder)
			.Padding(FMargin(2.0f, 0.0f))
			[
				SNullWidget::NullWidget
			]
		]
		+ SHorizontalBox::Slot()
		.FillWidth(1.0f)
		[
			SNew(SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush("GenericWhiteBox"))
			.BorderBackgroundColor(BgColor)
			.Padding(FMargin(16.0f, 10.0f))
			[
				QuoteContent
			]
		];
}

TSharedRef<SWidget> SDocSlateRenderer::BuildHorizontalRule()
{
	return SNew(SBox)
		.Padding(FMargin(0, 16.0f))
		[
			SNew(SSeparator)
			.SeparatorImage(FCoreStyle::Get().GetBrush("GenericWhiteBox"))
			.ColorAndOpacity(DocColors::Border)
			.Thickness(1.0f)
		];
}

TSharedRef<SWidget> SDocSlateRenderer::BuildList(const FDocElement& Element, int32 Depth)
{
	const bool bOrdered = (Element.Type == EDocElementType::OrderedList);
	int32 Index = Element.ListStart;

	TSharedRef<SVerticalBox> ListBox = SNew(SVerticalBox);

	for (const FDocElement& Child : Element.Children)
	{
		if (Child.Type == EDocElementType::ListItem)
		{
			ListBox->AddSlot()
			.AutoHeight()
			.Padding(FMargin(20.0f, 3.0f, 0.0f, 3.0f))
			[
				BuildListItem(Child, bOrdered, Index, Depth + 1)
			];
			++Index;
		}
	}

	return ListBox;
}

TSharedRef<SWidget> SDocSlateRenderer::BuildListItem(const FDocElement& Element, bool bOrdered, int32 Index, int32 Depth)
{
	FString Marker;
	if (Element.bIsTaskItem)
	{
		Marker = Element.bIsTaskChecked ? TEXT("[x] ") : TEXT("[ ] ");
	}
	else if (bOrdered)
	{
		Marker = FString::Printf(TEXT("%d. "), Index);
	}
	else
	{
		Marker = TEXT("\u2022 ");
	}

	const FLinearColor BaseTextColor = ShouldUseLightTheme() ? DocColors::LightText : DocColors::Text;

	TSharedRef<SHorizontalBox> ItemBox = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot()
		.AutoWidth()
		.Padding(0, 2, 4, 0)
		[
			SNew(STextBlock)
			.Text(FText::FromString(Marker))
			.Font(FCoreStyle::GetDefaultFontStyle("Regular", static_cast<float>(GetBaseFontSize())))
			.ColorAndOpacity(FSlateColor(BaseTextColor))
		];

	if (Element.Runs.Num() > 0 && Element.Children.Num() == 0)
	{
		ItemBox->AddSlot()
		.FillWidth(1.0f)
		[
			BuildInlineText(Element.Runs)
		];
	}
	else
	{
		TSharedRef<SVerticalBox> ContentBox = SNew(SVerticalBox);

		if (Element.Runs.Num() > 0)
		{
			ContentBox->AddSlot()
			.AutoHeight()
			[
				BuildInlineText(Element.Runs)
			];
		}

		for (const FDocElement& Child : Element.Children)
		{
			ContentBox->AddSlot()
			.AutoHeight()
			.Padding(0, 1)
			[
				BuildBlock(Child, Depth + 1)
			];
		}

		ItemBox->AddSlot()
		.FillWidth(1.0f)
		[
			ContentBox
		];
	}

	return ItemBox;
}

TSharedRef<SWidget> SDocSlateRenderer::BuildTable(const FDocElement& Element)
{
	TArray<const FDocElement*> Rows;
	int32 ColCount = 0;

	for (const FDocElement& Child : Element.Children)
	{
		if (Child.Type == EDocElementType::TableRow)
		{
			Rows.Add(&Child);
			ColCount = FMath::Max(ColCount, Child.Children.Num());
		}
	}

	if (Rows.Num() == 0 || ColCount == 0)
	{
		return SNullWidget::NullWidget;
	}

	TSharedRef<SGridPanel> Grid = SNew(SGridPanel);
	const bool bLight = ShouldUseLightTheme();

	for (int32 RowIdx = 0; RowIdx < Rows.Num(); ++RowIdx)
	{
		const FDocElement& Row = *Rows[RowIdx];

		for (int32 ColIdx = 0; ColIdx < ColCount; ++ColIdx)
		{
			const bool bHasCell = ColIdx < Row.Children.Num();
			const bool bHeaderRow = bHasCell ? Row.Children[ColIdx].bIsTableHeader : (RowIdx == 0);

			FLinearColor CellBg;
			if (bHeaderRow)
			{
				CellBg = DocColors::TableHeaderBg;
			}
			else if (bLight)
			{
				CellBg = (RowIdx % 2 == 0) ? FLinearColor(0.95f, 0.96f, 0.97f) : FLinearColor(0.90f, 0.91f, 0.93f);
			}
			else
			{
				CellBg = (RowIdx % 2 == 0) ? DocColors::TableRowEven : DocColors::TableRowOdd;
			}

			TSharedRef<SWidget> CellContent = SNullWidget::NullWidget;
			if (bHasCell)
			{
				const FDocElement& Cell = Row.Children[ColIdx];
				bool bNeedsRichCell = false;
				for (const FDocTextRun& Run : Cell.Runs)
				{
					if (!Run.LinkUrl.IsEmpty() || !Run.ImageSrc.IsEmpty() || Run.Style != EDocTextStyle::Normal)
					{
						bNeedsRichCell = true;
						break;
					}
				}

				ETextJustify::Type Justify = ETextJustify::Left;
				switch (Cell.CellAlign)
				{
				case EDocAlign::Center: Justify = ETextJustify::Center; break;
				case EDocAlign::Right:  Justify = ETextJustify::Right; break;
				default: break;
				}

				if (bNeedsRichCell && Cell.Runs.Num() > 0)
				{
					const FString RichText = RunsToRichText(Cell.Runs);
					const FLinearColor CellTextColor = bHeaderRow
						? DocColors::TableHeaderText
						: (bLight ? DocColors::LightText : DocColors::Text);
					const FSlateFontInfo CellFont = FCoreStyle::GetDefaultFontStyle(
						bHeaderRow ? "Bold" : "Regular",
						static_cast<float>(GetBaseFontSize()));

					CellContent = SNew(SRichTextBlock)
						.Text(FText::FromString(RichText))
						.TextStyle(&FTextBlockStyle()
							.SetFont(CellFont)
							.SetColorAndOpacity(FSlateColor(CellTextColor)))
						.Justification(Justify)
						.AutoWrapText(true)
						.DecoratorStyleSet(DocStyleSet.Get())
						+ SRichTextBlock::HyperlinkDecorator(
							TEXT("href"),
							FSlateHyperlinkRun::FOnClick::CreateSP(
								const_cast<SDocSlateRenderer*>(this),
								&SDocSlateRenderer::HandleHyperlinkClick));
				}
				else
				{
					FString CellText;
					for (const FDocTextRun& Run : Cell.Runs)
					{
						CellText.Append(Run.Text);
					}

					const FLinearColor CellTextColor = bHeaderRow
						? DocColors::TableHeaderText
						: (bLight ? DocColors::LightText : DocColors::Text);
					const FSlateFontInfo CellFont = FCoreStyle::GetDefaultFontStyle(
						bHeaderRow ? "Bold" : "Regular",
						static_cast<float>(GetBaseFontSize()));

					CellContent = SNew(STextBlock)
						.Text(FText::FromString(CellText))
						.Font(CellFont)
						.ColorAndOpacity(FSlateColor(CellTextColor))
						.Justification(Justify)
						.AutoWrapText(true);
				}
			}

			Grid->AddSlot(ColIdx, RowIdx)
			[
				SNew(SBorder)
				.BorderImage(FCoreStyle::Get().GetBrush("GenericWhiteBox"))
				.BorderBackgroundColor(CellBg)
				.Padding(FMargin(12.0f, 6.0f))
				[
					CellContent
				]
			];
		}
	}

	return SNew(SBox)
		.Padding(FMargin(0, 8.0f, 0, 8.0f))
		[
			SNew(SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush("GenericWhiteBox"))
			.BorderBackgroundColor(DocColors::TableBorder)
			.Padding(1.0f)
			[
				Grid
			]
		];
}

void SDocSlateRenderer::DispatchHyperlinkClick(const FString& Url) const
{
	if (OnLinkClicked.IsBound())
	{
		OnLinkClicked.Execute(Url);
	}
}

void SDocSlateRenderer::HandleHyperlinkClick(const TMap<FString, FString>& Metadata) const
{
	if (const FString* UrlPtr = Metadata.Find(TEXT("href")))
	{
		DispatchHyperlinkClick(*UrlPtr);
	}
}

#undef LOCTEXT_NAMESPACE
