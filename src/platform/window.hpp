#pragma once
#include <SDL3/SDL.h>
#include <vulkan/vulkan.h>
#include <string>
#include <vector>
#include <utility>
namespace veyra {
struct WindowInput {
    float mouseX=0,mouseY=0,walkX=0,walkY=0;
    bool sprint=false,toggleCamera=false,interact=false,talk=false,wait=false,quit=false,jump=false,crouch=false,grab=false,door=false;
};
class Window {
public:
    explicit Window(bool allowX11=false,bool headless=false);
    ~Window();
    Window(const Window&)=delete;
    std::vector<const char*> instanceExtensions()const;
    VkSurfaceKHR surface(VkInstance instance)const;
    std::pair<int,int> pixelSize()const;
    WindowInput poll();
    void title(const std::string& text);
private:
    SDL_Window* window_{};
    bool headless_=false;
};
}
