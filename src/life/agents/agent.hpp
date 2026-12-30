#pragma once
#include "life/world/types.hpp"
namespace veyra::life {
Needs needsAt(const Agent& a,Minute now);
void updateNeeds(Agent& a,Minute now);
void restoreNeed(Agent& a,Need n,float amount);
void remember(Agent& actor,Minute now,EventType type,Id subject=none,std::int64_t value=0);
Relationship& relation(Agent& a,Id other,bool family=false);
void observe(WorldState& world,Agent& a);
}
