#include "physics/physics_world.hpp"
#include <iostream>
#include <stdexcept>
using namespace veyra;
using namespace veyra::physics;
static void check(bool ok,const char* msg){if(!ok)throw std::runtime_error(msg);}
int main(){
    try{
        constexpr float dt=1.f/60;
        PhysicsWorld p(2);
        p.addBody({.position={0,-.5f,0},.half={30,.5f,30}});
        auto lower=p.addBody({.position={4,2,0},.half={.3f,.3f,.3f},.mass=4});
        auto upper=p.addBody({.position={4,3,0},.half={.3f,.3f,.3f},.mass=2});
        auto ball=p.addBody({.shape=ShapeKind::Sphere,.position={-4,2,0},.half={.2f,.2f,.2f},.mass=.5f,.restitution=.8f,.continuous=true,.grabbable=true});
        p.addBody({.position={8,1,0},.half={.035f,1,2}});
        auto fast=p.addBody({.shape=ShapeKind::Sphere,.position={6,1,0},.half={.12f,.12f,.12f},.mass=1,.continuous=true});
        p.impulse(fast,{110,0,0});
        p.optimizeBroadPhase();
        float bounce=0;
        for(int i=0;i<360;++i){p.step(dt);if(i>39&&i<100)bounce=std::max(bounce,p.body(ball).position.y);}
        auto a=p.body(lower),b=p.body(upper);
        check(std::abs(a.position.y-.3f)<.06f&&std::abs(b.position.y-.9f)<.09f,"rigid bodies settle on each other under gravity");
        check(!a.active&&!b.active,"stack sleeps");
        check(bounce>.55f,"restitution creates bounce");
        check(p.body(fast).position.x<8.1f,"CCD prevents tunnelling through wall");
        auto cast=p.raycast({4,4,0},{0,-4,0});
        check(cast&&cast->id==upper,"raycast queries actual body");
        for(int i=0;i<100;++i){p.hold(ball,{-4,1.3f,0});p.step(dt);}
        check(p.body(ball).position.y>1.1f,"spring carry lifts a rigid body");
        for(int i=0;i<180;++i)p.step(dt);
        check(p.body(ball).position.y<.35f,"dropped object falls");
        // Dedicated character test room.
        p.addBody({.position={0,1,-4},.half={2,1,.1f}});
        p.addBody({.position={0,.09f,-1.8f},.half={.8f,.09f,.45f}});
        p.addBody({.position={-6,1.44f,-4},.half={1,.12f,1.2f}});
        auto ch=p.addCharacter({0,0,0});
        float stepHeight=0;
        for(int i=0;i<180;++i){auto s=p.moveCharacter(ch,{0,0,-2},false,false,dt);stepHeight=std::max(stepHeight,s.feet.y);p.step(dt);}
        auto c=p.character(ch);
        check(stepHeight>.14f,"character walks up a step");
        check(c.feet.z>-3.8f&&c.feet.z<-3.4f,"character collides with wall");
        p.teleportCharacter(ch,{0,0,1});
        for(int i=0;i<12;++i){p.moveCharacter(ch,{},false,false,dt);p.step(dt);}
        float highest=0;
        for(int i=0;i<120;++i){auto s=p.moveCharacter(ch,{},i==0,false,dt);highest=std::max(highest,s.feet.y);p.step(dt);}
        check(highest>.65f&&p.character(ch).grounded,"jump and gravity return to ground");
        p.teleportCharacter(ch,{-6,0,-2});
        for(int i=0;i<85;++i){p.moveCharacter(ch,{0,0,-2},false,true,dt);p.step(dt);}
        check(p.character(ch).crouched,"crouched capsule");
        p.moveCharacter(ch,{},false,false,dt);
        check(p.character(ch).crouched,"cannot stand under low ceiling");
        p.removeCharacter(ch);
        // Door torque uses an actual rigid hinge, not transform interpolation.
        auto door=p.addHingedDoor({.position={11,1,4},.half={.85f,1,.055f},.mass=12,.continuous=true},{10.15f,1,4},-1.57f,0);
        p.setDoorAngle(door,-1.5f);for(int i=0;i<180;++i)p.step(dt);
        check(p.doorAngle(door)<-1.25f,"hinge opens");
        p.setDoorAngle(door,0);for(int i=0;i<180;++i)p.step(dt);
        check(std::abs(p.doorAngle(door))<.12f,"hinge closes");
        float sweep=p.sweepSphere({0,1,-3},{0,0,-3},.16f);
        check(sweep>0&&sweep<.5f,"camera sphere cast hits wall");
        auto stats=p.stats();std::cout<<"PASS: Jolt 5.4.0 falling/stacking/sleeping, restitution, CCD, raycast, physical carry, capsule step/jump/crouch, hinge, camera sphere cast; bodies="<<stats.bodies<<" dynamic="<<stats.dynamicBodies<<" active="<<stats.activeBodies<<" last_step_ms="<<stats.stepMilliseconds<<"\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<"FAIL physics: "<<e.what()<<"\n";return 1;}
}
