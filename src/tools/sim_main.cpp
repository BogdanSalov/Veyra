#include "life/simulation.hpp"
#include "life/world/scenario.hpp"
#include <chrono>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string_view>
using namespace veyra::life;
static void row(std::ostream& out,const Summary& s){
    out<<s.time<<','<<s.population<<','<<s.employed<<','<<s.unemployed<<','<<s.atHome<<','<<s.travelling<<','
       <<std::fixed<<std::setprecision(2)<<s.food<<','<<s.energy<<','<<s.fun<<','<<s.social<<','<<s.hygiene<<','
       <<s.householdCash<<','<<s.firmCash<<','<<s.marketCash<<','<<s.treasury<<','<<s.totalMoney<<','
       <<s.groceries<<','<<s.marketStock<<','<<s.metrics.meals<<','<<s.metrics.shifts<<','<<s.metrics.purchases<<','
       <<s.metrics.conversations<<','<<s.metrics.hires<<','<<s.metrics.jobLosses<<','<<s.metrics.closures<<','
       <<s.metrics.failures<<','<<s.metrics.decisions<<','<<s.metrics.actions<<','<<s.householdArrears<<','<<s.metrics.billsPaid<<'\n';
}
int main(int argc,char** argv){
    try{
        size_t population=100;std::uint64_t seed=42,days=7;Id trace=none,closeFirm=0;Minute closeDay=never;
        std::filesystem::path save,load,csv,events;
        for(int i=1;i<argc;++i){
            std::string_view arg=argv[i];auto next=[&](){if(++i>=argc)throw std::invalid_argument("missing CLI argument");return argv[i];};
            if(arg=="--population")population=std::stoull(next());
            else if(arg=="--seed")seed=std::stoull(next());
            else if(arg=="--days")days=std::stoull(next());
            else if(arg=="--trace")trace=Id(std::stoul(next()));
            else if(arg=="--close-day")closeDay=std::stoull(next());
            else if(arg=="--close-firm")closeFirm=Id(std::stoul(next()));
            else if(arg=="--save")save=next();
            else if(arg=="--load")load=next();
            else if(arg=="--csv")csv=next();
            else if(arg=="--events")events=next();
            else if(arg=="--help"){
                std::cout<<"veyra_simulate [--population N] [--seed N] [--days N] [--close-day N --close-firm ID]\n"
                  "               [--trace ID] [--csv FILE] [--events FILE] [--save FILE | --load FILE]\n";
                return 0;
            }else throw std::invalid_argument("unknown option "+std::string(arg));
        }
        if(days>36500)throw std::invalid_argument("maximum simulation duration is 36500 days");
        auto sim=load.empty()?Simulation::town(population,seed):Simulation::load(load);
        if(closeDay!=never){
            if(closeDay>36500)throw std::invalid_argument("closure day too large");
            sim.scheduleClosure(closeFirm,sim.state().now+closeDay*dayMinutes);
        }
        std::ofstream report;
        if(!csv.empty()){
            report.open(csv);if(!report)throw std::runtime_error("cannot write report");
            report<<"minute,population,employed,unemployed,at_home,travelling,food,energy,fun,social,hygiene,household_cash_cents,firm_cash_cents,market_cash_cents,treasury_cents,total_money_cents,household_food,market_stock,meals,shifts,purchases,conversations,hires,job_losses,closures,plan_failures,decisions,actions,household_arrears_cents,bills_paid_cents\n";
            row(report,sim.summary());
        }
        auto start=std::chrono::steady_clock::now();
        for(std::uint64_t day=0;day<days;++day){sim.advance(dayMinutes);if(report.is_open())row(report,sim.summary());}
        sim.advance(0);sim.validate();
        double seconds=std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();
        if(!save.empty())sim.save(save);
        if(!events.empty()){
            std::ofstream out(events);if(!out)throw std::runtime_error("cannot write event CSV");
            out<<"minute,event,actor,subject,value\n";
            for(auto& e:sim.state().recentEvents)out<<e.time<<','<<name(e.type)<<','<<(e.actor==none?-1:std::int64_t(e.actor))<<','<<(e.subject==none?-1:std::int64_t(e.subject))<<','<<e.value<<'\n';
        }
        auto s=sim.summary();std::cout<<std::fixed<<std::setprecision(2)
            <<"Residents: "<<s.population<<" | elapsed simulation days: "<<days<<" | clock: "<<s.time<<" min\n"
            <<"Employment: "<<s.employed<<" employed, "<<s.unemployed<<" unemployed; at home: "<<s.atHome<<"\n"
            <<"Decisions: "<<s.metrics.decisions<<" | completed actions: "<<s.metrics.actions<<" | replans: "<<s.metrics.failures<<"\n"
            <<"Meals: "<<s.metrics.meals<<" | shifts: "<<s.metrics.shifts<<" | purchases: "<<s.metrics.purchases
            <<" | conversations: "<<s.metrics.conversations<<"\n"
            <<"Hires: "<<s.metrics.hires<<" | job losses observed: "<<s.metrics.jobLosses<<" | closed firms: "<<s.metrics.closures<<"\n"
            <<"Household bills paid: "<<s.metrics.billsPaid<<" cents | arrears: "<<s.householdArrears<<" cents\n"
            <<"Needs: food "<<s.food<<", energy "<<s.energy<<", fun "<<s.fun<<", social "<<s.social<<", hygiene "<<s.hygiene<<"\n"
            <<"Money conserved: "<<s.totalMoney<<" cents (initial "<<sim.state().initialMoney
            <<") | pending events: "<<sim.pendingEvents()<<"\n"
            <<"Wall time: "<<seconds<<" s | digest: "<<std::hex<<sim.digest()<<std::dec<<"\n";
        if(trace!=none){
            auto& a=sim.agent(trace);
            std::cout<<"Trace "<<a.id<<" ("<<a.name<<"): aspiration "<<name(a.aspiration)<<", goal "<<name(a.intention.goal)<<", site "<<sim.state().sites.at(a.site).name<<"\n";
            for(auto& m:a.memory)std::cout<<m.time<<' '<<name(m.type)<<" subject="<<m.subject<<" value="<<m.value<<'\n';
        }
        return 0;
    }catch(const std::exception& e){std::cerr<<"veyra_simulate: "<<e.what()<<'\n';return 1;}
}
