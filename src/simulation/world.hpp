#pragma once
#include "core/math.hpp"
#include "life/simulation.hpp"
#include "physics/physics_world.hpp"
#include <array>
#include <string>
#include <vector>
#include <optional>
namespace veyra {
// The house module is a local physical presentation/interaction adapter.
// All needs, intentions, relationships and world time come from life::Simulation.
enum class Need : unsigned { Hunger, Energy, Recreation, Social, Hygiene, Count };
using Needs=std::array<float,unsigned(Need::Count)>;
struct Collider {Vec3 center,half;};
struct Station {
    std::string name;
    Vec2 approach;
    std::optional<Need> need;
    life::Minute useMinutes=20;
    life::Action action=life::Action::Count;
    life::Id site=life::none;
};
struct DistrictZone {
    life::Id site=life::none;
    Vec2 center{},half{};
    Vec2 spawn{};
};
enum class Activity {Idle,Walking,Using};
struct Actor {
    std::string name;
    Vec2 position{};
    Vec3 tint{.5f};
    Needs needs{85,85,85,85,85};
    float yaw=0,walkCycle=0,relationship=50;
    Activity activity=Activity::Idle;
    int station=-1;
    std::vector<Vec2> path;
    size_t pathIndex=0;
    life::Id resident=life::none;
    std::uint64_t projectedToken=life::never;
    bool visible=true,wasHome=true,departing=false;
    physics::CharacterId character=physics::invalid;
    float height=0,blockedSeconds=0;
    bool grounded=true,crouched=false;
};
class World {
public:
    Actor player{"Player",{-2.5f,1.5f},{.15f,.32f,.60f}};
    std::vector<Actor> family;
    std::vector<Actor> visitors;
    std::vector<DistrictZone> zones;
    std::string message;
    std::vector<Collider> obstacles;
    std::vector<Collider> surfaces;
    std::vector<Station> stations;
    float minutes=8*60;
    void initializeSimulation(size_t residents=36,std::uint64_t seed=42);
    void useSimulation(life::Simulation simulation,bool keepManual=false);
    double minuteFraction()const{return minuteFraction_;}
    void restorePlayer(Vec2 position,float facing,int station,double fraction,float height=0,Vec3 velocity={},bool crouched=false);
    void initializePhysics();
    physics::PhysicsWorld& physicsWorld(){return *physics_;}
    const physics::PhysicsWorld& physicsWorld()const{return *physics_;}
    bool hasPhysics()const{return bool(physics_);}
    physics::BodyId door=physics::invalid;
    bool doorOpen=true;
    void toggleDoor();
    life::Simulation& sim(){return simulation_.value();}
    const life::Simulation& sim()const{return simulation_.value();}
    void tick(float dt);
    void movePlayer(Vec2 delta,float dt=1.f/60.f,bool jump=false,bool crouch=false);
    void interact();
    void talk();
    void waitMinutes(life::Minute amount);
    life::Id siteAt(Vec2 point)const;
    void refreshVisitors();
    void synchronizePlayerSite();
    void configureDistrict();
    bool free(Vec2 p,float radius=.23f)const;
    bool cameraFree(Vec3 p,float radius=.12f)const;
    std::vector<Vec2> route(Vec2 start,Vec2 destination)const;
    int nearbyStation()const;
    float daylight()const;
private:
    std::optional<life::Simulation> simulation_;
    std::unique_ptr<physics::PhysicsWorld> physics_;
    double minuteFraction_=0;
    life::Minute visitorsUpdated_=life::never;
    void move(Actor& p,Vec2 d,float dt,bool jump=false,bool crouch=false);
    void attachCharacter(Actor&);
    void detachCharacter(Actor&);
    void syncCharacterPose(Actor&);
    bool occupied(int i,const Actor* except)const;
    void project(Actor& actor,float dt);
};
}
