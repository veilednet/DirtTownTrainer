#include "../src/features/staging3_drive.h"
#include <cassert>
#include <cstring>
#include <cstdio>
#include <initializer_list>
int main(){
    using namespace staging3_drive;
    for (const char* id : {"2d4db417ddf2","a6b08be93651","6b14b4017d86","8bc760ee0dcf","c0b48cb517ec"}) {
    const Layout* L=layout(id); assert(L);
    const uintptr_t specSlot=L->specSlot,torque=L->torque,brake=L->brake,speed=L->speed;
    alignas(16) unsigned char machine[0x2400]{},data[0x2400]{};
    uintptr_t spec=reinterpret_cast<uintptr_t>(data);
    memcpy(machine+specSlot,&spec,8);
    auto set=[&](uintptr_t offset,float value){memcpy(data+offset,&value,4);};
    auto lookupNow=[&]{return lookup(L,uintptr_t(machine),[](uintptr_t p,auto& v){memcpy(&v,(void*)p,sizeof(v));return true;});};
    set(L->diff,5.42f);set(L->ratio,1.33f);set(L->peak,.41f);
    set(L->steer,39);set(L->rate,.775f);set(torque,2450);set(brake,21000);set(speed,15.7f);
    assert(!lookupNow());
    data[L->ready]=1;assert(lookupNow()==spec);
    set(torque,1990);set(brake,8850);set(speed,19.5f);assert(lookupNow()==spec);
    set(torque,2310);set(brake,16800);set(speed,17);assert(lookupNow()==spec);
    set(torque,1);set(brake,180);assert(!lookupNow());
    set(torque,NAN);assert(!lookupNow());
    }
    assert(!layout("25c710534b58"));
    puts("PASS road drives, inactive spec, trailer and invalid torque");
}
