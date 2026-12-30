#pragma once
#include "life/world/types.hpp"
namespace veyra::life {
// Expands a selected high-level task into executable leaves using beliefs and known places.
std::vector<Step> plan(const WorldState& world,const Agent& actor,Goal goal);
Minute travelMinutes(const WorldState& world,Id from,Id to);
}
