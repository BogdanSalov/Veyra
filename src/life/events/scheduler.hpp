#pragma once
#include "life/world/types.hpp"
#include <queue>
#include <stdexcept>
namespace veyra::life {
class Scheduler {
    struct Later {
        bool operator()(const Scheduled& a,const Scheduled& b)const {
            return a.due!=b.due?a.due>b.due:a.sequence>b.sequence;
        }
    };
    std::priority_queue<Scheduled,std::vector<Scheduled>,Later> queue_;
    std::uint64_t sequence_=0;
public:
    void push(Minute due,ScheduleKind kind,Id id=none,std::uint64_t token=0){
        queue_.push({due,sequence_++,kind,id,token});
    }
    bool empty()const{return queue_.empty();}
    const Scheduled& next()const{return queue_.top();}
    Scheduled pop(){auto e=queue_.top();queue_.pop();return e;}
    std::size_t size()const{return queue_.size();}
    std::uint64_t sequence()const{return sequence_;}
    std::vector<Scheduled> ordered()const{
        auto q=queue_;std::vector<Scheduled> result;result.reserve(q.size());
        while(!q.empty()){result.push_back(q.top());q.pop();}
        return result;
    }
    void restore(std::vector<Scheduled> events,std::uint64_t sequence){
        queue_={};sequence_=sequence;
        for(auto e:events){if(e.sequence>=sequence)throw std::runtime_error("invalid queue sequence");queue_.push(e);}
    }
};
}
