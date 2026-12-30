#pragma once
#include <array>
#include <deque>
#include <cstdint>
#include <limits>
#include <string>
#include <vector>
namespace veyra::life {
using Minute=std::uint64_t;
using Money=std::int64_t; // integer cents, not floating-point currency
using Id=std::uint32_t;
inline constexpr Id none=std::numeric_limits<Id>::max();
inline constexpr Minute dayMinutes=1440;
inline constexpr Minute never=std::numeric_limits<Minute>::max();
enum class Need:std::uint8_t { Food,Energy,Fun,Social,Hygiene,Count };
enum class Goal:std::uint8_t { Eat,Rest,Work,Shop,Socialize,Leisure,Wash,FindJob,Wait,Count };
enum class Action:std::uint8_t { Travel,Meal,Sleep,Work,BuyGroceries,Chat,Relax,Wash,Apply,Wait,Count };
enum class SiteKind:std::uint8_t { Home,Workplace,Market,Park,JobOffice,Count };
enum class Aspiration:std::uint8_t { Security,Career,Connection,Comfort,Count };
inline const char* name(Aspiration a){
    constexpr const char* labels[]={"Security","Career","Connection","Comfort"};
    return a<Aspiration::Count?labels[static_cast<size_t>(a)]:"Invalid";
}
enum class Phase:std::uint8_t { Idle,Executing };
enum class EventType:std::uint8_t {
    GoalChosen,Travelled,Ate,Slept,Worked,Purchased,Talked,Relaxed,Washed,Hired,
    PlanFailed,FirmClosed,Restocked,JobLost,Waited,BillsPaid,Count
};
enum class ScheduleKind:std::uint8_t { Wake,Complete,Daily,CloseFirm,Count };
using Needs=std::array<float,static_cast<size_t>(Need::Count)>;
inline constexpr size_t needIndex(Need n){return static_cast<size_t>(n);}
inline constexpr size_t goalIndex(Goal g){return static_cast<size_t>(g);}
inline const char* name(Goal g){
    constexpr const char* labels[]={"Eat","Rest","Work","Shop","Socialize","Leisure","Wash","FindJob","Wait"};
    return g<Goal::Count?labels[goalIndex(g)]:"Invalid";
}
inline const char* name(Action a){
    constexpr const char* labels[]={"Travel","Meal","Sleep","Work","Buy groceries","Chat","Relax","Wash","Apply","Wait"};
    return a<Action::Count?labels[static_cast<size_t>(a)]:"Invalid";
}
inline const char* name(EventType e){
    constexpr const char* labels[]={"goal","travel","meal","sleep","shift","purchase","talk","relax","wash","hire","plan_failed","firm_closed","restock","job_lost","wait","bills_paid"};
    return e<EventType::Count?labels[static_cast<size_t>(e)]:"invalid";
}
struct Personality {
    float openness=.5f,conscientiousness=.5f,extraversion=.5f,agreeableness=.5f,neuroticism=.5f;
};
struct JobBelief {
    Id firm=none;
    bool open=false;
    unsigned vacancies=0;
    Money wage=0;
    Minute observed=0;
};
struct Beliefs {
    int pantry=-1,marketStock=-1;
    Money householdCash=0,householdArrears=0,marketPrice=0;
    Minute homeObserved=never,marketObserved=never;
    std::vector<JobBelief> jobs;
};
struct Memory {
    Minute time=0;
    EventType type=EventType::Waited;
    Id subject=none;
    std::int64_t value=0;
};
struct Relationship {
    Id other=none;
    float trust=.45f,affection=.4f,familiarity=.1f;
    Minute lastContact=never;
    bool family=false;
};
struct Step {
    Action action=Action::Wait;
    Id site=none;
    Id subject=none;
    Minute duration=1; // travel and shift duration can be calculated at dispatch
};
struct Intention {
    Goal goal=Goal::Wait;
    float score=0;
    std::vector<Step> plan;
    std::uint32_t cursor=0;
    Phase phase=Phase::Idle;
    Minute started=0,due=0;
    std::uint64_t token=0; // stale scheduler entry invalidation
    bool manual=false;
    const Step* current()const {return cursor<plan.size()?&plan[cursor]:nullptr;}
};
struct Agent {
    Id id=none,household=none,site=none,employer=none;
    std::string name;
    bool controlled=false;
    unsigned age=18; // starting age; time-derived age exposed separately
    Minute lastNeeds=0;
    Needs needs{80,80,80,80,80};
    Personality personality;
    Aspiration aspiration=Aspiration::Security;
    Id chatWith=none; // exclusive reciprocal conversation reservation
    Beliefs beliefs;
    std::vector<Memory> memory;
    std::vector<Relationship> relationships;
    Intention intention;
    std::array<Minute,static_cast<size_t>(Goal::Count)> cooldown{};
    Minute lastShiftDay=never;
    std::uint64_t meals=0,shifts=0,conversations=0,failedPlans=0;
    Money earned=0;
};
struct Site {
    Id id=none;
    SiteKind kind=SiteKind::Home;
    Id owner=none;
    std::string name;
    int x=0,z=0; // abstract city grid, not render transforms
};
struct Household {
    Id id=none,home=none;
    Money cash=0;
    int food=0;
    std::vector<Id> members;
    Money dailyBill=0,arrears=0,earnings=0,spending=0;
};
struct Firm {
    Id id=none,site=none;
    std::string name;
    Money cash=0,wage=0;
    unsigned capacity=0,assigned=0;
    bool active=true;
};
struct Market {
    Id site=none;
    Money cash=0,price=0;
    int stock=0,targetStock=0;
};
struct Metrics {
    std::uint64_t decisions=0,actions=0,failures=0,meals=0,shifts=0,purchases=0,
        groceryUnits=0,conversations=0,hires=0,jobLosses=0,closures=0,restocked=0,travels=0;
    Money wages=0,retailRevenue=0,billsPaid=0;
};
struct WorldEvent {
    Minute time=0;
    EventType type=EventType::Waited;
    Id actor=none,subject=none;
    std::int64_t value=0;
};
struct Scheduled {
    Minute due=0;
    std::uint64_t sequence=0;
    ScheduleKind kind=ScheduleKind::Wake;
    Id id=none;
    std::uint64_t token=0;
};
struct WorldState {
    Minute now=8*60;
    std::uint64_t seed=1;
    std::vector<Agent> agents;
    std::vector<Household> households;
    std::vector<Site> sites;
    std::vector<Firm> firms;
    Market market;
    Id park=none,jobOffice=none;
    Money treasury=0,initialMoney=0;
    Metrics metrics;
    std::deque<WorldEvent> recentEvents;
    // Rebuilt from agent positions on load; never stores pointers or render data.
    std::vector<std::vector<Id>> occupants;
};
struct Summary {
    Minute time=0;
    size_t population=0,employed=0,unemployed=0,atHome=0,travelling=0;
    float food=0,energy=0,fun=0,social=0,hygiene=0;
    Money householdCash=0,firmCash=0,marketCash=0,treasury=0,totalMoney=0,householdArrears=0;
    int groceries=0,marketStock=0;
    Metrics metrics;
};
}
