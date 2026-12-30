#pragma once
#include "life/world/types.hpp"
#include "life/events/scheduler.hpp"
#include <filesystem>
namespace veyra::life {
class Simulation {
public:
    explicit Simulation(WorldState state);
    static Simulation town(size_t population,std::uint64_t seed=1,bool playable=false);
    const WorldState& state()const{return world_;}
    const Agent& agent(Id id)const{return world_.agents.at(id);}
    Needs needs(Id id)const;
    void advance(Minute amount);
    void runUntil(Minute target);
    void scheduleClosure(Id firm,Minute at);
    bool manualAction(Id id,Action action,Minute duration=0);
    void cancelManual(Id id);
    // Physical scene adapter reports a controlled actor crossing a site boundary.
    bool enterSite(Id id,Id site);
    bool converse(Id first,Id second);
    Summary summary()const;
    void validate()const;
    size_t pendingEvents()const{return scheduler_.size();}
    std::uint64_t digest()const;
    std::vector<std::uint8_t> serialize()const;
    static Simulation deserialize(const std::vector<std::uint8_t>& bytes);
    void save(const std::filesystem::path& path)const;
    static Simulation load(const std::filesystem::path& path);
private:
    struct Loaded{};
    Simulation(WorldState world,Scheduler scheduler,Loaded):world_(std::move(world)),scheduler_(std::move(scheduler)){}
    WorldState world_;
    Scheduler scheduler_;
    void record(EventType type,Id actor=none,Id subject=none,std::int64_t value=0);
    void dispatch(Scheduled event);
    void decide(Agent& actor);
    bool start(Agent& actor);
    void complete(Agent& actor);
    void fail(Agent& actor);
    void finish(Agent& actor,Minute delay=1);
    void relocate(Agent& actor,Id site);
    void loseJob(Agent& actor);
    bool canChat(const Agent& a,const Agent& b)const;
    void releaseChat(Agent& actor);
};
}
