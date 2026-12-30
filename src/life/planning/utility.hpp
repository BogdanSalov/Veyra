#pragma once
#include "life/world/types.hpp"
namespace veyra::life {
struct Desire {Goal goal;float score;};
std::vector<Desire> desires(const WorldState& world,const Agent& actor);
}
