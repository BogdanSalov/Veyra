#pragma once
#include "core/math.hpp"
#include <glm/gtc/quaternion.hpp>
#include <memory>
#include <optional>
#include <cstdint>
namespace veyra::physics {
using BodyId=uint32_t;
using CharacterId=uint32_t;
inline constexpr uint32_t invalid=UINT32_MAX;
enum class ShapeKind {Box,Sphere,Cylinder};
struct BodyDesc {
    ShapeKind shape=ShapeKind::Box;
    Vec3 position{},half{.25f};
    glm::quat rotation{1,0,0,0};
    float mass=0,friction=.65f,restitution=.08f;
    bool continuous=false,grabbable=false;
};
struct BodyState {
    Vec3 position{};
    glm::quat rotation{1,0,0,0};
    Vec3 linear{},angular{};
    bool active=false;
};
struct CharacterState {
    Vec3 feet{},velocity{};
    bool grounded=false,crouched=false;
};
struct RayHit {BodyId id=invalid;float fraction=1;Vec3 point{};};
struct PhysicsStats {
    size_t bodies=0,dynamicBodies=0,activeBodies=0,characters=0;
    double stepMilliseconds=0;
};
// Jolt types never cross this interface. Positions in metres, velocities m/s,
// masses kg; all transforms use the same right-handed Y-up coordinates as rendering.
class PhysicsWorld {
public:
    explicit PhysicsWorld(unsigned workers=2);
    ~PhysicsWorld();
    PhysicsWorld(const PhysicsWorld&)=delete;
    PhysicsWorld& operator=(const PhysicsWorld&)=delete;
    BodyId addBody(const BodyDesc&);
    BodyId addHingedDoor(const BodyDesc&,Vec3 hinge,float minAngle,float maxAngle);
    void setDoorAngle(BodyId,float target);
    float doorAngle(BodyId)const;
    BodyState body(BodyId)const;
    void restoreBody(BodyId,const BodyState&);
    bool grabbable(BodyId)const;
    void impulse(BodyId,Vec3 value);
    // Spring-damped carry force. No teleport and no bypass of contacts.
    void hold(BodyId,Vec3 target);
    std::optional<RayHit> raycast(Vec3 origin,Vec3 displacement)const;
    float sweepSphere(Vec3 origin,Vec3 displacement,float radius)const;
    CharacterId addCharacter(Vec3 feet);
    void removeCharacter(CharacterId);
    void teleportCharacter(CharacterId,Vec3 feet,Vec3 velocity={});
    CharacterState character(CharacterId)const;
    CharacterState moveCharacter(CharacterId,Vec3 horizontalVelocity,bool jump,bool crouch,float dt);
    void optimizeBroadPhase();
    void step(float dt);
    PhysicsStats stats()const;
private:
    struct Impl;
    std::unique_ptr<Impl> p_;
};
}
