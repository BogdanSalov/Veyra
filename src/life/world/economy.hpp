#pragma once
#include "life/world/types.hpp"
namespace veyra::life {
Money transfer(Money& from,Money& to,Money amount);
int buyGroceries(WorldState& w,Agent& a);
Money finishShift(WorldState& w,Agent& a,Minute worked);
Id applyForJob(WorldState& w,Agent& a);
bool releaseJob(WorldState& w,Agent& a);
int dailyMarket(WorldState& w);
Money dailyHouseholdBills(WorldState& w);
}
