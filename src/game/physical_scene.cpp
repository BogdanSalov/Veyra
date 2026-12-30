#include "game/game.hpp"
#include "assets/primitives.hpp"
namespace veyra {
void Game::physicalScene(){
    auto material=[&](std::string name,Vec4 color,float metallic=0.f,float roughness=.6f){
        Material m{std::move(name),color};m.metallic=metallic;m.roughness=roughness;return assets.addMaterial(m);
    };
    auto card=material("cardboard",{.58f,.38f,.19f,1});
    auto tape=material("box tape",{.8f,.67f,.42f,1});
    auto orange=material("rubber ball",{.86f,.27f,.045f,1},0,.48f);
    auto cyan=material("ceramic cup",{.08f,.48f,.64f,1},0,.24f);
    auto book=material("book cover",{.14f,.28f,.48f,1},0,.65f);
    auto paper=material("book paper",{.88f,.83f,.66f,1});
    auto doorWood=material("door wood",{.37f,.22f,.11f,1});
    auto handle=material("door handle",{.56f,.58f,.59f,1},.75f,.26f);
    auto sphere=assets.addMesh(sphereMesh()),cylinder=assets.addMesh(cylinderMesh());
    auto item=[&](std::string name,physics::BodyDesc desc,MeshId mesh,MaterialId mat){
        PhysicalProp p{std::move(name),desc,{{mesh,mat,transform({},desc.half*2.f)}}};
        props_.push_back(std::move(p));return &props_.back();
    };
    for(int i=0;i<3;++i){
        auto* p=item("Moving box "+std::to_string(i+1),{.position={-4.75f,.24f+.47f*i,5.3f},.half={.32f,.235f,.29f},.mass=3.f,.friction=.7f,.restitution=.02f,.continuous=true,.grabbable=true},assets.cube(),card);
        p->localDraws.push_back({assets.cube(),tape,transform({0,.236f,0},{.12f,.008f,.58f})});
    }
    item("Rubber ball",{.shape=physics::ShapeKind::Sphere,.position={-5.5f,.35f,6.8f},.half={.23f,.23f,.23f},.mass=.55f,.friction=.8f,.restitution=.73f,.continuous=true,.grabbable=true},sphere,orange);
    item("Ceramic cup",{.shape=physics::ShapeKind::Cylinder,.position={3.25f,1.06f,-3.42f},.half={.055f,.075f,.055f},.mass=.32f,.friction=.65f,.restitution=.05f,.continuous=true,.grabbable=true},cylinder,cyan);
    auto* b=item("Book",{.position={3.45f,.90f,2.75f},.half={.13f,.035f,.095f},.mass=.6f,.friction=.7f,.restitution=.03f,.continuous=true,.grabbable=true},assets.cube(),book);
    b->localDraws.push_back({assets.cube(),paper,transform({0,0,.004f},{.248f,.052f,.18f})});
    for(auto& p:props_)p.id=world.physicsWorld().addBody(p.desc);
    // Actual hinge, rigid door and controlled motor. It starts open to preserve the household's path.
    Vec3 hinge{-3.43f,1.13f,4.f};
    physics::BodyDesc d{.position=hinge+Vec3(.87f,0,0),.half={.86f,1.12f,.055f},.mass=17.f,.friction=.65f,.restitution=.02f,.continuous=true};
    PhysicalProp door{"Front door",d,{{assets.cube(),doorWood,transform({},d.half*2.f)},
        {assets.cube(),handle,transform({.67f,-.12f,.095f},{.18f,.055f,.08f})},
        {assets.cube(),handle,transform({.67f,-.12f,-.095f},{.18f,.055f,.08f})}}};
    door.id=world.physicsWorld().addHingedDoor(d,hinge,-1.57f,0);
    world.door=door.id;
    auto openRot=glm::angleAxis(-1.50f,Vec3(0,1,0));
    world.physicsWorld().restoreBody(door.id,{hinge+openRot*Vec3(.87f,0,0),openRot,{},{},true});
    world.physicsWorld().setDoorAngle(door.id,-1.50f);world.doorOpen=true;
    props_.push_back(std::move(door));world.physicsWorld().optimizeBroadPhase();
}
}
