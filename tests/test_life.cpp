#include "life/simulation.hpp"
#include "life/world/scenario.hpp"
#include "life/agents/agent.hpp"
#include "life/planning/htn.hpp"
#include <chrono>
#include <filesystem>
#include <iostream>
#include <stdexcept>
using namespace veyra::life;
static void check(bool ok,const char* what){if(!ok)throw std::runtime_error(what);}
int main(){
    try{
        auto a=Simulation::town(120,42),b=Simulation::town(120,42),different=Simulation::town(120,43);
        check(a.digest()!=different.digest(),"seed variation");
        a.advance(7*dayMinutes);
        for(int d=0;d<7;++d)b.advance(dayMinutes);
        a.validate();b.validate();
        check(a.digest()==b.digest(),"event result depends on advance chunk size");
        const auto sum=a.summary();
        check(sum.metrics.meals>500&&sum.metrics.shifts>100&&sum.metrics.purchases>50,"independent population did not eat/work/shop");
        check(sum.metrics.conversations>50&&sum.metrics.hires>0,"independent social/hiring activity missing");
        check(sum.totalMoney==a.state().initialMoney,"ledger money not conserved");
        std::cout<<"PASS: deterministic 120-person town, 7 days, without player\n";

        // Simultaneous meals contend for actual household food, not a copied belief.
        auto tiny=makeTown(2,7);
        tiny.households[0].food=1;
        for(auto& p:tiny.agents){
            p.needs={5,95,95,95,95};p.beliefs.pantry=1;
            if(p.employer!=none){--tiny.firms[p.employer].assigned;p.employer=none;}
        }
        Simulation race(std::move(tiny));race.advance(30);race.validate();
        check(race.state().households[0].food==0&&race.summary().metrics.meals==1,"atomic food contention");
        check(race.summary().metrics.failures>=1,"stale pantry plan did not fail");
        std::cout<<"PASS: atomic resource contention and plan failure\n";

        auto shock=Simulation::town(80,12);
        Id employee=none;
        for(auto& p:shock.state().agents)if(p.employer==0){employee=p.id;break;}
        check(employee!=none,"fixture lacks employee");
        bool knew=false;
        for(auto& x:shock.agent(employee).beliefs.jobs)if(x.firm==0)knew=x.open;
        check(knew,"fixture lacks employer belief");
        shock.scheduleClosure(0,shock.state().now+1);shock.advance(2);
        check(!shock.state().firms[0].active,"firm closure not applied");
        bool stale=false;
        for(auto& x:shock.agent(employee).beliefs.jobs)if(x.firm==0)stale=x.open;
        check(stale,"remote agent magically learned closure");
        shock.advance(5*dayMinutes);shock.validate();
        check(shock.summary().metrics.jobLosses>0&&shock.summary().metrics.hires>0,"closure aftermath missing");
        std::cout<<"PASS: closure changes authority before remote belief, job search adapts\n";

        auto playable=Simulation::town(12,42,true);
        check(playable.agent(0).controlled&&playable.agent(0).intention.plan.empty(),"manual player not registered");
        auto before=playable.needs(0)[0];
        check(playable.manualAction(0,Action::Meal,10),"manual meal start");
        playable.advance(10);
        check(playable.needs(0)[0]>before,"manual meal did not restore food");
        check(playable.agent(0).intention.phase==Phase::Idle,"manual player became autonomous");
        check(playable.manualAction(0,Action::Sleep,90),"manual sleep start");
        playable.cancelManual(0);playable.advance(100);playable.validate();
        check(playable.agent(0).intention.phase==Phase::Idle,"stale event revived cancelled player action");
        auto home=playable.state().households[0].home;
        check(playable.agent(0).site==home,"player moved autonomously");
        std::cout<<"PASS: externally controlled player, manual commands, cancellation\n";

        auto contact=Simulation::town(5,42,true);
        float original=contact.agent(0).relationships[0].trust;
        check(contact.converse(0,1),"household conversation failed");
        check(contact.agent(0).relationships[0].trust>original,"relationship did not evolve");
        check(contact.agent(1).relationships[0].lastContact==contact.state().now,"conversation not reciprocal");
        check(contact.agent(1).memory.back().type==EventType::Talked,"memory absent");
        std::cout<<"PASS: reciprocal relationship and memory\n";

        auto persisted=Simulation::town(50,999);persisted.scheduleClosure(0,persisted.state().now+1000);persisted.advance(321);
        auto path=std::filesystem::temp_directory_path()/("veyra-life-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".bin");
        persisted.save(path);auto loaded=Simulation::load(path);std::filesystem::remove(path);
        check(loaded.digest()==persisted.digest(),"snapshot differs at load");
        persisted.advance(4*dayMinutes);loaded.advance(4*dayMinutes);
        check(loaded.digest()==persisted.digest(),"future diverged after save/load");
        std::cout<<"PASS: exact checkpoint roundtrip and future replay\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<'\n';return 1;}
}
