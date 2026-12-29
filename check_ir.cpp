// The displayed impulse response must equal what the engine plays, for every combination.
#include "EffectiveIR.hpp"
#include <cstdio>
int main(){
    const int rate=44100,B=512;
    Calypso dsp("build",rate,B);
    std::vector<float> x(2*B),y(2*B);
    auto test=[&](const Mapping &m,float gain){
        dsp.set(m);
        EffectiveIR ir("build",rate,m);
        float err=0;
        for(int s=0;s<2;s++){
            for(int j=0;j<rate*2.2;j+=B)dsp.render(x.data(),y.data(),gain);
            x[s]=1;
            for(int j=0;j<rate*1.1;j+=B){
                dsp.render(x.data(),y.data(),gain);x[s]=0;
                for(int i=0;i<B;i++)for(int e=0;e<2;e++){
                    auto &p=ir.path[2*s+e];
                    float ref=(j+i<int(p.size())?p[j+i]:0)*gain*ir.trim;
                    err=std::max(err,fabsf(ref-y[2*i+e]));
                }
            }
        }
        printf("on %d placement %d surface %d phones %d room %.1f center %.1f gain %.2f maxAbsError %.3g\n",
            m.on,m.placement,m.surface,m.phones,m.room,m.center,gain,err);
        if(!(err<2e-6))exit(1);
    };
    test({},1);
    for(int surface=0;surface<2;surface++)for(int phones=0;phones<2;phones++)for(int placement=0;placement<3;placement++)
        for(int extra=0;extra<2;extra++)
            test({true,placement,surface,phones,extra?1.3f:0,extra?.7f:0},extra?.5f:1);
}
