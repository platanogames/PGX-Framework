// Copyright PGX Framework. All Rights Reserved.

#pragma once

#include "NativeGameplayTags.h"

// EN: PGXTrade-owned framework tags. Projects may extend below these branches in content.
// ES: Tags framework-owned de PGXTrade. Proyectos pueden extender estas ramas en contenido.
extern PGXTRADERUNTIME_API FNativeGameplayTag TAG_PGX_Trade_Actor_Project;
extern PGXTRADERUNTIME_API FNativeGameplayTag TAG_PGX_Trade_Actor_Individual;
extern PGXTRADERUNTIME_API FNativeGameplayTag TAG_PGX_Trade_Good_Item;
extern PGXTRADERUNTIME_API FNativeGameplayTag TAG_PGX_Trade_Good_Information;
extern PGXTRADERUNTIME_API FNativeGameplayTag TAG_PGX_Trade_Promise_Generic;
extern PGXTRADERUNTIME_API FNativeGameplayTag TAG_PGX_Trade_Event_Changed;
extern PGXTRADERUNTIME_API FNativeGameplayTag TAG_PGX_Trade_Reason_Expired;
extern PGXTRADERUNTIME_API FNativeGameplayTag TAG_PGX_Trade_Reason_Completed;
extern PGXTRADERUNTIME_API FNativeGameplayTag TAG_PGX_Trade_Reason_Cancelled;

#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING
extern PGXTRADERUNTIME_API FNativeGameplayTag TAG_PGX_Trade_Source_Automation;
extern PGXTRADERUNTIME_API FNativeGameplayTag TAG_PGX_Trade_Reputation_Reason_Test;
extern PGXTRADERUNTIME_API FNativeGameplayTag TAG_PGX_Trade_Information_Test;
#endif
