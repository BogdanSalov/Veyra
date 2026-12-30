#pragma once
#include "assets/asset_store.hpp"
#include <vector>
#include <array>
namespace veyra {
struct DrawItem {MeshId mesh{};MaterialId material{};Mat4 model{1};};
struct Camera {Vec3 eye{0,1.65f,0};Vec3 forward{0,0,-1};float fov=75;};
struct PointLight {Vec3 position{};float radius=6;Vec3 color{1,.8f,.5f};float intensity=1;};
struct MapMark {Vec2 position;std::string label;};
struct Hud {
    std::string location,time,cash,pantry,job,prompt,message,action,nearby,physical,physicsInfo;
    std::array<float,5> needs{};
    float progress=0;
    Vec2 playerMap{};
    std::vector<MapMark> map;
    bool enabled=true;
};
struct RenderScene {
    Camera camera;
    std::vector<DrawItem> draws;
    float daylight=1;
    Vec3 sunDirection{.45f,1,.3f};
    std::array<PointLight,4> lights{};
    Hud hud;

};
class Renderer {
public:
    virtual ~Renderer()=default;
    virtual void draw(const RenderScene& scene)=0;
    virtual void waitIdle()=0;
};
}
