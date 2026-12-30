#include "life/world/scenario.hpp"
#include "life/agents/agent.hpp"
#include <algorithm>
#include <cmath>
#include <random>
#include <stdexcept>
namespace veyra::life {
Money totalMoney(const WorldState& w){
    Money total=w.treasury+w.market.cash;
    for(auto& h:w.households)total+=h.cash;
    for(auto& f:w.firms)total+=f.cash;
    return total;
}
void rebuildOccupancy(WorldState& w){
    w.occupants.assign(w.sites.size(),{});
    for(auto& a:w.agents)w.occupants.at(a.site).push_back(a.id);
}
WorldState makeTown(size_t population,std::uint64_t seed,bool playable){
    if(population<1||population>100000||(playable&&population<3))throw std::invalid_argument("population must be 1..100000 (3+ for playable town)");
    WorldState w;w.seed=seed;
    std::mt19937_64 rng(seed);
    auto roll=[&](unsigned n){return unsigned(rng()%n);};
    auto trait=[&](){return (.15f+float(roll(701))*.001f);};
    auto site=[&](SiteKind kind,Id owner,std::string name,int x,int z){
        Id id=Id(w.sites.size());w.sites.push_back({id,kind,owner,std::move(name),x,z});return id;
    };
    w.market.site=site(SiteKind::Market,none,"Market",5,3);
    w.market.stock=int(population)*5;w.market.targetStock=int(population)*7;
    w.market.price=375;w.market.cash=Money(population)*18000;
    w.park=site(SiteKind::Park,none,"Park",3,1);
    w.jobOffice=site(SiteKind::JobOffice,none,"Job office",4,4);
    for(Id i=0;i<3;++i){
        auto fsite=site(SiteKind::Workplace,i,"Workplace "+std::to_string(i+1),8+int(i)*3,4+int(i));
        unsigned capacity=std::max(1u,unsigned(population)*(i==0?40u:i==1?30u:20u)/100u);
        w.firms.push_back({i,fsite, i==0?"Foundry":i==1?"Services":"Logistics",Money(population)*80000,Money(5000+2000*i),capacity,0,true});
    }
    w.treasury=Money(population)*3000000;
    for(size_t i=0;i<population;){
        Id hid=Id(w.households.size());
        size_t count=(playable&&hid==0)?3:2+roll(2);
        count=std::min(count,population-i);
        Id home=site(SiteKind::Home,hid,"Household "+std::to_string(hid+1),
            int(hid%16),int(hid/16%16));
        Household household{hid,home,Money(50000+roll(40001)),int(count)*4,{}};
        household.dailyBill=850+Money(count)*450;
        for(size_t j=0;j<count;++j,++i){
            Agent a;a.id=Id(i);a.household=hid;a.site=home;a.lastNeeds=w.now;
            a.name=(playable&&i<3)?(i==0?"Player":i==1?"Alex":"Mira"):"Resident "+std::to_string(i+1);
            a.controlled=playable&&i==0;
            a.age=18+roll(45);
            a.personality={trait(),trait(),trait(),trait(),trait()};
            // Persistent ambitions bias the same needs differently for each resident.
            const auto& traits=a.personality;
            std::array<float,4> motives{traits.neuroticism,traits.conscientiousness,traits.extraversion,traits.openness};
            a.aspiration=static_cast<Aspiration>(std::max_element(motives.begin(),motives.end())-motives.begin());
            for(auto& n:a.needs)n=42+float(roll(50));
            if(playable&&i==1)a.needs={35,85,65,72,80};
            if(playable&&i==2)a.needs={85,30,75,68,80};
            if(!a.controlled&&!(playable&&i<3)&&roll(100)<70){
                auto first=roll(unsigned(w.firms.size()));
                for(unsigned k=0;k<w.firms.size();++k){
                    auto& f=w.firms[(first+k)%w.firms.size()];
                    if(f.assigned>=f.capacity)continue;
                    ++f.assigned;a.employer=f.id;
                    a.beliefs.jobs.push_back({f.id,true,f.capacity-f.assigned,f.wage,w.now});
                    break;
                }
            }
            household.members.push_back(a.id);w.agents.push_back(std::move(a));
        }
        w.households.push_back(std::move(household));
    }
    for(auto& h:w.households)for(auto id:h.members)for(auto other:h.members)if(id!=other)relation(w.agents[id],other,true);
    rebuildOccupancy(w);
    for(auto& a:w.agents)observe(w,a);
    w.initialMoney=totalMoney(w);
    return w;
}
void validateWorld(const WorldState& w){
    auto require=[](bool yes,const char* what){if(!yes)throw std::runtime_error(what);};
    require(!w.agents.empty()&&w.agents.size()<=100000,"invalid population");
    require(w.market.site<w.sites.size()&&w.park<w.sites.size()&&w.jobOffice<w.sites.size(),"invalid city sites");
    require(w.occupants.size()==w.sites.size(),"invalid occupancy index");
    require(w.treasury>=0&&w.market.cash>=0&&w.market.stock>=0&&w.market.targetStock>0&&w.market.price>0,"invalid market");
    std::vector<unsigned> membership(w.agents.size()),occupancy(w.agents.size()),jobs(w.firms.size());
    for(size_t i=0;i<w.sites.size();++i)require(w.sites[i].id==i&&w.sites[i].kind<SiteKind::Count,"invalid site");
    for(size_t i=0;i<w.households.size();++i){
        auto& h=w.households[i];require(h.id==i&&h.home<w.sites.size()&&h.cash>=0&&h.food>=0&&h.dailyBill>=0&&h.arrears>=0&&h.earnings>=0&&h.spending>=0,"invalid household");
        require(w.sites[h.home].kind==SiteKind::Home&&w.sites[h.home].owner==i,"invalid home owner");
        for(auto id:h.members){require(id<w.agents.size()&&w.agents[id].household==i,"invalid household member");++membership[id];}
    }
    for(size_t i=0;i<w.occupants.size();++i)for(auto id:w.occupants[i]){
        require(id<w.agents.size()&&w.agents[id].site==i,"invalid site occupant");++occupancy[id];
    }
    for(size_t i=0;i<w.agents.size();++i){
        const auto& a=w.agents[i];
        require(a.id==i&&a.household<w.households.size()&&a.site<w.sites.size()&&membership[i]==1&&occupancy[i]==1,"invalid resident");
        require(a.employer==none||a.employer<w.firms.size(),"invalid employer");
        require(a.aspiration<Aspiration::Count,"invalid aspiration");
        if(a.chatWith!=none){
            require(a.chatWith<w.agents.size()&&a.chatWith!=a.id&&w.agents[a.chatWith].chatWith==a.id&&w.agents[a.chatWith].site==a.site,"invalid conversation reservation");
            auto chatting=[](const Agent& x){return x.intention.phase==Phase::Executing&&x.intention.current()&&x.intention.current()->action==Action::Chat;};
            require(chatting(a)||chatting(w.agents[a.chatWith]),"orphan conversation reservation");
        }
        if(a.employer!=none)++jobs[a.employer];
        require(a.lastNeeds<=w.now,"future needs timestamp");
        for(auto n:a.needs)require(std::isfinite(n)&&n>=0&&n<=100,"invalid need");
        const auto& p=a.personality;
        for(float t:{p.openness,p.conscientiousness,p.extraversion,p.agreeableness,p.neuroticism})
            require(std::isfinite(t)&&t>=0&&t<=1,"invalid personality trait");
        require(a.intention.goal<Goal::Count&&a.intention.cursor<=a.intention.plan.size(),"invalid intention");
        require(a.intention.phase==Phase::Idle||a.intention.phase==Phase::Executing,"invalid activity phase");
        require(a.intention.phase!=Phase::Executing||(a.intention.current()&&a.intention.due>=w.now&&a.intention.started<=w.now),"invalid executing action");
        for(auto& s:a.intention.plan)require(s.action<Action::Count&&s.site<w.sites.size()&&s.duration>0,"invalid plan step");
        for(auto& r:a.relationships)require(r.other<w.agents.size()&&r.other!=i&&std::isfinite(r.trust)&&r.trust>=0&&r.trust<=1,"invalid social edge");
        for(auto& m:a.memory)require(m.time<=w.now&&m.type<EventType::Count,"invalid memory");
        for(auto& b:a.beliefs.jobs)require(b.firm<w.firms.size(),"invalid job belief");
    }
    for(size_t i=0;i<w.firms.size();++i){
        auto& f=w.firms[i];
        require(f.id==i&&f.site<w.sites.size()&&f.cash>=0&&f.wage>0&&f.assigned==jobs[i]&&f.assigned<=f.capacity,"invalid firm");
    }
    require(totalMoney(w)==w.initialMoney,"money conservation violated");
}
}
