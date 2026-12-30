#include "game/game.hpp"
#include <iostream>
namespace veyra {
void Game::house(const std::filesystem::path& root) {
    auto material=[&](std::string name,Vec4 color,const char* texture=nullptr,float repeat=1.f){
        Material m{name,color};
        if(texture)m.albedo=assets.loadImage(root/"textures"/texture);
        m.uvScale=repeat;
        return assets.addMaterial(m);
    };
    auto wall=material("warm plaster",{.89f,.86f,.78f,1});
    auto floor=material("oak floor",{.85f,.77f,.65f,1},"wood.png",4);
    auto wood=material("dark oak",{.46f,.33f,.23f,1},"wood.png");
    auto grass=material("lawn",{.57f,.76f,.49f,1},"grass.png",16);
    auto tiles=material("tile",{.79f,.81f,.80f,1},"tile.png",4);
    auto stone=material("concrete",{.48f,.49f,.48f,1});
    auto blue=material("blue linen",{.15f,.34f,.48f,1});
    auto textile=material("cream linen",{.88f,.86f,.79f,1});
    auto metal=material("appliance",{.83f,.85f,.87f,1});
    auto black=material("monitor",{.025f,.04f,.06f,1});
    Material warmLamp{"warm light fixture",{.87f,.76f,.55f,1}};warmLamp.emissive={2.8f,1.9f,.9f};
    Material coolLamp{"cool light fixture",{.75f,.84f,.95f,1}};coolLamp.emissive={1.5f,2.2f,3.0f};
    auto lampWarm=assets.addMaterial(warmLamp),lampCool=assets.addMaterial(coolLamp);
    auto foliage=material("foliage",{.10f,.33f,.11f,1});
    auto box=[&](Vec3 p,Vec3 size,MaterialId mat,bool solid=false){
        geometry.push_back({assets.cube(),mat,transform(p,size)});
        if(solid)world.obstacles.push_back({p,size*.5f});
    };
    box({0,-.15f,0},{22,.28f,22},grass);
    box({-3,-.025f,0},{6,.05f,8},floor);
    box({3,-.025f,0},{6,.05f,8},tiles);
    // Walkable entrance, internal door and window openings.
    box({0,1.4f,-4},{12,2.8f,.2f},wall,true);
    box({-6,1.4f,0},{.2f,2.8f,8},wall,true);
    box({6,1.4f,0},{.2f,2.8f,8},wall,true);
    box({-4.75f,1.4f,4},{2.5f,2.8f,.2f},wall,true);
    box({2.25f,.45f,4},{7.5f,.9f,.2f},wall,true);
    box({2.25f,2.55f,4},{7.5f,.5f,.2f},wall,true);
    box({-.65f,1.4f,4},{1.7f,2.8f,.2f},wall,true);
    box({3.3f,1.4f,4},{.25f,2.8f,.2f},wood,true);
    box({5.45f,1.4f,4},{1.1f,2.8f,.2f},wall,true);
    box({-2.5f,2.55f,4},{2,.5f,.2f},wall,true);
    box({0,1.4f,-2.5f},{.18f,2.8f,3},wall,true);
    box({0,1.4f,2.5f},{.18f,2.8f,3},wall,true);
    box({0,2.9f,0},{12.3f,.18f,8.3f},wall,true);
    box({-3,2.72f,0},{.65f,.12f,.65f},lampWarm);
    box({3,2.72f,0},{.65f,.12f,.65f},lampCool);
    // Bed and night stand.
    box({-4,.25f,-2.8f},{2.3f,.5f,1.5f},wood,true);
    box({-4,.59f,-2.8f},{2.2f,.19f,1.4f},blue);world.surfaces.push_back({{-4,.59f,-2.8f},{1.1f,.095f,.7f}});
    box({-4.8f,.75f,-2.8f},{.45f,.18f,1.1f},textile);
    box({-5.35f,.34f,-1.65f},{.55f,.68f,.55f},wood,true);
    // Sofa, side tables, area rug.
    box({-4.3f,.38f,2.55f},{2.15f,.75f,1},blue,true);
    box({-4.3f,.86f,2.92f},{2.15f,.66f,.22f},blue);
    box({-5.25f,.62f,2.48f},{.2f,.55f,.9f},blue);
    box({-3.35f,.62f,2.48f},{.2f,.55f,.9f},blue);
    box({-3.8f,.01f,.40f},{3,.015f,2.1f},textile);
    // Kitchen.
    box({4.9f,.95f,-3.2f},{1,1.9f,.8f},metal,true);
    box({4.9f,1.45f,-2.78f},{.05f,.28f,.08f},black);
    box({2.3f,.45f,-3.45f},{2.5f,.9f,.7f},wood,true);
    box({2.3f,.94f,-3.45f},{2.6f,.08f,.76f},stone);world.surfaces.push_back({{2.3f,.94f,-3.45f},{1.3f,.04f,.38f}});
    box({2.3f,1.9f,-3.65f},{2,.68f,.4f},wood,true);
    // Home office.
    box({3.8f,.8f,2.8f},{1.6f,.1f,.85f},wood,true);
    for(float x:{3.1f,4.5f})for(float z:{2.48f,3.12f})
        box({x,.4f,z},{.09f,.8f,.09f},wood,true);
    box({3.8f,1.2f,3.05f},{.7f,.45f,.09f},black);
    box({3.8f,.94f,3.05f},{.08f,.18f,.08f},black);
    box({3.8f,.865f,2.66f},{.55f,.03f,.2f},black);
    // Outdoor footpath and vegetation.
    box({-2.5f,.01f,7},{1.8f,.035f,6},stone);world.surfaces.push_back({{-2.5f,.01f,7},{.9f,.0175f,3}});
    box({7,1.2f,6},{.45f,2.4f,.45f},wood,true);
    box({7,2.9f,6},{2.6f,2,2.6f},foliage);
    box({-7,1.03f,-5},{.4f,2.1f,.4f},wood,true);
    box({-7,2.6f,-5},{2.3f,2,2.3f},foliage);
    // Native Assimp model path. Model coordinates are measured and grounded.
    auto loadProp=[&](const char* model,Vec3 location,float height,float yaw,bool movable=false){
        auto filepath=root/"models"/model/(std::string(model)+".gltf");
        if(!std::filesystem::exists(filepath))return false;
        auto imported=importModel(assets,filepath);
        Vec3 span=imported.max-imported.min;
        float uniform=height/std::max(span.y,.001f);
        Vec3 center=(imported.min+imported.max)*.5f;center.y=imported.min.y;
        Mat4 parent=transform(location,Vec3(uniform),yaw)*glm::translate(Mat4(1),-center);
        Vec3 size=span*uniform;
        float c=std::abs(std::cos(yaw)),s=std::abs(std::sin(yaw));
        Vec3 half{(c*size.x+s*size.z)*.5f,size.y*.5f,(s*size.x+c*size.z)*.5f};
        Vec3 bodyCenter=location+Vec3(0,half.y,0);
        if(movable){
            PhysicalProp prop;prop.name="Armchair";prop.desc={.position=bodyCenter,.half=size*.5f,.rotation=glm::angleAxis(yaw,Vec3(0,1,0)),.mass=11.f,.friction=.7f,.restitution=.03f,.continuous=true,.grabbable=true};
            Mat4 bodyMatrix=glm::translate(Mat4(1),bodyCenter)*glm::mat4_cast(prop.desc.rotation);
            for(auto& p:imported.primitives)prop.localDraws.push_back({p.mesh,p.material,glm::inverse(bodyMatrix)*parent*p.local});
            props_.push_back(std::move(prop));
        }else{
            for(auto& p:imported.primitives)geometry.push_back({p.mesh,p.material,parent*p.local});
            world.obstacles.push_back({bodyCenter,half});
        }
        ++importedModels;return true;
    };
    if(!loadProp("modern_arm_chair_01",{4,0,.25f},.85f,0,true))
        box({4,.38f,.25f},{.8f,.76f,.8f},textile,true);
    if(!loadProp("modern_coffee_table_01",{-4,0,.45f},.43f,0))
        box({-4,.22f,.45f},{.9f,.44f,.7f},wood,true);
    world.stations={
        {"Fridge",{5,-2},Need::Hunger,25},
        {"Bed",{-4,-1.5f},Need::Energy,90},
        {"Sofa",{-4,1.62f},Need::Recreation,40},
        {"Computer",{3.8f,1.9f},Need::Recreation,40},
        {"Garden",{-2.5f,6},Need::Social,20},
        {"Walk",{7,0},std::nullopt,15},
        {"Sink",{2.3f,-2.55f},Need::Hygiene,20}
    };
    world.family={
        {"Alex",{2,-.5f},{.60f,.24f,.16f},{35,85,65,72,80}},
        {"Mira",{-2,-1.5f},{.39f,.24f,.60f},{85,30,75,68,80}}
    };
    skin_=material("skin",{.79f,.58f,.42f,1});
    pants_=material("denim",{.12f,.17f,.24f,1});
    playerShirt_=material("player",{.15f,.32f,.6f,1});
    alexShirt_=material("alex",{.6f,.24f,.16f,1});
    miraShirt_=material("mira",{.39f,.24f,.6f,1});
}
}
