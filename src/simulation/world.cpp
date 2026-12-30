#include "simulation/world.hpp"
#include <stdexcept>
namespace veyra {
void World::initializeSimulation(size_t n,std::uint64_t seed){
    useSimulation(life::Simulation::town(n,seed,true));
}
void World::useSimulation(life::Simulation simulation,bool keepManual){
    auto& s=simulation.state();
    if(s.agents.size()<3||s.firms.size()!=3||!s.agents[0].controlled||s.agents[0].household!=0||
       s.agents[1].household!=s.agents[0].household||
       s.agents[2].household!=s.agents[0].household||
       std::any_of(s.agents.begin()+1,s.agents.end(),[](const auto& a){return a.controlled;}))
        throw std::runtime_error("snapshot is not a playable Veyra household");
    simulation_=std::move(simulation);minuteFraction_=0;
    configureDistrict();
    const auto site=sim().agent(0).site;
    if(site==sim().state().households[0].home)player.position={-2.5f,1.5f};
    else {
        auto it=std::find_if(zones.begin(),zones.end(),[&](auto& z){return z.site==site;});
        if(it==zones.end())throw std::runtime_error("unmapped playable site");
        player.position=it->spawn;
    }
    visitorsUpdated_=life::never;message.clear();
    player.resident=0;player.name=sim().agent(0).name;player.station=-1;
    player.needs=sim().needs(0);
    for(size_t i=0;i<family.size();++i){
        auto& a=family[i];a.resident=life::Id(i+1);a.name=sim().agent(a.resident).name;
        a.projectedToken=life::never;a.path.clear();a.pathIndex=0;a.station=-1;a.wasHome=true;a.departing=false;
        project(a,0);
    }
    minutes=float(sim().state().now%life::dayMinutes);
    // Local visual transforms are not part of the abstract world checkpoint.
    // A pending controlled interaction cannot be resumed at an arbitrary local spawn.
    if(!keepManual)sim().cancelManual(0);refreshVisitors();
}
void World::restorePlayer(Vec2 position,float facing,int station,double fraction){
    if(!std::isfinite(position.x)||!std::isfinite(position.y)||!std::isfinite(facing)||!std::isfinite(fraction)||
       fraction<0||fraction>=1||!free(position)||siteAt(position)!=sim().agent(0).site||station< -1||station>=int(stations.size()))
        throw std::runtime_error("invalid player checkpoint transform");
    const auto& intention=sim().agent(0).intention;
    bool executing=intention.phase==life::Phase::Executing;
    if(executing!=(station>=0))throw std::runtime_error("player checkpoint action mismatch");
    if(station>=0&&(stations[station].site!=sim().agent(0).site||glm::length(position-stations[station].approach)>1.45f))
        throw std::runtime_error("player checkpoint station mismatch");
    player.position=position;player.yaw=facing;player.station=station;
    player.activity=station>=0?Activity::Using:Activity::Idle;
    minuteFraction_=fraction;minutes=float(sim().state().now%life::dayMinutes)+float(fraction);
}
void World::move(Actor& a,Vec2 d) {
    Vec2 old=a.position;
    Vec2 x=a.position+Vec2(d.x,0);if(free(x))a.position=x;
    Vec2 z=a.position+Vec2(0,d.y);if(free(z))a.position=z;
    auto delta=a.position-old;
    if(glm::length(delta)>.0001f){
        a.yaw=std::atan2(delta.x,delta.y);a.walkCycle+=glm::length(delta)*10;
    }
}
void World::movePlayer(Vec2 d) {
    if(glm::length(d)>.001f){
        if(player.station>=0){sim().cancelManual(0);player.station=-1;}
        player.activity=Activity::Walking;move(player,d);
        synchronizePlayerSite();
    }else if(player.station<0)player.activity=Activity::Idle;
}
bool World::occupied(int i,const Actor* except)const {
    if(&player!=except&&player.station==i)return true;
    for(auto& a:family)if(&a!=except&&a.visible&&a.station==i)return true;
    return false;
}
void World::project(Actor& a,float dt){
    const auto& resident=sim().agent(a.resident);
    const auto& state=sim().state();
    a.needs=sim().needs(a.resident);
    for(auto& r:resident.relationships)if(r.other==0){a.relationship=r.trust*100;break;}
    const auto home=state.households.at(state.agents[0].household).home;
    if(resident.site!=home){
        a.visible=false;a.wasHome=false;a.departing=false;a.station=-1;
        a.activity=Activity::Idle;a.path.clear();a.pathIndex=0;a.projectedToken=life::never;
        return;
    }
    bool arrived=!a.wasHome;
    if(arrived){a.position={-2.5f,3.6f};a.wasHome=true;a.visible=true;a.departing=false;}
    if(a.projectedToken!=resident.intention.token||arrived){
        a.projectedToken=resident.intention.token;a.path.clear();a.pathIndex=0;a.station=-1;
        a.visible=true;a.departing=false;
        auto* step=resident.intention.current();
        if(!step||resident.intention.phase!=life::Phase::Executing){a.activity=Activity::Idle;return;}
        std::optional<Need> target;
        switch(step->action){
            case life::Action::Meal:target=Need::Hunger;break;
            case life::Action::Sleep:target=Need::Energy;break;
            case life::Action::Relax:target=Need::Recreation;break;
            case life::Action::Wash:target=Need::Hygiene;break;
            case life::Action::Chat:target=Need::Social;break;
            case life::Action::Travel:
                if(step->site!=home){a.departing=true;a.path=route(a.position,{-2.5f,6.f});}
                break;
            default:break;
        }
        if(target){
            // Local animation prefers a free affordance. It is presentation only;
            // the life scheduler remains authoritative for resource transactions.
            for(int i=0;i<int(stations.size());++i)
                if(stations[i].site==home&&stations[i].need==target&&!occupied(i,&a)){
                    auto path=route(a.position,stations[i].approach);
                    if(!path.empty()){a.station=i;a.path=std::move(path);break;}
                }
        }
        a.activity=a.path.empty()?Activity::Idle:Activity::Walking;
    }
    if(a.pathIndex<a.path.size()){
        auto d=a.path[a.pathIndex]-a.position;float distance=glm::length(d);
        if(distance<.035f)++a.pathIndex;
        else{move(a,d/distance*std::min(distance,dt*1.65f));a.activity=Activity::Walking;}
    }
    if(a.pathIndex>=a.path.size()){
        if(a.departing)a.visible=false; // leave the rendered residential parcel
        a.activity=a.station>=0?Activity::Using:Activity::Idle;
    }
}
void World::tick(float dt) {
    minuteFraction_+=double(dt)*1.5;
    if(minuteFraction_>=1){
        auto delta=static_cast<life::Minute>(minuteFraction_);
        minuteFraction_-=double(delta);sim().advance(delta);
    }
    minutes=float(sim().state().now%life::dayMinutes)+float(minuteFraction_);
    player.needs=sim().needs(0);
    if(player.station>=0&&sim().agent(0).intention.phase!=life::Phase::Executing){
        const auto& memory=sim().agent(0).memory;
        bool failed=!memory.empty()&&memory.back().type==life::EventType::PlanFailed;
        message=(failed?"Failed: ":"Finished: ")+stations[player.station].name;player.station=-1;player.activity=Activity::Idle;
    }
    if(player.station>=0&&glm::length(player.position-stations[player.station].approach)>1.45f){
        sim().cancelManual(0);player.station=-1;player.activity=Activity::Idle;
    }
    for(auto& a:family)project(a,dt);
    if(visitorsUpdated_!=sim().state().now)refreshVisitors();
}
int World::nearbyStation()const {
    int choice=-1;float best=1.45f;
    for(int i=0;i<int(stations.size());++i){
        float len=glm::length(player.position-stations[i].approach);
        if(stations[i].site==sim().agent(0).site&&len<best&&!occupied(i,&player)){best=len;choice=i;}
    }return choice;
}
void World::interact(){
    synchronizePlayerSite();
    if(player.station>=0){sim().cancelManual(0);player.station=-1;player.activity=Activity::Idle;return;}
    int station=nearbyStation();if(station<0)return;
    life::Action action=stations[station].action==life::Action::Count?life::Action::Wait:stations[station].action;
    if(stations[station].action==life::Action::Count)if(auto n=stations[station].need){
        switch(*n){
            case Need::Hunger:action=life::Action::Meal;break;
            case Need::Energy:action=life::Action::Sleep;break;
            case Need::Recreation:action=life::Action::Relax;break;
            case Need::Hygiene:action=life::Action::Wash;break;
            default:break;
        }
    }
    if(sim().manualAction(0,action,stations[station].useMinutes)){
        player.station=station;player.activity=Activity::Using;message="Started: "+stations[station].name;
    }else message="Unavailable: "+stations[station].name;
}
void World::talk(){
    Actor* target=nullptr;float best=1.8f;
    auto search=[&](auto& list){for(auto& a:list)if(a.visible&&sim().agent(a.resident).site==sim().agent(0).site){
        float d=glm::length(a.position-player.position);
        if(d<best){best=d;target=&a;}
    }};
    search(family);search(visitors);
    if(!target){message="No one close enough";return;}
    if(sim().converse(0,target->resident)){player.needs=sim().needs(0);target->needs=sim().needs(target->resident);message="Talked to "+target->name;}
    else message=target->name+" is busy or recently spoke";
}
void World::waitMinutes(life::Minute amount){
    sim().advance(std::min(amount,life::Minute(720)));
    bool busy=player.station>=0;tick(0);if(!busy||player.station>=0)message="Time passed for everyone";
}
life::Id World::siteAt(Vec2 point)const{
    for(const auto& z:zones)
        if(z.site!=sim().state().park&&glm::all(glm::lessThanEqual(glm::abs(point-z.center),z.half)))return z.site;
    return sim().state().park; // streets and park share a public-space site in this prototype
}
void World::synchronizePlayerSite(){
    auto target=siteAt(player.position);
    if(sim().agent(0).site!=target){
        sim().enterSite(0,target);
        player.station=-1;player.activity=Activity::Idle;
        message="Entered "+sim().state().sites[target].name;
    }
}
void World::configureDistrict(){
    const auto& w=sim().state();
    auto home=w.households[0].home;
    zones={
        {home,{0,0},{10,9},{-2.5f,1.5f}},
        {w.market.site,{14,-8},{4,3},{14,-6.7f}},
        {w.jobOffice,{-15,-8},{4,3},{-15,-6.7f}},
        {w.firms[0].site,{-15,12},{4,3},{-15,13.3f}},
        {w.firms[1].site,{0,17},{4,3},{0,18.3f}},
        {w.firms[2].site,{15,12},{4,3},{15,13.3f}},
        {w.park,{-12,2},{3,3},{-12,2}}
    };
    // Existing household affordances, followed by public affordances.
    stations.erase(std::remove_if(stations.begin(),stations.end(),[](const Station& s){return s.action!=life::Action::Count;}),stations.end());
    for(auto& st:stations)st.site=home;
    stations.push_back({"Buy groceries",{14,-7},std::nullopt,12,life::Action::BuyGroceries,w.market.site});
    stations.push_back({"Apply for job",{-15,-7},std::nullopt,20,life::Action::Apply,w.jobOffice});
    stations.push_back({"Park bench",{-12,2},std::nullopt,35,life::Action::Relax,w.park});
    for(size_t i=0;i<w.firms.size();++i)
        stations.push_back({"Work: "+w.firms[i].name,zones[3+i].spawn,std::nullopt,60,life::Action::Work,w.firms[i].site});
}
void World::refreshVisitors(){
    visitorsUpdated_=sim().state().now;visitors.clear();
    const auto& w=sim().state();const auto home=w.households[0].home;
    for(const auto& zone:zones){
        if(zone.site==home)continue;
        std::array<life::Id,6> ids;ids.fill(life::none);
        for(auto id:w.occupants[zone.site])if(id!=0&&id<ids.back()){
            auto at=std::lower_bound(ids.begin(),ids.end(),id);
            std::move_backward(at,ids.end()-1,ids.end());*at=id;
        }
        unsigned slot=0;
        for(auto id:ids){
            if(id==life::none)break;
            // Stable bounded sample of actual occupants, never synthetic residents.
            Vec2 p=zone.spawn+Vec2((float(slot%3)-1.f)*1.15f,float(slot/3)*.65f);
            if(!free(p)||siteAt(p)!=zone.site){if(++slot>=6)break;continue;}
            const auto& r=sim().agent(id);
            Actor a{r.name,p,{.3f,.55f,.45f},sim().needs(id)};a.resident=id;a.visible=true;
            for(const auto& rel:r.relationships)if(rel.other==0){a.relationship=100*rel.trust;break;}
            visitors.push_back(std::move(a));if(++slot>=6)break;
        }
    }
}
float World::daylight()const{
    return std::clamp(.02f+.98f*std::max(0.f,std::sin((minutes-360)/1440*6.283185f)),.02f,1.f);
}
}
