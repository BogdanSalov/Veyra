#include "life/planning/htn.hpp"
#include <algorithm>
#include <cstdlib>
namespace veyra::life {
Minute travelMinutes(const WorldState& w,Id from,Id to){
    if(from==to)return 1;
    auto& a=w.sites.at(from);auto& b=w.sites.at(to);
    return 6+2*Minute(std::abs(a.x-b.x)+std::abs(a.z-b.z));
}
std::vector<Step> plan(const WorldState& w,const Agent& a,Goal g){
    const auto home=w.households.at(a.household).home;
    Id location=a.site;
    std::vector<Step> result;
    auto travel=[&](Id target){
        if(location!=target){result.push_back({Action::Travel,target,none,travelMinutes(w,location,target)});location=target;}
    };
    auto leaf=[&](Action action,Minute duration,Id target=none){result.push_back({action,location,target,duration});};
    // HTN compound tasks: obtain food, get home, consume; seek work; fulfil shift.
    auto shop=[&](){travel(w.market.site);leaf(Action::BuyGroceries,12);travel(home);};
    switch(g){
        case Goal::Eat:
            if(a.beliefs.pantry==0)shop();
            else travel(home); // stale pantry belief is checked at execution
            leaf(Action::Meal,25);break;
        case Goal::Rest:travel(home);leaf(Action::Sleep,(w.now%dayMinutes>=21*60||w.now%dayMinutes<5*60)?420:150);break;
        case Goal::Work:
            if(a.employer==none||a.employer>=w.firms.size())return {};
            // Known employer location is structural information, not its current financial status.
            travel(w.firms[a.employer].site);leaf(Action::Work,1,a.employer);break;
        case Goal::Shop:shop();break;
        case Goal::Socialize:{
            // Household members are known identities. Do not inspect remote actors' live location.
            bool familyContact=false;
            if(a.site==home){
                for(auto id:w.occupants.at(home)){
                    auto& other=w.agents[id];
                    auto* executing=other.intention.current();
                    if(id!=a.id&&!other.controlled&&other.chatWith==none&&
                        (other.intention.phase==Phase::Idle||!executing||executing->action==Action::Wait||executing->action==Action::Relax)){
                        familyContact=true;break;
                    }
                }
            }
            travel(familyContact?home:w.park);leaf(Action::Chat,35);break;
        }
        case Goal::Leisure:travel(home);leaf(Action::Relax,55);break;
        case Goal::Wash:travel(home);leaf(Action::Wash,20);break;
        case Goal::FindJob:travel(w.jobOffice);leaf(Action::Apply,30);break;
        case Goal::Wait:leaf(Action::Wait,20);break;
        default:return {};
    }
    return result;
}
}
