#pragma once
#include "render/render_scene.hpp"
#include "simulation/world.hpp"
#include <filesystem>
namespace veyra {
struct Input {
    Vec2 walk{};
    Vec2 mouse{};
    bool sprint=false,toggleCamera=false,interact=false,talk=false,wait=false,jump=false,crouch=false,grab=false,door=false;
};
class Game {
public:
    explicit Game(const std::filesystem::path& assets,size_t residents=36,std::uint64_t seed=42);
    void input(const Input& input);
    void tick(float dt);
    RenderScene snapshot()const;
    std::string status()const;
    void saveGame(const std::filesystem::path&)const;
    void loadGame(const std::filesystem::path&);
    AssetStore assets;
    World world;
    std::vector<DrawItem> geometry;
    size_t importedModels=0;
    struct PhysicalProp {
        std::string name;
        physics::BodyDesc desc;
        std::vector<DrawItem> localDraws;
        physics::BodyId id=physics::invalid;
    };
    const std::vector<PhysicalProp>& physicalProps()const{return props_;}
    physics::BodyId heldBody()const{return held_;}
    void toggleGrab(Vec3 origin,Vec3 direction);
private:
    void district();
    void physicalScene();
    Vec3 eye()const;
    Vec3 viewDirection()const;
    std::string propName(physics::BodyId)const;
    void house(const std::filesystem::path& root);
    void person(std::vector<DrawItem>& draws,const Actor& actor)const;
    MaterialId skin_,pants_,playerShirt_,alexShirt_,miraShirt_,visitorShirt_,marker_;
    Vec2 move_{0};
    float yaw_=0,pitch_=0,speed_=2.7f;
    bool thirdPerson_=false,jumpRequested_=false,crouch_=false;
    std::vector<PhysicalProp> props_;
    physics::BodyId held_=physics::invalid;
};
}
