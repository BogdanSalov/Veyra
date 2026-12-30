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
void vector3(std::ostream& out,Vec3 v){f32(out,v.x);f32(out,v.y);f32(out,v.z);}
Vec3 vector3(std::istream& in){return {f32(in),f32(in),f32(in)};}
void quaternion(std::ostream& out,glm::quat q){f32(out,q.w);f32(out,q.x);f32(out,q.y);f32(out,q.z);}
glm::quat quaternion(std::istream& in){return {f32(in),f32(in),f32(in),f32(in)};}
}
void Game::saveGame(const std::filesystem::path& path)const{
    auto payload=world.sim().serialize();
    auto tmp=path;tmp+=".tmp";
    try{
        std::ofstream out(tmp,std::ios::binary|std::ios::trunc);
        out.write("VYRG",4);write(out,uint32_t(2));
        f32(out,world.player.position.x);f32(out,world.player.position.y);f32(out,world.player.yaw);
        f32(out,yaw_);f32(out,pitch_);write(out,uint32_t(thirdPerson_));
        write(out,uint32_t(world.player.station+1));
        write(out,std::bit_cast<uint64_t>(world.minuteFraction()));write(out,uint64_t(payload.size()));
        out.write(reinterpret_cast<const char*>(payload.data()),std::streamsize(payload.size()));
        auto playerPhysics=world.physicsWorld().character(world.player.character);
        f32(out,playerPhysics.feet.y);vector3(out,playerPhysics.velocity);write(out,uint32_t(playerPhysics.crouched));
        write(out,uint32_t(world.doorOpen));write(out,held_);
        write(out,uint32_t(props_.size()));
        for(auto& prop:props_){
            write(out,prop.id);auto body=world.physicsWorld().body(prop.id);
            vector3(out,body.position);quaternion(out,body.rotation);vector3(out,body.linear);vector3(out,body.angular);write(out,uint32_t(body.active));
        }
        out.close();if(!out)throw std::runtime_error("cannot write game checkpoint");
        std::filesystem::rename(tmp,path);
    }catch(...){std::error_code ec;std::filesystem::remove(tmp,ec);throw;}
}
void Game::loadGame(const std::filesystem::path& path){
    std::ifstream in(path,std::ios::binary);char magic[4]{};
    in.read(magic,4);if(!in||std::string_view(magic,4)!="VYRG")throw std::runtime_error("unsupported game checkpoint");
    auto version=read<uint32_t>(in);if(version!=1&&version!=2)throw std::runtime_error("unsupported game checkpoint version");
    Vec2 position{f32(in),f32(in)};float facing=f32(in),yaw=f32(in),pitch=f32(in);
    uint32_t third=read<uint32_t>(in),station=read<uint32_t>(in);
    double fraction=std::bit_cast<double>(read<uint64_t>(in));auto size=read<uint64_t>(in);
    if(!std::isfinite(yaw)||!std::isfinite(pitch)||std::abs(pitch)>1.35f||third>1||station>1024||size>512ull*1024*1024)
        throw std::runtime_error("invalid game checkpoint");
    std::vector<uint8_t> bytes(size,0);in.read(reinterpret_cast<char*>(bytes.data()),std::streamsize(size));
    if(!in)throw std::runtime_error("invalid game checkpoint payload");
    float height=0;Vec3 velocity{};bool crouched=false,doorOpen=true;physics::BodyId held=physics::invalid;
    std::vector<physics::BodyState> states;
    if(version==2){
        height=f32(in);velocity=vector3(in);auto c=read<uint32_t>(in),d=read<uint32_t>(in);held=read<uint32_t>(in);
        if(c>1||d>1||!std::isfinite(height)||!std::isfinite(velocity.x)||!std::isfinite(velocity.y)||!std::isfinite(velocity.z)||glm::length(velocity)>100)throw std::runtime_error("invalid player physics checkpoint");
        crouched=c!=0;doorOpen=d!=0;
        auto count=read<uint32_t>(in);if(count!=props_.size())throw std::runtime_error("incompatible physical scene checkpoint");
        for(auto& prop:props_){
            if(read<uint32_t>(in)!=prop.id)throw std::runtime_error("incompatible physical prop ID");
            physics::BodyState s;s.position=vector3(in);s.rotation=quaternion(in);s.linear=vector3(in);s.angular=vector3(in);
            auto a=read<uint32_t>(in);if(a>1)throw std::runtime_error("invalid physics active flag");s.active=a!=0;states.push_back(s);
        }
        if(held!=physics::invalid&&!world.physicsWorld().grabbable(held))throw std::runtime_error("invalid carried object");
    }
    if(in.peek()!=EOF)throw std::runtime_error("unexpected game checkpoint tail");
    world.useSimulation(life::Simulation::deserialize(bytes),true);
    if(version==2){
        world.doorOpen=doorOpen;world.physicsWorld().setDoorAngle(world.door,doorOpen?-1.50f:0.f);
        for(size_t i=0;i<states.size();++i)world.physicsWorld().restoreBody(props_[i].id,states[i]);
    }
    world.restorePlayer(position,facing,int(station)-1,fraction,height,velocity,crouched);held_=held;
    yaw_=yaw;pitch_=pitch;thirdPerson_=third!=0;move_=Vec2(0);
}
}
