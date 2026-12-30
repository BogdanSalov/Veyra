#include "platform/window.hpp"
#include <SDL3/SDL_vulkan.h>
#include <stdexcept>
namespace veyra {
Window::Window(bool x11,bool headless):headless_(headless) {
    if(headless_)return;
    SDL_SetHint(SDL_HINT_VIDEO_DRIVER,x11?"x11":"wayland");
    if(!SDL_Init(SDL_INIT_VIDEO))throw std::runtime_error(SDL_GetError());
    window_=SDL_CreateWindow("Veyra Engine",1280,720,SDL_WINDOW_VULKAN|SDL_WINDOW_RESIZABLE|SDL_WINDOW_HIGH_PIXEL_DENSITY);
    if(!window_){std::string s=SDL_GetError();SDL_Quit();throw std::runtime_error(s);}
    SDL_SetWindowRelativeMouseMode(window_,true);
}
Window::~Window(){if(window_)SDL_DestroyWindow(window_);if(!headless_)SDL_Quit();}
std::vector<const char*> Window::instanceExtensions()const {
    if(headless_)return {VK_KHR_SURFACE_EXTENSION_NAME,VK_EXT_HEADLESS_SURFACE_EXTENSION_NAME};
    Uint32 n=0;auto p=SDL_Vulkan_GetInstanceExtensions(&n);
    if(!p)throw std::runtime_error(SDL_GetError());
    return {p,p+n};
}
VkSurfaceKHR Window::surface(VkInstance instance)const {
    VkSurfaceKHR s{};
    if(headless_){
        auto create=reinterpret_cast<PFN_vkCreateHeadlessSurfaceEXT>(vkGetInstanceProcAddr(instance,"vkCreateHeadlessSurfaceEXT"));
        VkHeadlessSurfaceCreateInfoEXT ci{VK_STRUCTURE_TYPE_HEADLESS_SURFACE_CREATE_INFO_EXT};
        if(!create||create(instance,&ci,nullptr,&s)!=VK_SUCCESS)throw std::runtime_error("VK_EXT_headless_surface is unavailable");
        return s;
    }
    if(!SDL_Vulkan_CreateSurface(window_,instance,nullptr,&s))throw std::runtime_error(SDL_GetError());
    return s;
}
std::pair<int,int> Window::pixelSize()const {
    if(headless_)return {1280,720};
    int w=0,h=0;SDL_GetWindowSizeInPixels(window_,&w,&h);return {w,h};
}
void Window::title(const std::string& s){if(window_)SDL_SetWindowTitle(window_,s.c_str());}
WindowInput Window::poll(){
    WindowInput input;
    if(headless_)return input;
    SDL_Event e;
    while(SDL_PollEvent(&e)){
        if(e.type==SDL_EVENT_QUIT||e.type==SDL_EVENT_WINDOW_CLOSE_REQUESTED)input.quit=true;
        if(e.type==SDL_EVENT_MOUSE_MOTION){input.mouseX+=e.motion.xrel;input.mouseY+=e.motion.yrel;}
        if(e.type==SDL_EVENT_KEY_DOWN&&!e.key.repeat){
            switch(e.key.scancode){
                case SDL_SCANCODE_ESCAPE:input.quit=true;break;
                case SDL_SCANCODE_V:input.toggleCamera=true;break;
                case SDL_SCANCODE_E:input.interact=true;break;
                case SDL_SCANCODE_F:input.talk=true;break;
                case SDL_SCANCODE_T:input.wait=true;break;
                case SDL_SCANCODE_SPACE:input.jump=true;break;
                case SDL_SCANCODE_G:input.grab=true;break;
                case SDL_SCANCODE_R:input.door=true;break;
                default:break;
            }
        }
    }
    auto k=SDL_GetKeyboardState(nullptr);
    input.walkY=float(k[SDL_SCANCODE_W])-float(k[SDL_SCANCODE_S]);
    input.walkX=float(k[SDL_SCANCODE_D])-float(k[SDL_SCANCODE_A]);
    input.sprint=k[SDL_SCANCODE_LSHIFT];
    input.crouch=k[SDL_SCANCODE_C];
    return input;
}
}
