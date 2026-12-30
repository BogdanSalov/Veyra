#pragma once
#include "life/world/types.hpp"
namespace veyra::life {
WorldState makeTown(size_t population,std::uint64_t seed,bool playableHousehold=false);
void rebuildOccupancy(WorldState& world);
Money totalMoney(const WorldState& w);
void validateWorld(const WorldState& world);
}
