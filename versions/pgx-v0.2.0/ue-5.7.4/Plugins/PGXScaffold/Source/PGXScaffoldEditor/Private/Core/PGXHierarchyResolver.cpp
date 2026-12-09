// SPDX-License-Identifier: Apache-2.0
// Copyright 2024-2026 Platano Games

#include "Core/PGXHierarchyResolver.h"
#include "PGXScaffoldEditor.h"
#include "Logging/PGXLogMacros.h"

namespace
{
bool WouldCreateParentCycle(
	const FPGXScaffoldTreeNode* CandidateChild,
	const TSharedPtr<FPGXScaffoldTreeNode>& CandidateParent)
{
	if (!CandidateChild || !CandidateParent.IsValid())
	{
		return false;
	}

	TSet<const FPGXScaffoldTreeNode*> Visited;
	TSharedPtr<FPGXScaffoldTreeNode> Cursor = CandidateParent;
	while (Cursor.IsValid())
	{
		if (Cursor.Get() == CandidateChild || Visited.Contains(Cursor.Get()))
		{
			return true;
		}
		Visited.Add(Cursor.Get());
		Cursor = Cursor->Parent.Pin();
	}
	return false;
}

void ToggleSubtreeDown(
	const TSharedPtr<FPGXScaffoldTreeNode>& Node,
	bool bNewChecked,
	TSet<const FPGXScaffoldTreeNode*>& Visited)
{
	if (!Node.IsValid() || Visited.Contains(Node.Get()))
	{
		return;
	}
	Visited.Add(Node.Get());
	Node->bChecked = bNewChecked;

	for (const TSharedPtr<FPGXScaffoldTreeNode>& Child : Node->Children)
	{
		ToggleSubtreeDown(Child, bNewChecked, Visited);
	}
}

void IndexNodesById(
	const TSharedPtr<FPGXScaffoldTreeNode>& Node,
	TMap<FName, const FPGXScaffoldTemplateItem*>& OutById,
	TSet<const FPGXScaffoldTreeNode*>& Visited)
{
	if (!Node.IsValid() || Visited.Contains(Node.Get()))
	{
		return;
	}
	Visited.Add(Node.Get());

	if (!Node->Item.ItemId.IsNone() && !OutById.Contains(Node->Item.ItemId))
	{
		OutById.Add(Node->Item.ItemId, &Node->Item);
	}

	for (const TSharedPtr<FPGXScaffoldTreeNode>& Child : Node->Children)
	{
		IndexNodesById(Child, OutById, Visited);
	}
}
} // namespace

TArray<TSharedPtr<FPGXScaffoldTreeNode>> FPGXHierarchyResolver::BuildTree(const FPGXScaffoldTemplate& Template)
{
	// EN: Map ItemId -> Node for fast parent lookup (skipping duplicate ItemIds)
	// ES: Mapa ItemId -> Node para busqueda rapida de padres (omitiendo ItemIds duplicados)
	TMap<FName, TSharedPtr<FPGXScaffoldTreeNode>> NodeMap;
	TArray<TSharedPtr<FPGXScaffoldTreeNode>> AllNodes;

	// EN: Create all nodes first
	// ES: Crear todos los nodos primero
	for (const auto& Item : Template.Items)
	{
		if (!Item.ItemId.IsNone() && NodeMap.Contains(Item.ItemId))
		{
			PGX_LOG_WARNING(LogPGXScaffold, TEXT("FPGXHierarchyResolver: Duplicate ItemId '%s' ignored in tree"),
				*Item.ItemId.ToString());
			continue;
		}

		TSharedPtr<FPGXScaffoldTreeNode> Node = MakeShared<FPGXScaffoldTreeNode>();
		Node->Item = Item;
		Node->bChecked = true;
		if (!Item.ItemId.IsNone())
		{
			NodeMap.Add(Item.ItemId, Node);
		}
		AllNodes.Add(Node);
	}

	// EN: Build parent-child relationships with cycle protection
	// ES: Construir relaciones padre-hijo con proteccion contra ciclos
	TArray<TSharedPtr<FPGXScaffoldTreeNode>> RootNodes;

	for (const auto& Node : AllNodes)
	{
		if (Node->Item.ParentItemId.IsNone())
		{
			RootNodes.Add(Node);
		}
		else
		{
			TSharedPtr<FPGXScaffoldTreeNode>* ParentPtr = NodeMap.Find(Node->Item.ParentItemId);
			if (ParentPtr && ParentPtr->IsValid())
			{
				if (WouldCreateParentCycle(Node.Get(), *ParentPtr))
				{
					PGX_LOG_WARNING(LogPGXScaffold, TEXT("FPGXHierarchyResolver: Cycle detected at Item '%s' -> Parent '%s', detaching to root"),
						*Node->Item.ItemId.ToString(), *Node->Item.ParentItemId.ToString());
					RootNodes.Add(Node);
				}
				else
				{
					(*ParentPtr)->Children.Add(Node);
					Node->Parent = *ParentPtr;
				}
			}
			else
			{
				// EN: Orphaned node — make it a root
				// ES: Nodo huerfano — hacerlo raiz
				PGX_LOG_WARNING(LogPGXScaffold, TEXT("FPGXHierarchyResolver: Item '%s' has invalid parent '%s', making root"),
					*Node->Item.ItemId.ToString(), *Node->Item.ParentItemId.ToString());
				RootNodes.Add(Node);
			}
		}
	}

	// EN: Sort children by ExecutionOrder
	// ES: Ordenar hijos por ExecutionOrder
	for (const auto& Node : AllNodes)
	{
		Node->Children.Sort([](const TSharedPtr<FPGXScaffoldTreeNode>& A, const TSharedPtr<FPGXScaffoldTreeNode>& B)
		{
			return A->Item.ExecutionOrder < B->Item.ExecutionOrder;
		});
	}

	RootNodes.Sort([](const TSharedPtr<FPGXScaffoldTreeNode>& A, const TSharedPtr<FPGXScaffoldTreeNode>& B)
	{
		return A->Item.ExecutionOrder < B->Item.ExecutionOrder;
	});

	return RootNodes;
}

TArray<FPGXScaffoldTemplateItem> FPGXHierarchyResolver::GetSelectedItems(const TArray<TSharedPtr<FPGXScaffoldTreeNode>>& RootNodes)
{
	TArray<FPGXScaffoldTemplateItem> Selected;
	TSet<const FPGXScaffoldTreeNode*> CollectVisited;
	for (const auto& Root : RootNodes)
	{
		CollectChecked(Root, Selected, CollectVisited);
	}

	// EN: Transitively pull any DependsOn / ParentItemId prerequisites present in the tree
	// ES: Incluir transitivamente cualquier prerequisito DependsOn / ParentItemId presente en el arbol
	TMap<FName, const FPGXScaffoldTemplateItem*> AllById;
	TSet<const FPGXScaffoldTreeNode*> IndexVisited;
	for (const auto& Root : RootNodes)
	{
		IndexNodesById(Root, AllById, IndexVisited);
	}

	TSet<FName> SelectedIds;
	for (const FPGXScaffoldTemplateItem& Item : Selected)
	{
		if (!Item.ItemId.IsNone())
		{
			SelectedIds.Add(Item.ItemId);
		}
	}

	for (int32 Idx = 0; Idx < Selected.Num(); ++Idx)
	{
		const FPGXScaffoldTemplateItem CurrentCopy = Selected[Idx];
		TArray<FName> RequiredIds = CurrentCopy.DependsOn;
		if (!CurrentCopy.ParentItemId.IsNone())
		{
			RequiredIds.Add(CurrentCopy.ParentItemId);
		}

		for (const FName& ReqId : RequiredIds)
		{
			if (ReqId.IsNone() || SelectedIds.Contains(ReqId))
			{
				continue;
			}
			if (const FPGXScaffoldTemplateItem* const* Found = AllById.Find(ReqId))
			{
				if (*Found != nullptr)
				{
					SelectedIds.Add(ReqId);
					Selected.Add(**Found);
				}
			}
		}
	}

	return Selected;
}

void FPGXHierarchyResolver::ToggleNode(TSharedPtr<FPGXScaffoldTreeNode> Node, bool bNewChecked)
{
	if (!Node.IsValid()) { return; }

	// EN: Propagate DOWN — toggling a node sets its entire subtree consistently
	// ES: Propagar ABAJO — alternar un nodo actualiza consistentemente todo su subarbol
	TSet<const FPGXScaffoldTreeNode*> DownVisited;
	ToggleSubtreeDown(Node, bNewChecked, DownVisited);

	// EN: Propagate UP — checking a child ensures ancestors are checked (without toggling siblings)
	// ES: Propagar ARRIBA — marcar un hijo marca sus ancestros (sin tocar hermanos)
	if (bNewChecked)
	{
		TSet<const FPGXScaffoldTreeNode*> UpVisited;
		UpVisited.Add(Node.Get());
		TSharedPtr<FPGXScaffoldTreeNode> ParentNode = Node->Parent.Pin();
		while (ParentNode.IsValid() && !UpVisited.Contains(ParentNode.Get()))
		{
			UpVisited.Add(ParentNode.Get());
			ParentNode->bChecked = true;
			ParentNode = ParentNode->Parent.Pin();
		}
	}
}

void FPGXHierarchyResolver::CollectChecked(
	const TSharedPtr<FPGXScaffoldTreeNode>& Node,
	TArray<FPGXScaffoldTemplateItem>& OutItems,
	TSet<const FPGXScaffoldTreeNode*>& Visited) const
{
	if (!Node.IsValid() || Visited.Contains(Node.Get()))
	{
		return;
	}
	Visited.Add(Node.Get());

	if (Node->bChecked)
	{
		OutItems.Add(Node->Item);
	}

	for (const auto& Child : Node->Children)
	{
		CollectChecked(Child, OutItems, Visited);
	}
}
