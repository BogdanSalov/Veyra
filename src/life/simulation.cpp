#include "life/simulation.hpp"
#include "life/world/scenario.hpp"
#include "life/world/economy.hpp"
#include "life/agents/agent.hpp"
#include "life/planning/utility.hpp"
#include "life/planning/htn.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>
namespace veyra::life {
Simulation::Simulation(WorldState state):world_(std::move(state)){
    rebuildOccupancy(world_);validateWorld(world_);
    for(auto& a:world_.agents)if(!a.controlled)scheduler_.push(world_.now+a.id%5,ScheduleKind::Wake,a.id,a.intention.token);
    scheduler_.push((world_.now/dayMinutes+1)*dayMinutes,ScheduleKind::Daily);
}
Simulation Simulation::town(size_t n,std::uint64_t seed,bool playable){return Simulation(makeTown(n,seed,playable));}
Needs Simulation::needs(Id id)const{return needsAt(agent(id),world_.now);}
void Simulation::record(EventType type,Id actor,Id subject,std::int64_t value){
    if(world_.recentEvents.size()>=4096)world_.recentEvents.pop_front();
    world_.recentEvents.push_back({world_.now,type,actor,subject,value});
    if(actor!=none)remember(world_.agents.at(actor),world_.now,type,subject,value);
}
void Simulation::relocate(Agent& a,Id target){
    auto& from=world_.occupants.at(a.site);
    auto it=std::find(from.begin(),from.end(),a.id);
    if(it==from.end())throw std::runtime_error("resident missing from location");
    *it=from.back();from.pop_back();a.site=target;
    world_.occupants.at(target).push_back(a.id);observe(world_,a);
}
void Simulation::loseJob(Agent& a){
    Id old=a.employer;if(releaseJob(world_,a))record(EventType::JobLost,a.id,old);
}
void Simulation::finish(Agent& a,Minute delay){
    auto token=a.intention.token+1;
    a.intention=Intention{};a.intention.token=token;
    if(!a.controlled)scheduler_.push(world_.now+std::max(Minute(1),delay),ScheduleKind::Wake,a.id,token);
}
void Simulation::fail(Agent& a){
    auto goal=a.intention.goal;
    if(a.intention.current()&&a.intention.current()->action==Action::Chat)releaseChat(a);
    ++a.failedPlans;++world_.metrics.failures;
    record(EventType::PlanFailed,a.id,static_cast<Id>(goal));
    // Stale knowledge is replaced with local observations before reconsidering.
    observe(world_,a);a.cooldown[goalIndex(goal)]=world_.now+(goal==Goal::FindJob?120:goal==Goal::Work?45:25);
    finish(a,2);
}
bool Simulation::canChat(const Agent& a,const Agent& b)const{
    if(a.id==b.id||a.site!=b.site)return false;
    if((a.chatWith!=none&&a.chatWith!=b.id)||(b.chatWith!=none&&b.chatWith!=a.id))return false;
    const auto* current=b.intention.current();
    return !current||b.intention.phase!=Phase::Executing||
        (current->action==Action::Wait||current->action==Action::Relax||current->action==Action::Chat);
}
void Simulation::releaseChat(Agent& a){
    if(a.chatWith==none)return;
    auto& partner=world_.agents.at(a.chatWith);
    if(partner.chatWith==a.id)partner.chatWith=none;
    a.chatWith=none;
}
bool Simulation::converse(Id first,Id second){
    if(first>=world_.agents.size()||second>=world_.agents.size())return false;
    auto& a=world_.agents[first];auto& b=world_.agents[second];
    if(!canChat(a,b))return false;
    if(a.controlled)for(const auto& r:a.relationships)if(r.other==b.id&&r.lastContact!=never&&world_.now-r.lastContact<15)return false;
    updateNeeds(a,world_.now);updateNeeds(b,world_.now);
    restoreNeed(a,Need::Social,42);restoreNeed(b,Need::Social,24);
    auto connect=[&](Agent& actor,Id other){
        auto& r=relation(actor,other,actor.household==world_.agents[other].household);
        float affinity=.004f+.012f*actor.personality.agreeableness;
        r.affection=std::min(1.f,r.affection+affinity);
        r.trust=std::min(1.f,r.trust+affinity*.6f);
        r.familiarity=std::min(1.f,r.familiarity+.025f);r.lastContact=world_.now;
    };
    connect(a,b.id);connect(b,a.id);++a.conversations;++b.conversations;++world_.metrics.conversations;
    record(EventType::Talked,a.id,b.id);remember(b,world_.now,EventType::Talked,a.id);return true;
}
bool Simulation::start(Agent& a){
    auto& intention=a.intention;
    if(intention.cursor>=intention.plan.size()){finish(a);return true;}
    auto& s=intention.plan[intention.cursor];
    const auto home=world_.households.at(a.household).home;
    bool valid=true;
    if(s.action!=Action::Travel&&s.site!=a.site)valid=false;
    if(valid)switch(s.action){
        case Action::Travel:valid=s.site<world_.sites.size();s.duration=valid?travelMinutes(world_,a.site,s.site):1;break;
        case Action::Meal:valid=a.site==home&&world_.households[a.household].food>0;break;
        case Action::Sleep:case Action::Wash:valid=a.site==home;break;
        case Action::Relax:valid=a.site==home||a.site==world_.park;break;
        case Action::BuyGroceries:valid=a.site==world_.market.site&&world_.market.stock>0&&world_.households[a.household].cash>=world_.market.price;break;
        case Action::Work:{
            valid=a.employer!=none&&a.employer==s.subject&&s.subject<world_.firms.size();
            if(valid){
                auto& f=world_.firms[s.subject];Minute time=world_.now%dayMinutes;
                if(!f.active){loseJob(a);valid=false;}
                else{
                    valid=a.site==f.site&&time<16*60&&a.lastShiftDay!=world_.now/dayMinutes;
                    if(valid)s.duration=17*60-time;
                }
            }break;
        }
        case Action::Chat:{
            valid=false;Id target=none;float best=-1000.f;
            for(auto id:world_.occupants[a.site]){
                auto& other=world_.agents[id];
                if(other.controlled||!canChat(a,other)||(s.subject!=none&&id!=s.subject))continue;
                float score=2.f-std::abs(a.personality.extraversion-other.personality.extraversion);
                score+=other.household==a.household?1.5f:0;
                for(auto& r:a.relationships)if(r.other==id){
                    score+=2*r.trust+2*r.affection+r.familiarity;
                    if(r.lastContact!=never&&world_.now-r.lastContact<160)score-=4;
                    break;
                }
                // deterministic novelty / tie-breaker, not a shared global random stream
                std::uint32_t hash=(a.id*2654435761u)^(id*2246822519u)^std::uint32_t(world_.now/60);
                score+=float(hash%101)*.002f;
                if(score>best||(score==best&&id<target)){best=score;target=id;}
            }
            if(target!=none){s.subject=target;valid=true;a.chatWith=target;world_.agents[target].chatWith=a.id;}break;
        }
        case Action::Apply:valid=a.site==world_.jobOffice;break;
        case Action::Wait:break;
        default:valid=false;
    }
    if(!valid){fail(a);return false;}
    // Preconditions verified against authority at dispatch; completion re-verifies resources.
    intention.phase=Phase::Executing;intention.started=world_.now;intention.due=world_.now+std::max(Minute(1),s.duration);
    scheduler_.push(intention.due,ScheduleKind::Complete,a.id,++intention.token);
    return true;
}
void Simulation::decide(Agent& a){
    if(a.controlled)return;
    if(a.chatWith!=none){
        const auto& other=world_.agents.at(a.chatWith);
        scheduler_.push(std::max(world_.now+1,other.intention.due+1),ScheduleKind::Wake,a.id,a.intention.token);
        return;
    }
    updateNeeds(a,world_.now);observe(world_,a);
    // Visiting a closed employer reveals stale employment information.
    if(a.employer!=none&&a.site==world_.firms[a.employer].site&&!world_.firms[a.employer].active)loseJob(a);
    for(auto d:desires(world_,a)){
        auto leaves=plan(world_,a,d.goal);if(leaves.empty())continue;
        auto token=a.intention.token;
        a.intention=Intention{};a.intention.token=token;a.intention.goal=d.goal;a.intention.score=d.score;a.intention.plan=std::move(leaves);
        ++world_.metrics.decisions;record(EventType::GoalChosen,a.id,static_cast<Id>(d.goal),std::int64_t(std::lround(d.score*100)));
        start(a);return;
    }
    finish(a,10);
}
void Simulation::complete(Agent& a){
    auto& intent=a.intention;if(intent.phase!=Phase::Executing||!intent.current())return;
    auto s=*intent.current();Minute duration=world_.now-intent.started;
    updateNeeds(a,world_.now);
    auto& h=world_.households.at(a.household);
    bool valid=s.action==Action::Travel||a.site==s.site;
    if(valid)switch(s.action){
        case Action::Travel:
            relocate(a,s.site);++world_.metrics.travels;record(EventType::Travelled,a.id,s.site);break;
        case Action::Meal:
            if(h.food<=0){valid=false;break;}
            --h.food;++a.meals;++world_.metrics.meals;restoreNeed(a,Need::Food,74);
            record(EventType::Ate,a.id,a.household,1);break;
        case Action::Sleep:restoreNeed(a,Need::Energy,float(duration)*.31f);record(EventType::Slept,a.id,none,duration);break;
        case Action::Work:{
            if(a.employer==none||a.employer!=s.subject||!world_.firms[a.employer].active){
                if(a.employer!=none&&!world_.firms[a.employer].active)loseJob(a);
                valid=false;break;
            }
            Minute day=intent.started/dayMinutes;
            Minute workStart=std::max(intent.started,day*dayMinutes+9*60);
            Minute worked=world_.now>workStart?world_.now-workStart:0;
            auto paid=finishShift(world_,a,worked);a.lastShiftDay=day;
            record(EventType::Worked,a.id,a.employer,paid);break;
        }
        case Action::BuyGroceries:{
            int bought=buyGroceries(world_,a);
            if(!bought){valid=false;break;}
            record(EventType::Purchased,a.id,world_.market.site,bought);break;
        }
        case Action::Chat:valid=converse(a.id,s.subject);releaseChat(a);break;
        case Action::Relax:restoreNeed(a,Need::Fun,float(duration)*1.05f);record(EventType::Relaxed,a.id,none,duration);break;
        case Action::Wash:restoreNeed(a,Need::Hygiene,float(duration)*4.5f);record(EventType::Washed,a.id);break;
        case Action::Apply:{
            if(a.employer!=none&&!world_.firms[a.employer].active)loseJob(a);
            Id firm=applyForJob(world_,a);
            if(firm==none){valid=false;break;}
            record(EventType::Hired,a.id,firm);break;
        }
        case Action::Wait:record(EventType::Waited,a.id);break;
        default:valid=false;
    }
    if(!valid){fail(a);return;}
    ++world_.metrics.actions;observe(world_,a);
    ++intent.cursor;intent.phase=Phase::Idle;
    if(intent.cursor>=intent.plan.size()){finish(a);return;}
    // Re-evaluate critical physiology between leaves rather than interrupting atomic transactions.
    if(!a.controlled){
        bool hungry=a.needs[needIndex(Need::Food)]<8&&intent.goal!=Goal::Eat;
        bool exhausted=a.needs[needIndex(Need::Energy)]<7&&intent.goal!=Goal::Rest;
        if(hungry||exhausted){finish(a);return;}
    }
    start(a);
}
void Simulation::dispatch(Scheduled e){
    switch(e.kind){
        case ScheduleKind::Daily:{
            auto units=dailyMarket(world_);if(units)record(EventType::Restocked,none,world_.market.site,units);
            auto paid=dailyHouseholdBills(world_);if(paid)record(EventType::BillsPaid,none,none,paid);
            scheduler_.push(world_.now+dayMinutes,ScheduleKind::Daily);break;
        }
        case ScheduleKind::CloseFirm:
            if(e.id<world_.firms.size()&&world_.firms[e.id].active){
                world_.firms[e.id].active=false;++world_.metrics.closures;
                record(EventType::FirmClosed,none,e.id,world_.firms[e.id].assigned);
                // No omniscient update of remote individual beliefs.
            }break;
        case ScheduleKind::Wake:case ScheduleKind::Complete:{
            if(e.id>=world_.agents.size())throw std::runtime_error("invalid scheduled actor");
            auto& a=world_.agents[e.id];
            if(a.intention.token!=e.token)break;
            if(e.kind==ScheduleKind::Wake){if(a.intention.phase==Phase::Idle)decide(a);}
            else complete(a);break;
        }
        default:throw std::runtime_error("invalid scheduled event");
    }
}
void Simulation::runUntil(Minute target){
    if(target<world_.now)throw std::invalid_argument("simulation cannot go backward");
    while(!scheduler_.empty()&&scheduler_.next().due<=target){
        auto e=scheduler_.pop();
        if(e.due<world_.now)throw std::runtime_error("scheduler time regression");
        world_.now=e.due;dispatch(e);
    }
    world_.now=target;
}
void Simulation::advance(Minute amount){
    if(amount>never-world_.now-dayMinutes)throw std::invalid_argument("time overflow");
    runUntil(world_.now+amount);
}
void Simulation::scheduleClosure(Id firm,Minute at){
    if(firm>=world_.firms.size()||at<world_.now)throw std::invalid_argument("invalid closure");
    scheduler_.push(at,ScheduleKind::CloseFirm,firm);
}
bool Simulation::manualAction(Id id,Action action,Minute duration){
    if(id>=world_.agents.size())return false;
    auto& a=world_.agents[id];if(!a.controlled)return false;
    if(action>=Action::Count||action==Action::Travel||action==Action::Chat)return false;
    cancelManual(id);updateNeeds(a,world_.now);observe(world_,a);
    if(!duration)duration=action==Action::Meal?25:action==Action::Sleep?90:action==Action::Relax?40:action==Action::Wash?20:15;
    if(duration>480)return false;
    auto& intent=a.intention;intent.manual=true;
    intent.goal=action==Action::Meal?Goal::Eat:action==Action::Sleep?Goal::Rest:action==Action::Relax?Goal::Leisure:action==Action::Wash?Goal::Wash:action==Action::Work?Goal::Work:action==Action::BuyGroceries?Goal::Shop:action==Action::Apply?Goal::FindJob:Goal::Wait;
    intent.plan={{action,a.site,action==Action::Work?a.employer:none,duration}};return start(a);
}
bool Simulation::enterSite(Id id,Id site){
    if(id>=world_.agents.size()||site>=world_.sites.size())return false;
    auto& a=world_.agents[id];if(!a.controlled)return false;
    if(site==a.site)return true;
    if(world_.sites[site].kind==SiteKind::Home&&world_.sites[site].owner!=a.household)return false;
    cancelManual(id);updateNeeds(a,world_.now);relocate(a,site);
    ++world_.metrics.travels;record(EventType::Travelled,id,site);
    if(a.employer!=none&&site==world_.firms[a.employer].site&&!world_.firms[a.employer].active)loseJob(a);
    return true;
}
void Simulation::cancelManual(Id id){
    auto& a=world_.agents.at(id);if(a.controlled&&a.intention.phase==Phase::Executing)finish(a);
}
Summary Simulation::summary()const{
    Summary s;s.time=world_.now;s.population=world_.agents.size();s.metrics=world_.metrics;
    for(auto& a:world_.agents){
        if(a.employer!=none&&world_.firms[a.employer].active)++s.employed;else ++s.unemployed;
        if(a.site==world_.households[a.household].home)++s.atHome;
        if(a.intention.phase==Phase::Executing&&a.intention.current()&&a.intention.current()->action==Action::Travel)++s.travelling;
        auto n=needsAt(a,world_.now);s.food+=n[0];s.energy+=n[1];s.fun+=n[2];s.social+=n[3];s.hygiene+=n[4];
    }
    float n=float(s.population);s.food/=n;s.energy/=n;s.fun/=n;s.social/=n;s.hygiene/=n;
    for(auto& h:world_.households){s.householdCash+=h.cash;s.householdArrears+=h.arrears;s.groceries+=h.food;}
    for(auto& f:world_.firms)s.firmCash+=f.cash;
    s.marketCash=world_.market.cash;s.treasury=world_.treasury;s.marketStock=world_.market.stock;s.totalMoney=totalMoney(world_);return s;
}
void Simulation::validate()const{
    validateWorld(world_);
    auto entries=scheduler_.ordered();std::vector<unsigned> live(world_.agents.size());
    unsigned daily=0;
    for(auto& e:entries){
        if(e.due<world_.now||e.kind>=ScheduleKind::Count)throw std::runtime_error("bad scheduled event");
        if(e.kind==ScheduleKind::Daily)++daily;
        if(e.kind==ScheduleKind::CloseFirm&&e.id>=world_.firms.size())throw std::runtime_error("bad scheduled closure");
        if(e.kind==ScheduleKind::Wake||e.kind==ScheduleKind::Complete){
            if(e.id>=world_.agents.size())throw std::runtime_error("bad scheduled actor");
            auto& a=world_.agents[e.id];
            if(e.token==a.intention.token){
                if((e.kind==ScheduleKind::Complete)!=(a.intention.phase==Phase::Executing))throw std::runtime_error("action/scheduler mismatch");
                ++live[e.id];
            }
        }
    }
    if(daily!=1)throw std::runtime_error("daily tick not unique");
    for(auto& a:world_.agents)if(live[a.id]!=(a.controlled&&a.intention.phase==Phase::Idle?0u:1u))throw std::runtime_error("resident has missing or duplicate schedule");
}
}
