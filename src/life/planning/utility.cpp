#include "life/planning/utility.hpp"
#include "life/agents/agent.hpp"
#include <algorithm>
namespace veyra::life {
std::vector<Desire> desires(const WorldState& w,const Agent& a){
    auto n=needsAt(a,w.now);
    auto deficit=[&](Need need){return 100.f-n[needIndex(need)];};
    const auto& p=a.personality;
    Minute day=w.now/dayMinutes,t=w.now%dayMinutes;
    float food=deficit(Need::Food)*1.18f;
    float rest=deficit(Need::Energy)*1.13f;
    // Very low needs become urgent independently of personality.
    if(n[needIndex(Need::Food)]<25)food+=25;
    if(n[needIndex(Need::Energy)]<22)rest+=25;
    if(t>=22*60||t<5*60)rest+=25;
    float work=-1;
    bool believedOpen=true;
    for(const auto& b:a.beliefs.jobs)if(b.firm==a.employer)believedOpen=b.open;
    if(a.employer!=none&&believedOpen&&a.lastShiftDay!=day&&t>=8*60&&t<15*60){
        work=82.f+26.f*p.conscientiousness+8.f*p.neuroticism;
        if(n[needIndex(Need::Food)]<22||n[needIndex(Need::Energy)]<20)work-=55;
        if(a.aspiration==Aspiration::Career)work+=8;
        if(a.beliefs.homeObserved!=never&&(a.beliefs.householdCash<10000||a.beliefs.householdArrears>0))work+=10;
    }
    float shopping=a.beliefs.pantry>=0&&a.beliefs.pantry<=2?66.f+10*p.conscientiousness:8.f;
    if(a.beliefs.marketStock==0&&a.beliefs.marketObserved!=never&&w.now-a.beliefs.marketObserved<90)shopping-=50;
    if(a.beliefs.homeObserved!=never&&a.beliefs.householdCash<250)shopping-=35;
    float employment=(a.employer==none||!believedOpen)?43.f+25.f*p.conscientiousness:0.f;
    if(t<7*60||t>=19*60)employment-=30;
    if(a.aspiration==Aspiration::Career||a.aspiration==Aspiration::Security)employment+=8;
    if(a.beliefs.homeObserved!=never&&(a.beliefs.householdCash<10000||a.beliefs.householdArrears>0))employment+=14;
    // Recent observation of a saturated local job market postpones futile searches.
    bool recentlySaturated=a.beliefs.jobs.size()==w.firms.size()&&!a.beliefs.jobs.empty();
    for(auto& job:a.beliefs.jobs)
        if(w.now-job.observed>=360||(job.open&&job.vacancies>0))recentlySaturated=false;
    if(recentlySaturated)employment-=50;
    if(a.employer!=none&&believedOpen)employment=-100;
    std::vector<Desire> result{
        {Goal::Eat,food},{Goal::Rest,rest},{Goal::Work,work},{Goal::Shop,shopping},
        {Goal::Socialize,deficit(Need::Social)*(.85f+.40f*p.extraversion)+(a.aspiration==Aspiration::Connection?7.f:0.f)},
        {Goal::Leisure,deficit(Need::Fun)*(.8f+.32f*p.openness)+(a.aspiration==Aspiration::Comfort?6.f:0.f)},
        {Goal::Wash,deficit(Need::Hygiene)*(.85f+.30f*p.conscientiousness)},
        {Goal::FindJob,employment},{Goal::Wait,12.f}
    };
    for(auto& d:result){
        // Episodic failure memory affects subsequent choices beyond the hard cooldown.
        float rememberedPenalty=0;
        for(auto it=a.memory.rbegin();it!=a.memory.rend()&&w.now-it->time<180;++it)
            if(it->type==EventType::PlanFailed&&it->subject==static_cast<Id>(d.goal))rememberedPenalty+=6.f*(1.f-float(w.now-it->time)/180.f);
        bool critical=(d.goal==Goal::Eat&&n[needIndex(Need::Food)]<15)||(d.goal==Goal::Rest&&n[needIndex(Need::Energy)]<12);
        if(!critical)d.score-=std::min(24.f,rememberedPenalty);
        if(a.cooldown[goalIndex(d.goal)]>w.now&&d.goal!=Goal::Wait)d.score=-1000;
    }
    std::stable_sort(result.begin(),result.end(),[](auto a,auto b){return a.score>b.score;});
    return result;
}
}
