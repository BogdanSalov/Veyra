#include "game/game.hpp"
#include <cstdio>
namespace veyra {
Game::Game(const std::filesystem::path& root,size_t residents,std::uint64_t seed){house(root);world.initializeSimulation(residents,seed);district();world.refreshVisitors();}
void Game::input(const Input& i){
    yaw_+=i.mouse.x*.0025f;
    pitch_=std::clamp(pitch_-i.mouse.y*.0025f,-1.35f,1.35f);
    if(i.toggleCamera)thirdPerson_=!thirdPerson_;
    if(i.interact)world.interact();
    if(i.talk)world.talk();
    if(i.wait)world.waitMinutes(60);
    Vec2 forward{std::sin(yaw_),-std::cos(yaw_)},right{std::cos(yaw_),std::sin(yaw_)};
    move_=right*i.walk.x+forward*i.walk.y;
    if(glm::length(move_)>1)move_=glm::normalize(move_);
    speed_=i.sprint?4.8f:2.7f;
}
void Game::tick(float dt){world.movePlayer(move_*speed_*dt);world.tick(dt);}
void Game::person(std::vector<DrawItem>& draws,const Actor& a)const {
    Mat4 base=transform({a.position.x,0,a.position.y},Vec3(1),a.yaw);
    auto shirt=a.name=="Alex"?alexShirt_:a.name=="Mira"?miraShirt_:a.resident==0?playerShirt_:visitorShirt_;
    auto add=[&](Vec3 p,Vec3 scale,MaterialId mat,float swing=0.f){
        Mat4 m=glm::translate(Mat4(1),p);
        m=glm::rotate(m,swing,Vec3(1,0,0));m=glm::scale(m,scale);
        draws.push_back({assets.cube(),mat,base*m});
    };
    float walk=a.activity==Activity::Walking?std::sin(a.walkCycle)*.42f:0;
    add({0,1.58f,0},{.30f,.34f,.30f},skin_);
    add({0,1.09f,0},{.43f,.58f,.25f},shirt);
    for(float s:{-1.f,1.f}){
        add({s*.285f,1.07f,-s*walk*.08f},{.14f,.54f,.15f},skin_,-s*walk);
        add({s*.115f,.4f,s*walk*.11f},{.18f,.72f,.22f},pants_,s*walk);
    }
}
RenderScene Game::snapshot()const{
    RenderScene scene;
    scene.draws=geometry;scene.daylight=world.daylight();
    float angle=(world.minutes-360.f)*6.2831853f/1440.f;
    scene.sunDirection=glm::normalize(Vec3(std::cos(angle),std::max(.18f,std::sin(angle)),.45f));
    const float lamp=1.f-scene.daylight*.5f;
    scene.lights={PointLight{{-3,2.65f,0},6,{1,.78f,.48f},lamp*3.f},
                  PointLight{{3,2.65f,0},6,{.83f,.92f,1},lamp*3.f},
                  PointLight{{14,3.4f,-7},8,{1,.75f,.42f},lamp*2.5f},
                  PointLight{{-15,3.4f,-7},8,{.8f,.9f,1},lamp*2.5f}};
    const auto& state=world.sim().state();const auto& resident=world.sim().agent(0);
    const auto& household=state.households[resident.household];
    auto money=[](life::Money n){return std::to_string(n/100)+"."+ (n%100<10?"0":"")+std::to_string(n%100);};
    auto& hud=scene.hud;hud.location=state.sites[resident.site].name;
    char clock[80];int m=int(world.minutes);std::snprintf(clock,sizeof(clock),"DAY %llu  %02d:%02d",(unsigned long long)(state.now/life::dayMinutes+1),m/60,m%60);
    hud.time=clock;hud.cash="CASH "+money(household.cash);hud.pantry="FOOD "+std::to_string(household.food)+"  DEBT "+money(household.arrears);
    hud.job=resident.employer==life::none?"JOB: UNEMPLOYED":"JOB: "+state.firms[resident.employer].name;
    hud.needs=world.sim().needs(0);hud.message=world.message;
    hud.playerMap=world.player.position;
    constexpr const char* marks[]={"HOME","SHOP","JOB","WORK 1","WORK 2","WORK 3","PARK"};
    for(size_t i=0;i<world.zones.size()&&i<std::size(marks);++i)hud.map.push_back({world.zones[i].center,marks[i]});
    
    if(const auto* step=resident.intention.current();step&&resident.intention.phase==life::Phase::Executing){
        hud.action=life::name(step->action);
        hud.progress=float(state.now-resident.intention.started)/float(std::max(life::Minute(1),resident.intention.due-resident.intention.started));
    }
    if(int s=world.nearbyStation();s>=0){
        hud.prompt="E  "+world.stations[s].name;
        if(world.stations[s].action==life::Action::BuyGroceries)hud.prompt+=" @"+money(state.market.price);
    }
    if(world.player.station>=0)hud.prompt="E  Cancel | T  Wait 1h";
    auto near=[&](const auto& actors){for(auto& a:actors)if(a.visible&&glm::length(a.position-world.player.position)<1.8f&&world.sim().agent(a.resident).site==resident.site){hud.nearby="F  "+a.name;break;}};
    near(world.family);if(hud.nearby.empty())near(world.visitors);
    auto& p=world.player;
    Vec3 origin{p.position.x,1.66f,p.position.y};
    Vec3 direction{std::cos(pitch_)*std::sin(yaw_),std::sin(pitch_),-std::cos(pitch_)*std::cos(yaw_)};
    scene.camera.eye=origin;scene.camera.forward=direction;
    if(thirdPerson_){
        for(float d=.08f;d<=3.1f;d+=.08f){
            Vec3 eye=origin-direction*d+Vec3(0,d*.12f,0);
            if(!world.cameraFree(eye))break;
            scene.camera.eye=eye;
        }
        if(glm::length(scene.camera.eye-origin)>.65f)person(scene.draws,p);
    }
    for(auto& a:world.family)if(a.visible)person(scene.draws,a);
    for(auto& a:world.visitors)person(scene.draws,a);
    if(int st=world.nearbyStation();st>=0){
        auto p=world.stations[st].approach;
        scene.draws.push_back({assets.cube(),marker_,transform({p.x,.025f,p.y},{.65f,.035f,.65f})});
    }
    return scene;
}
std::string Game::status()const{
    char title[512];
    const auto& p=world.player;
    int m=int(world.minutes),s=world.nearbyStation();
    auto interaction=p.station>=0?world.stations[p.station].name: s>=0?"E: "+world.stations[s].name:"Explore";
    const auto town=world.sim().summary();
    const auto& household=world.sim().state().households[0];
    auto activity=[&](life::Id id){const auto& a=world.sim().agent(id);auto* step=a.intention.current();return step?life::name(step->action):"Idle";};
    std::snprintf(title,sizeof(title),"Veyra | Day %llu %02d:%02d | Food %.0f Energy %.0f Fun %.0f Social %.0f Hygiene %.0f | Pantry %d | Alex: %s Mira: %s | City %zu employed %zu | %s | %s",
        static_cast<unsigned long long>(town.time/life::dayMinutes+1),m/60,m%60,p.needs[0],p.needs[1],p.needs[2],p.needs[3],p.needs[4],
        household.food,activity(1),activity(2),town.population,town.employed,interaction.c_str(),thirdPerson_?"Third person":"First person");
    return title;
}
}
