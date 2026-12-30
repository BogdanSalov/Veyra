#include "life/simulation.hpp"
#include "life/world/scenario.hpp"
#include <bit>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <type_traits>
namespace veyra::life {
namespace {
constexpr std::uint32_t magic=0x41525956; // VYRA, little-endian
constexpr std::uint32_t version=1;
template<class>struct sequence:std::false_type{};
template<class T,class A>struct sequence<std::vector<T,A>>:std::true_type{};
template<class T,class A>struct sequence<std::deque<T,A>>:std::true_type{};
template<class>struct array:std::false_type{};
template<class T,size_t N>struct array<std::array<T,N>>:std::true_type{};
template<class AR,class T>void field(AR& ar,T& v);
struct Writer {
    static constexpr bool reading=false;
    std::vector<std::uint8_t> data;
    template<class U>void number(U x){
        using V=std::make_unsigned_t<U>;V value=static_cast<V>(x);
        for(unsigned i=0;i<sizeof(V);++i)data.push_back(std::uint8_t(value>>(i*8)));
    }
    template<class... T>void operator()(const T&... v){(field(*this,v),...);}
};
struct Reader {
    static constexpr bool reading=true;
    const std::vector<std::uint8_t>& data;
    size_t cursor=0;
    template<class U>void number(U& result){
        using V=std::make_unsigned_t<U>;V value=0;
        if(data.size()-cursor<sizeof(V))throw std::runtime_error("truncated snapshot");
        for(unsigned i=0;i<sizeof(V);++i)value|=V(data[cursor++])<<(i*8);
        result=static_cast<U>(value);
    }
    template<class... T>void operator()(T&... v){(field(*this,v),...);}
};
template<class AR,class T>void field(AR& ar,T& v){
    using U=std::remove_cv_t<T>;
    if constexpr(std::is_same_v<U,bool>){
        std::uint8_t x=0;if constexpr(!AR::reading)x=v?1:0;
        ar.number(x);if constexpr(AR::reading){if(x>1)throw std::runtime_error("invalid bool");v=x!=0;}
    }else if constexpr(std::is_integral_v<U>){
        ar.number(v);
    }else if constexpr(std::is_enum_v<U>){
        std::underlying_type_t<U> x{};
        if constexpr(!AR::reading)x=static_cast<std::underlying_type_t<U>>(v);
        ar.number(x);if constexpr(AR::reading)v=static_cast<U>(x);
    }else if constexpr(std::is_same_v<U,float>){
        std::uint32_t x{};if constexpr(!AR::reading)x=std::bit_cast<std::uint32_t>(v);
        ar.number(x);if constexpr(AR::reading)v=std::bit_cast<float>(x);
    }else if constexpr(std::is_same_v<U,std::string>){
        std::uint32_t size=0;
        if constexpr(!AR::reading)size=static_cast<std::uint32_t>(v.size());
        ar.number(size);if(size>4096)throw std::runtime_error("snapshot string limit");
        if constexpr(AR::reading)v.resize(size);
        for(auto& c:v)ar.number(c);
    }else if constexpr(sequence<U>::value){
        std::uint32_t size=0;
        if constexpr(!AR::reading)size=static_cast<std::uint32_t>(v.size());
        ar.number(size);if(size>1000000)throw std::runtime_error("snapshot container limit");
        if constexpr(AR::reading)v.resize(size);
        for(auto& item:v)field(ar,item);
    }else if constexpr(array<U>::value){
        for(auto& item:v)field(ar,item);
    }else if constexpr(std::is_same_v<U,Personality>){ar(v.openness,v.conscientiousness,v.extraversion,v.agreeableness,v.neuroticism);
    }else if constexpr(std::is_same_v<U,JobBelief>){ar(v.firm,v.open,v.vacancies,v.wage,v.observed);
    }else if constexpr(std::is_same_v<U,Beliefs>){ar(v.pantry,v.marketStock,v.householdCash,v.householdArrears,v.marketPrice,v.homeObserved,v.marketObserved,v.jobs);
    }else if constexpr(std::is_same_v<U,Memory>){ar(v.time,v.type,v.subject,v.value);
    }else if constexpr(std::is_same_v<U,Relationship>){ar(v.other,v.trust,v.affection,v.familiarity,v.lastContact,v.family);
    }else if constexpr(std::is_same_v<U,Step>){ar(v.action,v.site,v.subject,v.duration);
    }else if constexpr(std::is_same_v<U,Intention>){ar(v.goal,v.score,v.plan,v.cursor,v.phase,v.started,v.due,v.token,v.manual);
    }else if constexpr(std::is_same_v<U,Agent>){ar(v.id,v.household,v.site,v.employer,v.name,v.controlled,v.age,v.lastNeeds,v.needs,v.personality,v.aspiration,v.chatWith,v.beliefs,v.memory,v.relationships,v.intention,v.cooldown,v.lastShiftDay,v.meals,v.shifts,v.conversations,v.failedPlans,v.earned);
    }else if constexpr(std::is_same_v<U,Site>){ar(v.id,v.kind,v.owner,v.name,v.x,v.z);
    }else if constexpr(std::is_same_v<U,Household>){ar(v.id,v.home,v.cash,v.food,v.members,v.dailyBill,v.arrears,v.earnings,v.spending);
    }else if constexpr(std::is_same_v<U,Firm>){ar(v.id,v.site,v.name,v.cash,v.wage,v.capacity,v.assigned,v.active);
    }else if constexpr(std::is_same_v<U,Market>){ar(v.site,v.cash,v.price,v.stock,v.targetStock);
    }else if constexpr(std::is_same_v<U,Metrics>){ar(v.decisions,v.actions,v.failures,v.meals,v.shifts,v.purchases,v.groceryUnits,v.conversations,v.hires,v.jobLosses,v.closures,v.restocked,v.travels,v.wages,v.retailRevenue,v.billsPaid);
    }else if constexpr(std::is_same_v<U,WorldEvent>){ar(v.time,v.type,v.actor,v.subject,v.value);
    }else if constexpr(std::is_same_v<U,Scheduled>){ar(v.due,v.sequence,v.kind,v.id,v.token);
    }else if constexpr(std::is_same_v<U,WorldState>){ar(v.now,v.seed,v.agents,v.households,v.sites,v.firms,v.market,v.park,v.jobOffice,v.treasury,v.initialMoney,v.metrics,v.recentEvents);
    }else static_assert(!sizeof(U),"unsupported snapshot type");
}
std::vector<std::uint8_t> encode(const WorldState& w,const Scheduler& scheduler){
    Writer out;auto ordered=scheduler.ordered();auto seq=scheduler.sequence();
    out(magic,version,w,seq,ordered);
    return std::move(out.data);
}
}
std::uint64_t Simulation::digest()const{
    auto bytes=encode(world_,scheduler_);
    std::uint64_t h=14695981039346656037ull;
    for(auto byte:bytes){h^=byte;h*=1099511628211ull;}return h;
}
std::vector<std::uint8_t> Simulation::serialize()const{validate();return encode(world_,scheduler_);}
void Simulation::save(const std::filesystem::path& path)const{
    auto bytes=serialize();
    auto tmp=path;tmp+=".tmp";
    try{
        std::ofstream out(tmp,std::ios::binary|std::ios::trunc);
        if(!out)throw std::runtime_error("cannot create snapshot");
        out.write(reinterpret_cast<const char*>(bytes.data()),std::streamsize(bytes.size()));
        out.close();if(!out)throw std::runtime_error("cannot write snapshot");
        std::filesystem::rename(tmp,path);
    }catch(...){std::error_code ec;std::filesystem::remove(tmp,ec);throw;}
}
Simulation Simulation::load(const std::filesystem::path& path){
    auto size=std::filesystem::file_size(path);
    if(size<8||size>512ull*1024*1024)throw std::runtime_error("snapshot size limit");
    std::ifstream in(path,std::ios::binary);
    if(!in)throw std::runtime_error("cannot open snapshot");
    std::vector<std::uint8_t> bytes(size_t(size),0);
    in.read(reinterpret_cast<char*>(bytes.data()),std::streamsize(size));
    if(!in)throw std::runtime_error("snapshot read failed");
    return deserialize(bytes);
}
Simulation Simulation::deserialize(const std::vector<std::uint8_t>& bytes){
    if(bytes.size()<8||bytes.size()>512ull*1024*1024)throw std::runtime_error("snapshot size limit");
    Reader ar{bytes};std::uint32_t marker=0,format=0;
    ar(marker,format);if(marker!=magic||format!=version)throw std::runtime_error("unsupported snapshot version");
    WorldState w;std::uint64_t sequence=0;std::vector<Scheduled> entries;
    ar(w,sequence,entries);if(ar.cursor!=bytes.size())throw std::runtime_error("unexpected snapshot tail");
    rebuildOccupancy(w);Scheduler scheduler;scheduler.restore(std::move(entries),sequence);
    Simulation sim(std::move(w),std::move(scheduler),Loaded{});sim.validate();return sim;
}
}
