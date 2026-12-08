// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "Widgets/SDocContentView.h"
#include "Render/SDocSlateRenderer.h"
#include "PGXDocsModule.h"
#include "Logging/PGXLogMacros.h"
#include "PGXDocSystem.h"
#include "PGXDocLinkResolver.h"
#include "PGXDocRegistry.h"
#include "PGXDocsConfig.h"
#include "PGXDocTypes.h"
#include "Misc/Paths.h"

#define LOCTEXT_NAMESPACE "PGXDocs"

void SDocContentView::Construct(const FArguments& InArgs)
{
	OnDocLinkNavigated = InArgs._OnDocLinkNavigated;

	FDocSystem& DocSystem = FDocSystem::Get();
	if (!DocSystem.IsInitialized())
	{
		DocSystem.Initialize();
	}

	ChildSlot
	[
		SAssignNew(SlateRenderer, SDocSlateRenderer)
		.Config(DocSystem.GetActiveConfig())
	];

	SlateRenderer->OnLinkClicked.BindSP(SharedThis(this), &SDocContentView::HandleLinkClicked);

	// EN: Build welcome page as FDocElement array / ES: Construir welcome page como array FDocElement
	TArray<FDocElement> Welcome;

	FDocElement H1;
	H1.Type = EDocElementType::Heading;
	H1.HeadingLevel = 1;
	FDocTextRun H1Run;
	H1Run.Text = TEXT("PGX Documentation");
	H1.Runs.Add(MoveTemp(H1Run));
	Welcome.Add(MoveTemp(H1));

	FDocElement P1;
	P1.Type = EDocElementType::Paragraph;
	FDocTextRun P1Run;
	P1Run.Text = TEXT("Select a document from the tree or search above to begin.");
	P1.Runs.Add(MoveTemp(P1Run));
	Welcome.Add(MoveTemp(P1));

	FDocElement P2;
	P2.Type = EDocElementType::Paragraph;
	FDocTextRun P2Run;
	P2Run.Text = TEXT("Integrated module and sample documentation viewer.");
	P2Run.Style = EDocTextStyle::Italic;
	P2.Runs.Add(MoveTemp(P2Run));
	Welcome.Add(MoveTemp(P2));

	SlateRenderer->SetContent(Welcome, TEXT("PGX Documentation"));
}

SDocContentView::~SDocContentView()
{
	if (SlateRenderer.IsValid())
	{
		SlateRenderer->OnLinkClicked.Unbind();
	}
}

void SDocContentView::LoadDocument(const FString& DocId)
{
	CurrentDocId = DocId;

	FDocSystem& DocSystem = FDocSystem::Get();
	TSharedPtr<FDocDocument> Doc = DocSystem.LoadDocument(DocId);
	if (!Doc.IsValid())
	{
		PGX_LOG_WARNING(LogPGXDocs, TEXT("PGXDocs: Document NOT FOUND — DocId='%s'"), *DocId);

		TArray<FDocElement> ErrorElements;
		FDocElement ErrP;
		ErrP.Type = EDocElementType::Paragraph;
		FDocTextRun ErrRun;
		ErrRun.Text = FString::Printf(TEXT("Document not found: %s"), *DocId);
		ErrRun.Style = EDocTextStyle::Bold;
		ErrP.Runs.Add(MoveTemp(ErrRun));
		ErrorElements.Add(MoveTemp(ErrP));

		if (SlateRenderer.IsValid())
		{
			SlateRenderer->SetContent(ErrorElements, TEXT("Error"));
		}
		return;
	}

	// EN: Parse markdown to element tree with registry context so wikilinks resolve
	// ES: Parsear markdown a arbol de elementos con contexto de registry para resolver wikilinks
	TArray<FDocElement> Elements;

	const FPGXDocsConfigSnapshot& Snapshot = DocSystem.GetConfigSnapshot();
	if (Snapshot.bShowFrontMatterPanel && Doc->FrontMatter.Num() > 0)
	{
		FDocElement MetaPanel;
		MetaPanel.Type = EDocElementType::Blockquote;

		TArray<FString> Keys;
		Doc->FrontMatter.GetKeys(Keys);
		Keys.Sort();

		for (const FString& Key : Keys)
		{
			FDocElement EntryPara;
			EntryPara.Type = EDocElementType::Paragraph;

			FDocTextRun KeyRun;
			KeyRun.Text = Key + TEXT(": ");
			KeyRun.Style = EDocTextStyle::Bold;
			EntryPara.Runs.Add(MoveTemp(KeyRun));

			FDocTextRun ValueRun;
			ValueRun.Text = Doc->FrontMatter.FindChecked(Key);
			ValueRun.Style = EDocTextStyle::Normal;
			EntryPara.Runs.Add(MoveTemp(ValueRun));

			MetaPanel.Children.Add(MoveTemp(EntryPara));
		}

		Elements.Add(MoveTemp(MetaPanel));
	}

	Elements.Append(FDocSystem::ParseMarkdownToTree(Doc->RawMarkdown, &DocSystem.GetRegistry()));

	if (SlateRenderer.IsValid())
	{
		SlateRenderer->SetContent(Elements, Doc->Title);
	}
}

void SDocContentView::Clear()
{
	CurrentDocId.Empty();
	if (SlateRenderer.IsValid())
	{
		SlateRenderer->Clear();
	}
}

void SDocContentView::HandleLinkClicked(const FString& Url)
{
	const FDocSystem& DocSystem = FDocSystem::Get();
	const FPGXDocsConfigSnapshot& Policy = DocSystem.GetConfigSnapshot();

	auto NavigateToResolvedDoc = [this, &Policy](const FString& RawTargetDocId)
	{
		if (!Policy.bEnableDocLinks)
		{
			PGX_LOG_INFO(LogPGXDocs, TEXT("PGXDocs: Doc links are disabled by configuration"));
			return;
		}

		FString TargetDocId = RawTargetDocId;
		int32 AnchorIndex = INDEX_NONE;
		if (TargetDocId.FindChar(TEXT('#'), AnchorIndex))
		{
			TargetDocId.LeftInline(AnchorIndex);
		}
		if (TargetDocId.IsEmpty())
		{
			return;
		}

		if (OnDocLinkNavigated.IsBound())
		{
			OnDocLinkNavigated.Execute(TargetDocId);
		}
		else
		{
			LoadDocument(TargetDocId);
		}
	};

	if (Url.StartsWith(TEXT("pgxdoc://")))
	{
		NavigateToResolvedDoc(Url.Mid(9));
		return;
	}

	if (Url.StartsWith(TEXT("pgxclass://")))
	{
		FDocLinkResolver::FResolvedLink Link;
		Link.Type = FDocLinkResolver::ELinkType::Class;
		Link.Value = Url.Mid(11);
		DocSystem.GetLinkResolver().ExecuteLink(Link, &Policy);
		return;
	}

	if (Url.StartsWith(TEXT("pgxbp://")))
	{
		FDocLinkResolver::FResolvedLink Link;
		Link.Type = FDocLinkResolver::ELinkType::Blueprint;
		Link.Value = Url.Mid(8);
		DocSystem.GetLinkResolver().ExecuteLink(Link, &Policy);
		return;
	}

	if (Url.StartsWith(TEXT("http://"), ESearchCase::IgnoreCase)
		|| Url.StartsWith(TEXT("https://"), ESearchCase::IgnoreCase))
	{
		FDocLinkResolver::FResolvedLink Link;
		Link.Type = FDocLinkResolver::ELinkType::External;
		Link.Value = Url;
		DocSystem.GetLinkResolver().ExecuteLink(Link, &Policy);
		return;
	}

	// EN: Same-document anchor (#section) — no cross-file navigation needed
	// ES: Ancla en el mismo documento (#section) — no requiere navegacion entre archivos
	if (Url.StartsWith(TEXT("#")))
	{
		return;
	}

	// EN: Confined relative markdown link resolution — reject arbitrary schemes or drive paths
	// ES: Resolucion confinada de link markdown relativo — rechazar esquemas arbitrarios o rutas de unidad
	if (Url.Contains(TEXT(":")))
	{
		PGX_LOG_WARNING(LogPGXDocs, TEXT("PGXDocs: Rejected unsupported link scheme: %s"), *Url);
		return;
	}

	FString CleanRelative = Url;
	int32 AnchorIndex = INDEX_NONE;
	if (CleanRelative.FindChar(TEXT('#'), AnchorIndex))
	{
		CleanRelative.LeftInline(AnchorIndex);
	}
	CleanRelative.TrimStartAndEndInline();

	if (!CleanRelative.IsEmpty())
	{
		const FDocRegistry& Registry = DocSystem.GetRegistry();

		// Direct DocId match first
		if (!Registry.ResolveDocId(CleanRelative).IsEmpty())
		{
			NavigateToResolvedDoc(CleanRelative);
			return;
		}

		// Relative path against current document's directory, verified against doc roots
		if (!CurrentDocId.IsEmpty())
		{
			const FString CurrentAbsPath = Registry.ResolveDocId(CurrentDocId);
			if (!CurrentAbsPath.IsEmpty())
			{
				const FString CandidateAbsPath = FPaths::GetPath(CurrentAbsPath) / CleanRelative;
				FString NormalizedAbsPath;
				if (Registry.IsPathUnderAnyRoot(CandidateAbsPath, NormalizedAbsPath))
				{
					const FString TargetDocId = Registry.GetDocIdForPath(NormalizedAbsPath);
					if (!TargetDocId.IsEmpty())
					{
						NavigateToResolvedDoc(TargetDocId);
						return;
					}
				}
			}
		}
	}

	PGX_LOG_WARNING(LogPGXDocs, TEXT("PGXDocs: Blocked or unresolved link: %s"), *Url);
}

#undef LOCTEXT_NAMESPACE
