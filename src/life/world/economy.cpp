#include "life/world/economy.hpp"
#include <algorithm>
namespace veyra::life {
Money transfer(Money& from,Money& to,Money amount){
    auto paid=std::clamp(amount,Money(0),from);from-=paid;to+=paid;return paid;
}
int buyGroceries(WorldState& w,Agent& a){
    auto& h=w.households.at(a.household);auto& m=w.market;
    int count=int(std::min<Money>({Money(std::max(0,12-h.food)),Money(6),Money(m.stock),h.cash/m.price}));
    if(count<=0)return 0;
    auto cost=Money(count)*m.price;transfer(h.cash,m.cash,cost);
    m.stock-=count;h.food+=count;h.spending+=cost;++w.metrics.purchases;w.metrics.groceryUnits+=count;w.metrics.retailRevenue+=cost;
    return count;
}
Money finishShift(WorldState& w,Agent& a,Minute worked){
    auto& f=w.firms.at(a.employer);auto& h=w.households.at(a.household);
    Money wage=f.wage*Money(std::min(worked,Minute(480)))/480;
    // Closed monetary system: treasury represents external contract customers.
    // A completed shift earns the company revenue from that finite account.
    transfer(w.treasury,f.cash,wage*125/100);
    Money paid=transfer(f.cash,h.cash,wage);
    a.earned+=paid;h.earnings+=paid;w.metrics.wages+=paid;++a.shifts;++w.metrics.shifts;
    return paid;
}
bool releaseJob(WorldState& w,Agent& a){
    if(a.employer==none)return false;
    auto& f=w.firms.at(a.employer);if(f.assigned)--f.assigned;
    a.employer=none;++w.metrics.jobLosses;return true;
}
Id applyForJob(WorldState& w,Agent& a){
    if(a.employer!=none){
        if(w.firms.at(a.employer).active)return none;
        releaseJob(w,a);
    }
    Id selected=none;
    for(const auto& f:w.firms)
        if(f.active&&f.assigned<f.capacity&&f.cash>=f.wage&&(selected==none||f.wage>w.firms[selected].wage))selected=f.id;
    if(selected==none)return none;
    ++w.firms[selected].assigned;a.employer=selected;++w.metrics.hires;return selected;
}
int dailyMarket(WorldState& w){
    auto& m=w.market;
    constexpr Money wholesale=220;
    int count=int(std::min<Money>(std::max(0,m.targetStock-m.stock),m.cash/wholesale));
    if(count){
        transfer(m.cash,w.treasury,Money(count)*wholesale);m.stock+=count;w.metrics.restocked+=count;
    }
    // Recover prices when stocked, scarcity raises them, with explicit bounds.
    Money adjustment=m.stock<m.targetStock/3?45:m.stock>m.targetStock*3/4?-15:0;
    m.price=std::clamp(m.price+adjustment,Money(300),Money(900));
    return count;
}
Money dailyHouseholdBills(WorldState& w){
    Money paid=0;
    for(auto& h:w.households){
        h.arrears+=h.dailyBill;
        Money amount=transfer(h.cash,w.treasury,h.arrears);
        h.arrears-=amount;h.spending+=amount;paid+=amount;
    }
    w.metrics.billsPaid+=paid;return paid;
}
}
