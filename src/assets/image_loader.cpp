#include "assets/asset_store.hpp"
#define STB_IMAGE_IMPLEMENTATION
#define STBI_FAILURE_USERMSG
#include <stb_image.h>
#include <limits>
#include <memory>
#include <stdexcept>
namespace veyra {
Image decodeImage(const std::string& name,const uint8_t* bytes,size_t length) {
    if(!length||length>size_t(std::numeric_limits<int>::max()))throw std::runtime_error("invalid image bytes "+name);
    int w=0,h=0,n=0;
    using Pixels=std::unique_ptr<stbi_uc,decltype(&stbi_image_free)>;
    Pixels p(stbi_load_from_memory(bytes,int(length),&w,&h,&n,4),stbi_image_free);
    if(!p||w<=0||h<=0)throw std::runtime_error("decode "+name+": "+(stbi_failure_reason()?stbi_failure_reason():"unknown error"));
    return {name,uint32_t(w),uint32_t(h),{p.get(),p.get()+size_t(w)*h*4}};
}
}
