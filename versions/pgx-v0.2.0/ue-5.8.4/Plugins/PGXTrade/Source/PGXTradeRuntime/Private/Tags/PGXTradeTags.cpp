// Copyright PGX Framework. All Rights Reserved.

#include "Tags/PGXTradeTags.h"

UE_DEFINE_GAMEPLAY_TAG(TAG_PGX_Trade_Actor_Project, "PGX.Trade.Actor.Project");
UE_DEFINE_GAMEPLAY_TAG(TAG_PGX_Trade_Actor_Individual, "PGX.Trade.Actor.Individual");
UE_DEFINE_GAMEPLAY_TAG(TAG_PGX_Trade_Good_Item, "PGX.Trade.Good.Item");
UE_DEFINE_GAMEPLAY_TAG(TAG_PGX_Trade_Good_Information, "PGX.Trade.Good.Information");
UE_DEFINE_GAMEPLAY_TAG(TAG_PGX_Trade_Promise_Generic, "PGX.Trade.Promise.Generic");
UE_DEFINE_GAMEPLAY_TAG(TAG_PGX_Trade_Event_Changed, "PGX.Trade.Event.Changed");
UE_DEFINE_GAMEPLAY_TAG(TAG_PGX_Trade_Reason_Expired, "PGX.Trade.Reason.Expired");
UE_DEFINE_GAMEPLAY_TAG(TAG_PGX_Trade_Reason_Completed, "PGX.Trade.Reason.Completed");
UE_DEFINE_GAMEPLAY_TAG(TAG_PGX_Trade_Reason_Cancelled, "PGX.Trade.Reason.Cancelled");

#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING
UE_DEFINE_GAMEPLAY_TAG(TAG_PGX_Trade_Source_Automation, "PGX.Trade.Source.Automation");
UE_DEFINE_GAMEPLAY_TAG(TAG_PGX_Trade_Reputation_Reason_Test, "PGX.Trade.Reputation.Reason.Test");
UE_DEFINE_GAMEPLAY_TAG(TAG_PGX_Trade_Information_Test, "PGX.Trade.Information.Test");
#endif
