#include "game/game.hpp"
#include "assets/primitives.hpp"
namespace veyra {
void Game::district(){
    auto mat=[&](const char* name,Vec4 color){return assets.addMaterial(Material{name,color});};
    auto gravel=mat("street",Vec4(.26f,.29f,.30f,1)),concrete=mat("sidewalk",Vec4(.58f,.60f,.60f,1));
    auto green=mat("district grass",Vec4(.24f,.47f,.22f,1)),brick=mat("brick",Vec4(.60f,.31f,.22f,1));
    auto cream=mat("facade",Vec4(.83f,.78f,.64f,1)),roof=mat("roof",Vec4(.19f,.23f,.28f,1));
    auto glass=mat("window",Vec4(.21f,.40f,.47f,1)),wood=mat("bench",Vec4(.40f,.24f,.14f,1));
    auto yellow=mat("shop stripe",Vec4(.92f,.65f,.15f,1)),blue=mat("office stripe",Vec4(.16f,.48f,.58f,1));
    visitorShirt_=mat("visitor clothing",Vec4(.24f,.53f,.42f,1));
    marker_=mat("interaction marker",Vec4(.20f,.95f,.68f,1));
    auto box=[&](Vec3 p,Vec3 size,MaterialId material,bool solid=false){
        geometry.push_back({assets.cube(),material,transform(p,size)});
        if(solid)world.obstacles.push_back({p,size*.5f});
    };
    box({0,-.42f,0},{130,.30f,130},green);
    box({0,-.35f,0},{48,.30f,48},green);
    box({0,-.12f,10},{48,.12f,3},gravel);
    box({-10,-.12f,0},{2.8f,.12f,48},gravel);
    box({10,-.12f,0},{2.8f,.12f,48},gravel);
    for(float x=-22;x<=22;x+=3.5f)box({x,-.055f,10},{1.6f,.014f,.11f},cream);
    // Each occupied building has a real walkable forecourt and interaction counter.
    for(size_t i=1;i<=5;++i){
        const auto& z=world.zones[i];auto c=z.center;
        auto accent=i==1?yellow:i==2?blue:i==3?brick:i==4?cream:blue;
        box({c.x,-.02f,c.y},{8,.10f,6},concrete);world.surfaces.push_back({{c.x,-.02f,c.y},{4,.05f,3}});
        // Actual open-front walk-in interiors, with collision walls/roof.
        box({c.x,1.5f,c.y-2.8f},{7.6f,3,.22f},i==3?brick:cream,true);
        for(float side:{-1.f,1.f}){
            box({c.x+side*3.7f,1.5f,c.y-.5f},{.22f,3,4.8f},cream,true);
            box({c.x+side*3.7f,1.45f,c.y+1.7f},{.28f,2.9f,.28f},accent,true);
            box({c.x+side*2.7f,1.1f,c.y-2.67f},{1.4f,1.1f,.06f},glass);
        }
        box({c.x,3.1f,c.y-.6f},{8,.2f,5.3f},roof,true);
        box({c.x,2.75f,c.y+1.92f},{7.6f,.35f,.2f},accent,true);
        box({c.x,.46f,c.y-.7f},{2.6f,.92f,.55f},wood,true);
        for(float x:{-2.5f,2.5f})box({c.x+x,.75f,c.y-1.94f},{.85f,1.5f,.65f},accent,true);
        // Clear sidewalks facing the station.
    }
    box({-12,-.01f,2},{4,.12f,5},concrete);world.surfaces.push_back({{-12,-.01f,2},{2,.06f,2.5f}});
    box({-12,.45f,3.1f},{1.8f,.14f,.55f},wood,true);
    box({-12,.76f,3.35f},{1.8f,.55f,.12f},wood);
    // A low park platform with traversable 18 cm physical steps.
    for(int i=0;i<3;++i){
        float h=.18f*(i+1),z=-.4f-i*.55f;
        box({-13.0f,h*.5f,z},{1.4f,h,.6f},concrete);
        world.surfaces.push_back({{-13.f,h*.5f,z},{.7f,h*.5f,.3f}});
    }
    auto treeSphere=assets.addMesh(sphereMesh());
    for(float x:{-20.f,-7.f,7.f,20.f})for(float z:{-17.f,19.f}){
        box({x,1.2f,z},{.36f,2.4f,.36f},wood,true);
        geometry.push_back({treeSphere,green,transform({x,2.9f,z},{2.9f,2.55f,2.9f})});
    }
    for(float x:{-10.f,10.f})for(float z:{-15.f,-3.f,8.f,19.f}){
        box({x,1.8f,z},{.10f,3.6f,.10f},roof);
        box({x,3.6f,z},{.6f,.15f,.5f},yellow);
    }
}
}
