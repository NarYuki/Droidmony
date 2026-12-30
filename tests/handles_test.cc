#include "../drivers/vkbridge/handles.h"
#include <cassert>
#include <cstdio>
#include <unordered_set>
#include <vector>

struct Record { uint64_t device,pass,value; };
int main(){
    HandleTable<Record> ids;
    assert(!ids.get(0)&&!ids.erase(0)&&!ids.get(UINT64_MAX));
    std::vector<uint64_t> live;
    for(unsigned i=0;i<8192;i++)live.push_back(ids.add({i%4,i%13,i+1}));
    auto dead=live[3];
    assert(ids.erase(dead)&&!ids.erase(dead)&&!ids.get(dead));
    auto fresh=ids.add({3,3,4});
    assert((uint32_t)fresh==(uint32_t)dead&&fresh!=dead);
    live[3]=fresh;
    assert(!ids.erase(dead)&&ids.get(fresh)->value==4);
    for(unsigned i=0;i<live.size();i++){
        assert(ids.get(live[i])&&ids.get(live[i])->value==i+1);
        assert(!ids.get(uint32_t(live[i])));
    }
    auto filter=[](const Record& r){return r.device==2&&r.pass==11;};
    assert(ids.find(filter));
    ids.drop(filter);
    assert(!ids.find(filter));
    for(unsigned i=0;i<live.size();i++)
        assert(bool(ids.get(live[i]))!=(i%4==2&&i%13==11));
    ids.drop([](const Record&){return true;});
    for(auto id:live)assert(!ids.erase(id));
    for(unsigned j=0;j<50;++j){
        for(unsigned i=0;i<live.size();++i)live[i]=ids.add({i%3,j,i});
        ids.drop([j](const Record& v){return v.pass==j&&v.device==1;});
        for(unsigned i=0;i<live.size();++i)assert(ids.erase(live[i])==(i%3!=1));
    }
    HandleTable<Record,3> small;
    std::unordered_set<uint64_t> seen;
    for(unsigned i=0;i<5000;i++){
        auto id=small.add({1,i,i});
        assert(seen.insert(id).second&&small.get(id)->pass==i&&small.erase(id));
        assert(!small.get(id));
    }
    puts("Handle table OK: reuse, wrong generation, pool reset, device exit and counter exhaustion");
}
