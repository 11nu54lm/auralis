// Independent impulse reference at yaw zero and with head rotation.
// Also exercise the weighted ramps while the source is playing.
#include "EffectiveIR.hpp"
#include <cstdio>
using Vec=std::vector<float>;
static void require(bool ok){if(!ok)throw std::runtime_error("ear profile regression");}
static void run(unsigned rate,unsigned B){
    Calypso dsp("build",rate,B);
    Vec in(2*B),out(2*B);
    auto settle=[&](Mapping m,int yaw){
        dsp.set(m);dsp.heading.yaw=yaw;
        std::fill(in.begin(),in.end(),0.f);
        for(unsigned i=0;i<rate*2;i+=B)dsp.render(in.data(),out.data(),1);
        require(dsp.heading.now==yaw);
    };
    auto response=[&](Mapping m,int yaw,int channel){
        settle(m,yaw);
        Vec result;
        in[channel]=.125f;
        for(unsigned i=0;i<rate*.12;i+=B){
            dsp.render(in.data(),out.data(),1);in[channel]=0;
            result.insert(result.end(),out.begin(),out.end());
        }
        return result;
    };
    double worst=0;
    for(int ear:{1,2})for(int src:{0,1}){
        Mapping m{true,0,ear-1,1,.6f,.7f,ear};
        auto actual=response(m,0,src);
        EffectiveIR ref("build",rate,m);
        for(size_t j=0;j<actual.size();j++)
            worst=std::max(worst,std::abs(double(actual[j])-.125*ref.trim*ref.path[2*src+j%2][j/2]));
        // Flat EQ and no Center. Subtract Measured to isolate the angle-dependent FIR.
        m.phones=0;m.center=0;m.room=0;
        for(int yaw:{-40,11,40}){
            m.ear=0;auto original=response(m,yaw,src);
            m.ear=ear;auto processed=response(m,yaw,src);
            EarDeltas::File file(Calypso::file("build","EarPair",rate),rate);
            Vec delta(4*file.taps);
            file.read(delta.data(),EarDeltas::index(ear,yaw),1);
            double peak=0;
            for(size_t j=0;j<original.size();j++){
                double target=j/2<file.taps?.125*dsp.trim*delta[(src*2+j%2)*file.taps+j/2]:0;
                peak=std::max(peak,std::abs(target));
                worst=std::max(worst,std::abs((processed[j]-original[j])-target));
            }
            require(peak>1e-7);
        }
    }
    require(worst<2e-6);
    // Four paths plus level guard while switching more rapidly than the 80 ms fade.
    dsp.level.enabled=true;
    for(unsigned i=0;i<rate*2;i+=B){
        dsp.set({true,1,0,1,.6f,.5f,int((i*25/rate)%3)});
        dsp.heading.yaw=32*std::sin(6.*i/rate);
        for(unsigned j=0;j<2*B;j++)in[j]=.025f*std::sin(.07*(i+j/2));
        dsp.render(in.data(),out.data(),1);
    }
    require(!dsp.invalid && !dsp.clips);
    dsp.level.enabled=false;
    settle({},0);
    for(unsigned j=0;j<2*B;j++)in[j]=.1f*std::sin(.1*j);
    dsp.render(in.data(),out.data(),1);
    require(in==out);
    printf("Ear profiles %u Hz, block %u, peak residual %.2g PASS\n",rate,B,worst);
}
int main(){run(44100,128);run(48000,512);}
