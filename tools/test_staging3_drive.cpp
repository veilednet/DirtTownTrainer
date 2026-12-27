#include "../src/features/staging3_drive.h"
#include <cassert>
#include <cstring>
#include <cstdio>
#include <initializer_list>
int main(){
    using namespace staging3_drive;
    for (const char* id : {"2d4db417ddf2","a6b08be93651","6b14b4017d86","8bc760ee0dcf","c0b48cb517ec","778e4f870e24","b9b1e6c63227","d92831bb5c11"}) {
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
    // a tracked or wheel-driven machine: no road drive, figures of a track loader and a small digger
    auto rimpullNow=[&]{return rimpullDrive(L,spec,[](uintptr_t p,auto& v){memcpy(&v,(void*)p,sizeof(v));return true;});};
    memset(data,0,sizeof data);data[L->ready]=1;
    assert(!lookupNow());assert(!rimpullNow());
    if(!L->road)continue;
    auto drive=[&](float rated,float idle,float pull,float power,float top){set(L->rated,rated);set(L->idle,idle);set(L->rimpull,pull);set(L->power,power);set(L->top,top);};
    drive(2500,850,35300,54400,3.6111111f);assert(lookupNow()==spec&&rimpullNow());
    drive(2400,850,50500,33600,1.3888889f);assert(lookupNow()==spec&&rimpullNow());
    drive(2400,850,50500*20.f,33600*20.f,13.9f);assert(lookupNow()==spec);          // scaled by the trainer
    data[L->ready]=0;assert(!lookupNow());data[L->ready]=1;
    data[L->road]=1;assert(!lookupNow()&&!rimpullNow());data[L->road]=0;              // a road drive is read as one
    drive(1800,600,0,0,0);assert(!lookupNow());                                       // a trailer
    drive(850,2400,50500,33600,1.4f);assert(!lookupNow());
    drive(2400,850,NAN,33600,1.4f);assert(!lookupNow());
    }
    assert(!layout("25c710534b58"));
    puts("PASS road, hydrostatic and wheel drives, inactive spec, trailer and invalid figures");
}
