#pragma once
#include "render/render_scene.hpp"
namespace veyra {
struct HudVertex {Vec2 position;Vec4 color;};
std::vector<HudVertex> buildHud(const Hud&,unsigned width,unsigned height);
}
