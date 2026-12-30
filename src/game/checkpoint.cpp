#include "game/game.hpp"
#include <bit>
#include <fstream>
#include <type_traits>
namespace veyra {
namespace {
template<class U>void write(std::ostream& out,U value){
    static_assert(std::is_unsigned_v<U>);
    for(unsigned i=0;i<sizeof(U);++i)out.put(char(value>>(i*8)));
}
template<class U>U read(std::istream& in){
    static_assert(std::is_unsigned_v<U>);
    U value=0;for(unsigned i=0;i<sizeof(U);++i){int v=in.get();if(v<0)throw std::runtime_error("truncated game checkpoint");value|=U(v)<<(i*8);}
    return value;
}
void f32(std::ostream& out,float v){write(out,std::bit_cast<uint32_t>(v));}
float f32(std::istream& in){return std::bit_cast<float>(read<uint32_t>(in));}
}
void Game::saveGame(const std::filesystem::path& path)const{
    auto payload=world.sim().serialize();
    auto tmp=path;tmp+=".tmp";
    try{
        std::ofstream out(tmp,std::ios::binary|std::ios::trunc);
        out.write("VYRG",4);write(out,uint32_t(1));
        f32(out,world.player.position.x);f32(out,world.player.position.y);f32(out,world.player.yaw);
        f32(out,yaw_);f32(out,pitch_);write(out,uint32_t(thirdPerson_));
        write(out,uint32_t(world.player.station+1));
        write(out,std::bit_cast<uint64_t>(world.minuteFraction()));write(out,uint64_t(payload.size()));
        out.write(reinterpret_cast<const char*>(payload.data()),std::streamsize(payload.size()));
        out.close();if(!out)throw std::runtime_error("cannot write game checkpoint");
        std::filesystem::rename(tmp,path);
    }catch(...){std::error_code ec;std::filesystem::remove(tmp,ec);throw;}
}
void Game::loadGame(const std::filesystem::path& path){
    std::ifstream in(path,std::ios::binary);char magic[4]{};
    in.read(magic,4);if(!in||std::string_view(magic,4)!="VYRG"||read<uint32_t>(in)!=1)throw std::runtime_error("unsupported game checkpoint");
    Vec2 position{f32(in),f32(in)};float facing=f32(in),yaw=f32(in),pitch=f32(in);
    uint32_t third=read<uint32_t>(in),station=read<uint32_t>(in);
    double fraction=std::bit_cast<double>(read<uint64_t>(in));auto size=read<uint64_t>(in);
    if(!std::isfinite(yaw)||!std::isfinite(pitch)||std::abs(pitch)>1.35f||third>1||station>1024||size>512ull*1024*1024)
        throw std::runtime_error("invalid game checkpoint");
    std::vector<uint8_t> bytes(size,0);in.read(reinterpret_cast<char*>(bytes.data()),std::streamsize(size));
    if(!in||in.peek()!=EOF)throw std::runtime_error("invalid game checkpoint payload");
    world.useSimulation(life::Simulation::deserialize(bytes),true);
    world.restorePlayer(position,facing,int(station)-1,fraction);
    yaw_=yaw;pitch_=pitch;thirdPerson_=third!=0;move_=Vec2(0);
}
}
