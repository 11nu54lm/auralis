// Share of the callback period that the mixer uses, with everything on. check_load [rate block]
#include "Calypso.hpp"
#include <cstdio>
#include <vector>
int main(int argc,char **argv){
    unsigned rate=argc>2?atoi(argv[1]):44100,B=argc>2?atoi(argv[2]):512;
    Calypso dsp("build",rate,B);
    dsp.level.enabled=true;
    for(int extra=0;extra<2;extra++){
        dsp.set({true,2,1,1,extra?1.f:0,extra?.7f:0});
        dsp.heading.yaw=extra?20:0;
        std::vector<float> x(2*B),y(2*B);
        unsigned n=4*rate/B;
        double most=0,sum=0;
        for(unsigned k=0;k<n;k++){
            for(auto &v:x)v=.1f*(rand()/float(RAND_MAX)-.5f);
            if(k==n/2)dsp.surface=0; // both walls sound during the fade
            uint64_t t=mach_absolute_time();
            dsp.render(x.data(),y.data(),.5f);
            double ms=(mach_absolute_time()-t)*dsp.msPerTick;
            sum+=ms;most=std::max(most,ms);
        }
        printf("%u Hz, %u frames, %s: mean %.1f %%, most %.1f %%\n",rate,B,extra?"center, room and turned head":"pair only",100*sum/n*rate/B/1000,100*most*rate/B/1000);
    }
}
