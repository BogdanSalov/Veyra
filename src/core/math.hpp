#pragma once
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/ext/matrix_clip_space.hpp>
#include <algorithm>
#include <cmath>
namespace veyra {
using Vec2=glm::vec2;
using Vec3=glm::vec3;
using Vec4=glm::vec4;
using Mat4=glm::mat4;
inline Mat4 transform(Vec3 p,Vec3 size={1,1,1},float yaw=0) {
    return glm::scale(glm::rotate(glm::translate(Mat4(1),p),yaw,Vec3(0,1,0)),size);
}
}
