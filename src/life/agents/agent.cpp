#include "life/agents/agent.hpp"
#include <algorithm>
#include <cmath>
namespace veyra::life {
Needs needsAt(const Agent& a,Minute now){
    static constexpr Needs loss{.075f,.052f,.036f,.027f,.038f};
    auto values=a.needs;
    auto elapsed=now>=a.lastNeeds?now-a.lastNeeds:0;
    for(size_t i=0;i<values.size();++i)values[i]=std::max(0.f,values[i]-loss[i]*float(elapsed));
    return values;
}
void updateNeeds(Agent& a,Minute now){a.needs=needsAt(a,now);a.lastNeeds=now;}
void restoreNeed(Agent& a,Need n,float amount){
    auto& value=a.needs[needIndex(n)];value=std::clamp(value+amount,0.f,100.f);
}
void remember(Agent& a,Minute now,EventType type,Id subject,std::int64_t value){
    if(a.memory.size()>=48)a.memory.erase(a.memory.begin());
    a.memory.push_back({now,type,subject,value});
}
Relationship& relation(Agent& a,Id other,bool family){
    for(auto& r:a.relationships)if(r.other==other){r.family|=family;return r;}
    a.relationships.push_back({other,family?.75f:.45f,family?.72f:.4f,family?.8f:.1f,never,family});
    return a.relationships.back();
}
void observe(WorldState& w,Agent& a){
    auto& home=w.households.at(a.household);
    auto& s=w.sites.at(a.site);
    // Observation is local, not a copy of all world truth.
    if(a.site==home.home){
        a.beliefs.pantry=home.food;a.beliefs.householdCash=home.cash;a.beliefs.householdArrears=home.arrears;a.beliefs.homeObserved=w.now;
    }
    if(a.site==w.market.site){
        a.beliefs.marketStock=w.market.stock;a.beliefs.marketPrice=w.market.price;a.beliefs.marketObserved=w.now;
        // A purchase uses the household account, so balance can be checked at the shop.
        a.beliefs.householdCash=home.cash;a.beliefs.householdArrears=home.arrears;
    }
    auto seeJob=[&](const Firm& f){
        JobBelief b{f.id,f.active,f.active&&f.capacity>f.assigned?f.capacity-f.assigned:0,f.wage,w.now};
        for(auto& old:a.beliefs.jobs)if(old.firm==f.id){old=b;return;}
        a.beliefs.jobs.push_back(b);
    };
    if(s.kind==SiteKind::JobOffice){
        for(auto& f:w.firms)seeJob(f);
    }else if(s.kind==SiteKind::Workplace&&s.owner<w.firms.size())seeJob(w.firms[s.owner]);
}
}
