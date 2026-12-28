#include "Calypso.hpp"
#include "EffectiveIR.hpp"
#include <cstdio>
int main(){
    const int rate=44100,B=512;
    Calypso dsp("build/8030A-44100.fir","build/XM6-44100.fir","build/Warm-44100.fir",
                "build/Space-44100.fir","build/Depth-44100.fir","build/Focus-44100.fir",rate,B);
    float x[B*2]{},y[B*2];
    // Profile E is also checked at both ends and off-grid points of the head size range.
    for(float shift:{0.f,-Focus::limit,17.3f,Focus::limit})for(int m=shift?6:0;m<7;m++){
        dsp.focus.shift=shift;
        EffectiveIR ir("build",rate,m,shift);
        float err=0;
        for(float gain:{.25f,.5f,1.f})for(int s=0;s<2;s++){
            dsp.selection=m;
            for(int j=0;j<12;j++)dsp.render(x,y,gain);
            x[s]=1;
            for(int j=0;j<rate*1.1;j+=B){
                dsp.render(x,y,gain); x[s]=0;
                for(int i=0;i<B;i++)for(int e=0;e<2;e++){
                    auto &p=ir.path[2*s+e];
                    float ref=(j+i<int(p.size())?p[j+i]:0)*gain*ir.trim;
                    err=std::max(err,fabsf(ref-y[2*i+e]));
                }
            }
        }
        printf("mode %d shift %.1f us length %zu maxAbsError %.8g\n",m,shift,ir.path[0].size(),err);
        if(!(err<1e-6))return 1;
    }
}
