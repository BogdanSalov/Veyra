#include "render/hud.hpp"
#include <cctype>
#include <string_view>
namespace veyra {
namespace {
struct Glyph {char letter;std::array<unsigned char,7> rows;};
constexpr Glyph font[]={
{'A',{14,17,17,31,17,17,17}},{'B',{30,17,17,30,17,17,30}},{'C',{14,17,16,16,16,17,14}},
{'D',{30,17,17,17,17,17,30}},{'E',{31,16,16,30,16,16,31}},{'F',{31,16,16,30,16,16,16}},
{'G',{14,17,16,23,17,17,14}},{'H',{17,17,17,31,17,17,17}},{'I',{14,4,4,4,4,4,14}},
{'J',{7,2,2,2,2,18,12}},{'K',{17,18,20,24,20,18,17}},{'L',{16,16,16,16,16,16,31}},
{'M',{17,27,21,21,17,17,17}},{'N',{17,25,21,19,17,17,17}},{'O',{14,17,17,17,17,17,14}},
{'P',{30,17,17,30,16,16,16}},{'Q',{14,17,17,17,21,18,13}},{'R',{30,17,17,30,20,18,17}},
{'S',{15,16,16,14,1,1,30}},{'T',{31,4,4,4,4,4,4}},{'U',{17,17,17,17,17,17,14}},
{'V',{17,17,17,17,17,10,4}},{'W',{17,17,17,21,21,27,17}},{'X',{17,17,10,4,10,17,17}},
{'Y',{17,17,10,4,4,4,4}},{'Z',{31,1,2,4,8,16,31}},
{'0',{14,17,19,21,25,17,14}},{'1',{4,12,4,4,4,4,14}},{'2',{14,17,1,2,4,8,31}},
{'3',{30,1,1,14,1,1,30}},{'4',{2,6,10,18,31,2,2}},{'5',{31,16,16,30,1,1,30}},
{'6',{14,16,16,30,17,17,14}},{'7',{31,1,2,4,8,8,8}},{'8',{14,17,17,14,17,17,14}},
{'9',{14,17,17,15,1,1,14}},{':',{0,4,4,0,4,4,0}},{'.',{0,0,0,0,0,4,4}},
{'-',{0,0,0,31,0,0,0}},{'|',{4,4,4,4,4,4,4}},{'/',{1,2,2,4,8,8,16}},
{'?',{14,17,1,2,4,0,4}},{'+',{0,4,4,31,4,4,0}},{' ',{0,0,0,0,0,0,0}}
};
const auto& glyph(char c){
    for(const auto& g:font)if(g.letter==std::toupper(static_cast<unsigned char>(c)))return g.rows;
    return font[sizeof(font)/sizeof(font[0])-2].rows;
}
struct Canvas {
    float width,height,scale;std::vector<HudVertex> out;
    void rect(float x,float y,float w,float h,Vec4 color){
        if(w<=0||h<=0)return;
        auto p=[&](float a,float b){return HudVertex{{a*scale/width*2-1,b*scale/height*2-1},color};};
        auto a=p(x,y),b=p(x+w,y),c=p(x+w,y+h),d=p(x,y+h);
        out.insert(out.end(),{a,b,c,a,c,d});
    }
    void text(float x,float y,std::string_view s,float size,Vec4 c,float maxWidth=400){
        float origin=x;
        for(char ch:s){
            if(x-origin+5*size>maxWidth)break;
            auto& g=glyph(ch);for(int row=0;row<7;++row)for(int col=0;col<5;++col)
                if(g[row]&(1<<(4-col)))rect(x+col*size,y+row*size,size,size,c);
            x+=6*size;
        }
    }
};
}
std::vector<HudVertex> buildHud(const Hud& hud,unsigned w,unsigned h){
    if(!hud.enabled||!w||!h)return {};
    Canvas c{float(w),float(h),std::min(float(w)/1280,float(h)/720)};
    float width=float(w)/c.scale,height=float(h)/c.scale;
    Vec4 panel{.015f,.027f,.038f,.88f},white{.92f,.96f,.98f,1},muted{.55f,.69f,.73f,1},accent{.17f,.83f,.67f,1};
    c.rect(18,18,288,116,panel);c.rect(18,18,4,116,accent);
    c.text(32,30,hud.location,2,white,260);c.text(32,51,hud.time,1.5f,muted,260);
    c.text(32,71,hud.cash,1.5f,white,260);c.text(32,91,hud.pantry,1.5f,white,260);
    c.text(32,111,hud.job,1.5f,muted,260);
    float bottom=height-145;
    c.rect(18,bottom,254,127,panel);
    constexpr std::string_view labels[]={"HUNGER","ENERGY","FUN","SOCIAL","HYGIENE"};
    for(size_t i=0;i<5;++i){
        float y=bottom+12+22*i;float v=std::clamp(hud.needs[i]/100.f,0.f,1.f);
        c.text(29,y,labels[i],1.5f,white,80);
        c.rect(111,y,146,12,{.12f,.18f,.20f,1});
        c.rect(111,y,146*v,12,v>.35f?accent:Vec4(.93f,.35f,.19f,1));
    }
    if(!hud.map.empty()){
        float x=width-222,y=18;
        c.rect(x,y,204,198,panel);c.text(x+10,y+10,"DISTRICT   N",1.5f,white,185);
        float mx=x+102,my=y+109;
        auto mp=[&](Vec2 p){return Vec2(mx+p.x*3.5f,my+p.y*3.5f);};
        c.rect(mx-39,y+27,7,164,{.16f,.24f,.27f,1});c.rect(mx+32,y+27,7,164,{.16f,.24f,.27f,1});
        c.rect(x+19,my+31,166,7,{.16f,.24f,.27f,1});
        for(const auto& mark:hud.map){
            auto p=mp(mark.position);c.rect(p.x-4,p.y-4,8,8,muted);
            c.text(p.x-3.f*mark.label.size(),p.y-13,mark.label,1,white,60);
        }
        auto p=mp(hud.playerMap);c.rect(p.x-3,p.y-3,6,6,accent);
    }
    // Crosshair and contextual interaction near it; actual world affordance chosen by World.
    c.rect(width/2-5,height/2-1,10,2,white);c.rect(width/2-1,height/2-5,2,10,white);
    float center=width/2-168;
    if(!hud.prompt.empty()||!hud.nearby.empty()||!hud.physical.empty()){
        c.rect(center,height*.61f,336,62,panel);
        c.text(center+12,height*.61f+8,hud.prompt,1.5f,white,312);
        c.text(center+12,height*.61f+26,hud.nearby,1.5f,accent,312);
        c.text(center+12,height*.61f+44,hud.physical,1.5f,white,312);
    }
    if(!hud.action.empty()){
        c.rect(center,height*.71f,336,44,panel);
        c.text(center+12,height*.71f+8,hud.action,1.5f,white,312);
        c.rect(center+12,height*.71f+29,312,6,{.12f,.18f,.20f,1});
        c.rect(center+12,height*.71f+29,312*std::clamp(hud.progress,0.f,1.f),6,accent);
    }
    if(!hud.message.empty()){
        c.rect(width/2-220,20,440,30,panel);
        c.text(width/2-208,30,hud.message,1.5f,white,416);
    }
    c.rect(width-383,height-61,365,43,panel);
    c.text(width-374,height-54,"WASD MOVE  SPACE JUMP  C CROUCH  G GRAB",1.25f,muted,348);
    c.text(width-374,height-35,"V CAMERA  R DOOR  T WAIT 1H  "+hud.physicsInfo,1.25f,muted,348);
    return std::move(c.out);
}
}
