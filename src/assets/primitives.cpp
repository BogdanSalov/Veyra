#include "assets/primitives.hpp"
#include <numbers>
namespace veyra {
Mesh sphereMesh(unsigned rings,unsigned segments){
    Mesh m{"unit_sphere"};rings=std::max(3u,rings);segments=std::max(6u,segments);
    constexpr float pi=std::numbers::pi_v<float>;
    for(unsigned y=0;y<=rings;++y)for(unsigned x=0;x<=segments;++x){
        float t=float(y)/rings*pi,p=float(x)/segments*pi*2;
        Vec3 n{std::sin(t)*std::cos(p),std::cos(t),std::sin(t)*std::sin(p)};
        m.vertices.push_back({n*.5f,n,{float(x)/segments,float(y)/rings}});
    }
    for(unsigned y=0;y<rings;++y)for(unsigned x=0;x<segments;++x){
        auto a=y*(segments+1)+x,b=a+segments+1;
        m.indices.insert(m.indices.end(),{a,b,a+1,a+1,b,b+1});
    }
    return m;
}
Mesh cylinderMesh(unsigned segments){
    Mesh m{"unit_cylinder"};segments=std::max(6u,segments);constexpr float pi=std::numbers::pi_v<float>;
    for(unsigned x=0;x<=segments;++x){
        float a=float(x)/segments*pi*2;Vec3 n{std::cos(a),0,std::sin(a)};
        m.vertices.push_back({n*.5f+Vec3(0,-.5f,0),n,{float(x)/segments,0}});
        m.vertices.push_back({n*.5f+Vec3(0,.5f,0),n,{float(x)/segments,1}});
    }
    for(unsigned x=0;x<segments;++x){uint32_t a=x*2;m.indices.insert(m.indices.end(),{a,a+1,a+2,a+1,a+3,a+2});}
    for(float side:{-1.f,1.f}){
        uint32_t center=m.vertices.size();m.vertices.push_back({{0,side*.5f,0},{0,side,0},{.5f,.5f}});
        for(unsigned x=0;x<=segments;++x){
            float a=float(x)/segments*pi*2;Vec3 p{.5f*std::cos(a),side*.5f,.5f*std::sin(a)};
            m.vertices.push_back({p,{0,side,0},{p.x+.5f,p.z+.5f}});
        }
        for(unsigned x=0;x<segments;++x){
            if(side>0)m.indices.insert(m.indices.end(),{center,center+x+2,center+x+1});
            else m.indices.insert(m.indices.end(),{center,center+x+1,center+x+2});
        }
    }
    return m;
}
}
