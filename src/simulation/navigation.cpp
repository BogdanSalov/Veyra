#include "simulation/world.hpp"
#include <queue>
#include <array>
#include <limits>
namespace veyra {
bool World::free(Vec2 p,float radius) const {
    if(std::abs(p.x)>23-radius||std::abs(p.y)>23-radius)return false;
    for(auto& c:obstacles) {
        if(c.center.y-c.half.y>1.7f||c.center.y+c.half.y<.02f)continue;
        if(std::abs(p.x-c.center.x)<c.half.x+radius&&
           std::abs(p.y-c.center.z)<c.half.z+radius)return false;
    }
    return true;
}
bool World::cameraFree(Vec3 p,float r)const {
    if(p.y<.08f||std::abs(p.x)>23||std::abs(p.z)>23)return false;
    for(auto& c:obstacles)
        if(glm::all(glm::lessThan(glm::abs(p-c.center),c.half+Vec3(r))))return false;
    return true;
}
std::vector<Vec2> World::route(Vec2 start,Vec2 goal)const {
    constexpr int N=185;constexpr float step=.25f;
    auto pos=[&](int i){return Vec2(float(i%N)*step-23,float(i/N)*step-23);};
    auto visible=[&](Vec2 a,Vec2 b){
        int n=std::max(1,int(std::ceil(glm::length(b-a)/.10f)));
        for(int i=0;i<=n;++i)if(!free(glm::mix(a,b,float(i)/n)))return false;
        return true;
    };
    if(!free(start)||!free(goal))return {};
    if(visible(start,goal))return {goal};
    auto nearest=[&](Vec2 p){
        int index=-1;float best=1;
        int cx=int(std::round((p.x+23)/step)),cy=int(std::round((p.y+23)/step));
        for(int y=std::max(0,cy-4);y<=std::min(N-1,cy+4);++y)
        for(int x=std::max(0,cx-4);x<=std::min(N-1,cx+4);++x){int i=y*N+x;
            float d=glm::length(pos(i)-p);
            if(d<best&&free(pos(i))&&visible(p,pos(i))){best=d;index=i;}
        }return index;
    };
    int s=nearest(start),g=nearest(goal);
    if(s<0||g<0)return {};
    std::array<int,N*N> came;
    came.fill(-1);came[s]=s;
    std::queue<int> queue;queue.push(s);
    while(!queue.empty()){
        int i=queue.front();queue.pop();
        if(i==g)break;
        int x=i%N,y=i/N;
        const int dx[]={1,-1,0,0},dy[]={0,0,1,-1};
        for(int k=0;k<4;++k){
            int nx=x+dx[k],ny=y+dy[k],j=ny*N+nx;
            if(nx<0||ny<0||nx>=N||ny>=N)continue;
            if(came[j]>=0||!visible(pos(i),pos(j)))continue;
            came[j]=i;queue.push(j);
        }
    }
    if(came[g]<0)return {};
    std::vector<Vec2> raw;
    for(int i=g;i!=s;i=came[i])raw.push_back(pos(i));
    raw.push_back(pos(s));std::reverse(raw.begin(),raw.end());raw.push_back(goal);
    // Greedy line-of-sight smoothing.
    std::vector<Vec2> path;Vec2 origin=start;
    for(size_t i=0;i<raw.size();){
        size_t far=i;
        for(size_t j=i+1;j<raw.size()&&visible(origin,raw[j]);++j)far=j;
        path.push_back(raw[far]);origin=raw[far];i=far+1;
    }
    return path;
}
}
