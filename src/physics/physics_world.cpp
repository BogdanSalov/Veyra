#include "physics/physics_world.hpp"
#include <Jolt/Jolt.h>
#include <Jolt/RegisterTypes.h>
#include <Jolt/Core/Factory.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Core/JobSystemThreadPool.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Body/BodyLock.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/SphereShape.h>
#include <Jolt/Physics/Collision/Shape/CylinderShape.h>
#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <Jolt/Physics/Collision/RayCast.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/ShapeCast.h>
#include <Jolt/Physics/Collision/CollisionCollectorImpl.h>
#include <Jolt/Physics/Character/CharacterVirtual.h>
#include <Jolt/Physics/Constraints/HingeConstraint.h>
#include <chrono>
#include <mutex>
#include <stdexcept>
#include <vector>
namespace veyra::physics {
namespace {
using namespace JPH;
constexpr ObjectLayer STATIC=0,DYNAMIC=1,CHARACTER=2,QUERY=3;
constexpr BroadPhaseLayer STATIC_BP(0),MOVING_BP(1);
JPH::Vec3 j(veyra::Vec3 v){return {v.x,v.y,v.z};}
RVec3 r(veyra::Vec3 v){return {v.x,v.y,v.z};}
veyra::Vec3 v(JPH::Vec3Arg a){return {a.GetX(),a.GetY(),a.GetZ()};}
veyra::Vec3 position(RVec3Arg a){return {float(a.GetX()),float(a.GetY()),float(a.GetZ())};}
Quat q(glm::quat a){return {a.x,a.y,a.z,a.w};}
glm::quat rotation(QuatArg a){return {a.GetW(),a.GetX(),a.GetY(),a.GetZ()};}
bool finite(veyra::Vec3 a){return std::isfinite(a.x)&&std::isfinite(a.y)&&std::isfinite(a.z);}
bool validRotation(glm::quat a){return std::isfinite(a.x)&&std::isfinite(a.y)&&std::isfinite(a.z)&&std::isfinite(a.w)&&glm::length(a)>.99f&&glm::length(a)<1.01f;}
std::mutex runtimeMutex;
unsigned runtimeRefs=0;
struct Runtime {
    Runtime(){std::lock_guard lock(runtimeMutex);if(runtimeRefs++==0){RegisterDefaultAllocator();Factory::sInstance=new Factory;RegisterTypes();}}
    ~Runtime(){std::lock_guard lock(runtimeMutex);if(--runtimeRefs==0){UnregisterTypes();delete Factory::sInstance;Factory::sInstance=nullptr;}}
};
struct LayerMap final:BroadPhaseLayerInterface {
    uint GetNumBroadPhaseLayers()const override{return 2;}
    BroadPhaseLayer GetBroadPhaseLayer(ObjectLayer x)const override{return x==STATIC?STATIC_BP:MOVING_BP;}
#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
    const char* GetBroadPhaseLayerName(BroadPhaseLayer x)const override{return x==STATIC_BP?"Static":"Moving";}
#endif
};
struct LayerPairs final:ObjectLayerPairFilter {
    bool ShouldCollide(ObjectLayer a,ObjectLayer b)const override{
        if(a==QUERY||b==QUERY)return a!=CHARACTER&&b!=CHARACTER;
        if(a==STATIC)return b==DYNAMIC;
        if(b==STATIC)return a==DYNAMIC;
        return a==DYNAMIC||b==DYNAMIC; // inner bodies are kinematic; virtual characters use their own collision list
    }
};
struct BroadFilter final:ObjectVsBroadPhaseLayerFilter {
    bool ShouldCollide(ObjectLayer a,BroadPhaseLayer b)const override{return a==STATIC||a==CHARACTER?b==MOVING_BP:true;}
};
struct RayFilter final:ObjectLayerFilter {
    bool ShouldCollide(ObjectLayer layer)const override{return layer!=CHARACTER;}
};
RefConst<Shape> shapeFor(const BodyDesc& d){
    switch(d.shape){
        case ShapeKind::Box:return new BoxShape(j(d.half),std::min(.04f,std::min({d.half.x,d.half.y,d.half.z})*.3f));
        case ShapeKind::Sphere:return new SphereShape(d.half.x);
        case ShapeKind::Cylinder:return new CylinderShape(d.half.y,d.half.x,std::min(.03f,std::min(d.half.x,d.half.y)*.3f));
    }
    throw std::runtime_error("unsupported collision shape");
}
RefConst<Shape> capsule(float height,float radius){
    auto c=new CapsuleShape(height*.5f-radius,radius);
    auto result=RotatedTranslatedShapeSettings(JPH::Vec3(0,height*.5f,0),Quat::sIdentity(),c).Create();
    if(result.HasError())throw std::runtime_error("Jolt character shape");
    return result.Get();
}
}
using namespace JPH;
struct PhysicsWorld::Impl {
    Runtime runtime; // must outlive all Jolt objects
    LayerMap layerMap;
    LayerPairs pairs;
    BroadFilter broad;
    TempAllocatorImpl temp{16*1024*1024};
    JobSystemThreadPool jobs;
    PhysicsSystem system;
    struct BodyRecord {JPH::BodyID native;BodyDesc desc;Ref<HingeConstraint> hinge;};
    struct CharacterRecord {Ref<CharacterVirtual> object;bool crouched=false;};
    std::vector<BodyRecord> bodies;
    std::vector<CharacterRecord> characters;
    CharacterVsCharacterCollisionSimple characterCollisions;
    RefConst<Shape> standing=capsule(1.75f,.25f),crouch=capsule(1.13f,.25f);
    RefConst<Shape> standingInner=capsule(1.68f,.20f),crouchInner=capsule(1.06f,.20f);
    double stepMs=0;
    explicit Impl(unsigned workers):jobs(cMaxPhysicsJobs,cMaxPhysicsBarriers,int(std::min(workers,8u))){
        system.Init(4096,0,16384,8192,layerMap,broad,pairs);
        system.SetGravity(JPH::Vec3(0,-9.81f,0));
    }
    ~Impl(){
        for(auto& c:characters)if(c.object){characterCollisions.Remove(c.object);c.object=nullptr;}
        auto& bi=system.GetBodyInterface();
        for(auto& b:bodies)if(b.hinge){system.RemoveConstraint(b.hinge);b.hinge=nullptr;}
        for(auto& b:bodies){bi.RemoveBody(b.native);bi.DestroyBody(b.native);}
    }
    BodyRecord& rec(BodyId id){return bodies.at(id);}
    const BodyRecord& rec(BodyId id)const{return bodies.at(id);}
    CharacterRecord& characterRec(CharacterId id){auto& c=characters.at(id);if(!c.object)throw std::runtime_error("inactive character");return c;}
    const CharacterRecord& characterRec(CharacterId id)const{auto& c=characters.at(id);if(!c.object)throw std::runtime_error("inactive character");return c;}
    CharacterState characterState(CharacterId id)const{
        auto& c=characterRec(id);return {position(c.object->GetPosition()),v(c.object->GetLinearVelocity()),
            c.object->GetGroundState()==CharacterVirtual::EGroundState::OnGround,c.crouched};
    }
    void refresh(CharacterVirtual& c){
        c.RefreshContacts(system.GetDefaultBroadPhaseLayerFilter(QUERY),system.GetDefaultLayerFilter(QUERY),{}, {},temp);
    }
};
PhysicsWorld::PhysicsWorld(unsigned workers):p_(std::make_unique<Impl>(workers)){}
PhysicsWorld::~PhysicsWorld()=default;
BodyId PhysicsWorld::addBody(const BodyDesc& d){
    if(!finite(d.position)||!finite(d.half)||glm::any(glm::lessThanEqual(d.half,veyra::Vec3(.001f)))||!validRotation(d.rotation)||
       !std::isfinite(d.mass)||d.mass<0||!std::isfinite(d.friction)||d.friction<0||!std::isfinite(d.restitution)||d.restitution<0||d.restitution>1||
       p_->bodies.size()>=4000)throw std::invalid_argument("invalid body description");
    auto shape=shapeFor(d);BodyId id=BodyId(p_->bodies.size());
    BodyCreationSettings settings(shape,r(d.position),q(d.rotation),d.mass>0?EMotionType::Dynamic:EMotionType::Static,d.mass>0?DYNAMIC:STATIC);
    settings.mFriction=d.friction;settings.mRestitution=d.restitution;settings.mUserData=uint64(id)+1;
    if(d.mass>0){
        settings.mOverrideMassProperties=EOverrideMassProperties::CalculateInertia;settings.mMassPropertiesOverride.mMass=d.mass;
        settings.mMotionQuality=d.continuous?EMotionQuality::LinearCast:EMotionQuality::Discrete;
        settings.mLinearDamping=.08f;settings.mAngularDamping=.12f;settings.mAllowSleeping=true;
    }
    auto body=p_->system.GetBodyInterface().CreateAndAddBody(settings,d.mass>0?EActivation::Activate:EActivation::DontActivate);
    if(body.IsInvalid())throw std::runtime_error("Jolt body capacity exceeded");
    p_->bodies.push_back({body,d,{}});return id;
}
BodyId PhysicsWorld::addHingedDoor(const BodyDesc& d,veyra::Vec3 hinge,float minAngle,float maxAngle){
    if(d.mass<=0||d.grabbable||!finite(hinge)||minAngle>0||maxAngle<0)throw std::invalid_argument("invalid hinge");
    auto id=addBody(d);auto& rec=p_->rec(id);
    HingeConstraintSettings settings;settings.mPoint1=settings.mPoint2=r(hinge);
    settings.mHingeAxis1=settings.mHingeAxis2=JPH::Vec3::sAxisY();
    settings.mNormalAxis1=settings.mNormalAxis2=JPH::Vec3::sAxisX();
    settings.mLimitsMin=minAngle;settings.mLimitsMax=maxAngle;settings.mMaxFrictionTorque=2.f;
    settings.mMotorSettings=MotorSettings(2.5f,1.f);settings.mMotorSettings.SetTorqueLimit(115.f);
    {
        BodyLockWrite lock(p_->system.GetBodyLockInterface(),rec.native);
        if(!lock.Succeeded())throw std::runtime_error("Jolt hinge lock");
        rec.hinge=static_cast<HingeConstraint*>(settings.Create(JPH::Body::sFixedToWorld,lock.GetBody()));
    }
    p_->system.AddConstraint(rec.hinge);rec.hinge->SetMotorState(EMotorState::Position);rec.hinge->SetTargetAngle(0);
    return id;
}
void PhysicsWorld::setDoorAngle(BodyId id,float target){
    auto& rec=p_->rec(id);if(!rec.hinge||!std::isfinite(target))throw std::invalid_argument("not a door");
    rec.hinge->SetTargetAngle(target);p_->system.GetBodyInterface().ActivateBody(rec.native);
}
float PhysicsWorld::doorAngle(BodyId id)const{auto& rec=p_->rec(id);if(!rec.hinge)throw std::invalid_argument("not a door");return rec.hinge->GetCurrentAngle();}
BodyState PhysicsWorld::body(BodyId id)const{
    auto& rec=p_->rec(id);auto& bi=p_->system.GetBodyInterface();RVec3 p;Quat rot;JPH::Vec3 vel,angular;
    bi.GetPositionAndRotation(rec.native,p,rot);
    bi.GetLinearAndAngularVelocity(rec.native,vel,angular);
    return {position(p),rotation(rot),v(vel),v(angular),bi.IsActive(rec.native)};
}
void PhysicsWorld::restoreBody(BodyId id,const BodyState& s){
    auto& rec=p_->rec(id);
    if(rec.desc.mass<=0||!finite(s.position)||!finite(s.linear)||!finite(s.angular)||!validRotation(s.rotation)||
       glm::length(s.position)>200||glm::length(s.linear)>100||glm::length(s.angular)>100)throw std::invalid_argument("invalid dynamic checkpoint");
    auto& bi=p_->system.GetBodyInterface();
    bi.SetPositionAndRotation(rec.native,r(s.position),q(glm::normalize(s.rotation)),EActivation::Activate);
    bi.SetLinearAndAngularVelocity(rec.native,j(s.linear),j(s.angular));
    if(!s.active)bi.DeactivateBody(rec.native);
}
bool PhysicsWorld::grabbable(BodyId id)const{return id<p_->bodies.size()&&p_->rec(id).desc.grabbable&&p_->rec(id).desc.mass>0;}
void PhysicsWorld::impulse(BodyId id,veyra::Vec3 value){
    if(!finite(value)||p_->rec(id).desc.mass<=0)throw std::invalid_argument("invalid impulse");
    p_->system.GetBodyInterface().AddImpulse(p_->rec(id).native,j(value));
}
void PhysicsWorld::hold(BodyId id,veyra::Vec3 target){
    if(!grabbable(id)||!finite(target))return;
    auto s=body(id);float mass=p_->rec(id).desc.mass;
    veyra::Vec3 accel=(target-s.position)*65.f-s.linear*13.f+veyra::Vec3(0,9.81f,0);
    float n=glm::length(accel);if(n>95)accel*=95/n;
    p_->system.GetBodyInterface().AddForce(p_->rec(id).native,j(accel*mass));
}
std::optional<RayHit> PhysicsWorld::raycast(veyra::Vec3 origin,veyra::Vec3 displacement)const{
    RayCastResult hit;RayFilter filter;
    if(glm::length(displacement)<.00001f||!p_->system.GetNarrowPhaseQuery().CastRay(RRayCast(r(origin),j(displacement)),hit,{},filter))return {};
    auto userdata=p_->system.GetBodyInterface().GetUserData(hit.mBodyID);
    return RayHit{userdata?BodyId(userdata-1):invalid,hit.mFraction,origin+displacement*hit.mFraction};
}
float PhysicsWorld::sweepSphere(veyra::Vec3 origin,veyra::Vec3 displacement,float radius)const{
    if(glm::length(displacement)<.00001f||radius<=0)return 1;
    RefConst<Shape> shape=new SphereShape(radius);RayFilter filter;
    RShapeCast cast=RShapeCast::sFromWorldTransform(shape,JPH::Vec3::sOne(),RMat44::sTranslation(r(origin)),j(displacement));
    ShapeCastSettings cfg;ClosestHitCollisionCollector<CastShapeCollector> hits;
    p_->system.GetNarrowPhaseQuery().CastShape(cast,cfg,r(origin),hits,{},filter);
    return hits.HadHit()?std::clamp(hits.mHit.mFraction,0.f,1.f):1.f;
}
CharacterId PhysicsWorld::addCharacter(veyra::Vec3 feet){
    if(!finite(feet))throw std::invalid_argument("invalid character position");
    CharacterVirtualSettings settings;
    settings.mShape=p_->standing;settings.mInnerBodyShape=p_->standingInner;settings.mInnerBodyLayer=CHARACTER;
    settings.mMass=75;settings.mMaxStrength=180;settings.mMaxSlopeAngle=DegreesToRadians(48.f);
    settings.mSupportingVolume=Plane(JPH::Vec3::sAxisY(),-.25f);
    settings.mCharacterPadding=.018f;settings.mPredictiveContactDistance=.08f;settings.mEnhancedInternalEdgeRemoval=true;
    Ref<CharacterVirtual> c=new CharacterVirtual(&settings,r(feet),Quat::sIdentity(),&p_->system);
    c->SetCharacterVsCharacterCollision(&p_->characterCollisions);p_->characterCollisions.Add(c);p_->refresh(*c);
    for(CharacterId i=0;i<p_->characters.size();++i)if(!p_->characters[i].object){p_->characters[i]={c,false};return i;}
    p_->characters.push_back({c,false});return CharacterId(p_->characters.size()-1);
}
void PhysicsWorld::removeCharacter(CharacterId id){
    auto& c=p_->characterRec(id);p_->characterCollisions.Remove(c.object);c.object=nullptr;
}
void PhysicsWorld::teleportCharacter(CharacterId id,veyra::Vec3 feet,veyra::Vec3 velocity){
    if(!finite(feet)||!finite(velocity))throw std::invalid_argument("invalid character transform");
    auto& c=*p_->characterRec(id).object;c.SetPosition(r(feet));c.SetLinearVelocity(j(velocity));p_->refresh(c);
}
CharacterState PhysicsWorld::character(CharacterId id)const{return p_->characterState(id);}
CharacterState PhysicsWorld::moveCharacter(CharacterId id,veyra::Vec3 horizontal,bool jump,bool crouch,float dt){
    auto& rec=p_->characterRec(id);auto& c=*rec.object;
    if(dt<=0)return p_->characterState(id);
    if(!finite(horizontal)||dt>.1f)throw std::invalid_argument("invalid character update");
    auto broad=p_->system.GetDefaultBroadPhaseLayerFilter(QUERY);auto layer=p_->system.GetDefaultLayerFilter(QUERY);
    if(crouch!=rec.crouched){
        if(c.SetShape(crouch?p_->crouch:p_->standing,.03f,broad,layer,{}, {},p_->temp)){
            c.SetInnerBodyShape(crouch?p_->crouchInner:p_->standingInner);rec.crouched=crouch;
        }
    }
    c.UpdateGroundVelocity();auto ground=c.GetGroundVelocity();auto velocity=c.GetLinearVelocity();
    bool supported=c.GetGroundState()==CharacterVirtual::EGroundState::OnGround&&velocity.GetY()-ground.GetY()<.1f;
    JPH::Vec3 desired(horizontal.x,supported?ground.GetY():velocity.GetY(),horizontal.z);
    if(supported)desired+=JPH::Vec3(ground.GetX(),jump&&!rec.crouched?4.25f:0,ground.GetZ());
    desired+=p_->system.GetGravity()*dt;
    c.SetLinearVelocity(desired);
    CharacterVirtual::ExtendedUpdateSettings cfg;cfg.mWalkStairsStepUp=JPH::Vec3(0,.30f,0);cfg.mStickToFloorStepDown=JPH::Vec3(0,-.30f,0);
    if(desired.GetY()>0.25f){cfg.mStickToFloorStepDown=JPH::Vec3::sZero();cfg.mWalkStairsStepUp=JPH::Vec3::sZero();}
    c.ExtendedUpdate(dt,p_->system.GetGravity(),cfg,broad,layer,{},{},p_->temp);
    return p_->characterState(id);
}
void PhysicsWorld::optimizeBroadPhase(){p_->system.OptimizeBroadPhase();}
void PhysicsWorld::step(float dt){
    if(dt<=0)return;
    if(!std::isfinite(dt)||dt>.1f)throw std::invalid_argument("invalid physics step");
    auto start=std::chrono::steady_clock::now();
    auto status=p_->system.Update(dt,1,&p_->temp,&p_->jobs);
    p_->stepMs=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
    if(status!=EPhysicsUpdateError::None)throw std::runtime_error("Jolt physics capacity exceeded");
}
PhysicsStats PhysicsWorld::stats()const{
    PhysicsStats out;out.bodies=p_->bodies.size();out.stepMilliseconds=p_->stepMs;
    for(auto& b:p_->bodies)if(b.desc.mass>0){++out.dynamicBodies;if(p_->system.GetBodyInterface().IsActive(b.native))++out.activeBodies;}
    for(auto& c:p_->characters)if(c.object)++out.characters;
    return out;
}
}
