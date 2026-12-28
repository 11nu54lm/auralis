// Head tracking: at every angle each profile must equal its front response plus the
// stored change, and sweeping the angle must not click.
#include "Calypso.hpp"
#include "EffectiveIR.hpp"
#include <cstdio>
#include <string>
using Vec=std::vector<float>;
static unsigned taps;
static Vec load(const char *name,unsigned &taps=::taps){
    std::ifstream f(std::string("build/Turn")+name+"-44100.fir",std::ios::binary);
    uint32_t info[4];
    f.read((char*)info,16);taps=info[2];
    std::vector<__fp16> half(size_t(81)*4*taps);
    f.read((char*)half.data(),half.size()*2);
    if(!f)throw std::runtime_error(name);
    return Vec(half.begin(),half.end());
}
int main(){
    const unsigned rate=44100;
    for(unsigned B:{128u,512u}){
        Calypso dsp("build/8030A-44100.fir","build/XM6-44100.fir","build/Warm-44100.fir","build/Space-44100.fir",
                    "build/Depth-44100.fir","build/Focus-44100.fir",rate,B);
        dsp.track("build/Turn8030A-44100.fir","build/TurnSpace-44100.fir","build/TurnDepth-44100.fir","build/TurnFocus-44100.fir",rate);
        dsp.furnish("build/Room-44100.fir","build/TurnRoom-44100.fir",rate,B);
        dsp.centre("build/Center-44100.fir","build/TurnCenter-44100.fir","build/Ear-44100.fir",rate,B);
        Vec x(2*B),y(2*B);
        for(int mode=0;mode<7;mode++){
            Vec data=load(mode==4?"Space":mode==5?"Depth":mode==6?"Focus":"8030A");
            EffectiveIR front("build",rate,mode);
            Vec eq(1,1.f); // A and B: correction applied after the turned room signal
            if(mode==2 || mode==3){
                std::ifstream f(mode==2?"build/XM6-44100.fir":"build/Warm-44100.fir",std::ios::binary);
                uint32_t info[4];
                f.read((char*)info,16);eq.resize(info[2]);
                f.read((char*)eq.data(),eq.size()*4);
            }
            unsigned lead=mode==6?Focus::lead:0;
            double worst=0;
            for(int deg:{0,7,-40})for(int s=0;s<2;s++){
                float room=deg==7?1.3f:0; // also with the added room, from idle and back
                dsp.ambience=room;
                float middle=deg==-40?.7f:0; // and with the front speaker, profile E only
                dsp.middle=middle;
                const int voicing=Ear::index(13,70);
                dsp.ear.choice=middle?voicing:Ear::neutral;
                dsp.heading.yaw=deg;dsp.selection=mode;
                for(unsigned j=0;j<rate*1.2;j+=B)dsp.render(x.data(),y.data(),1);
                if(dsp.heading.angle!=deg){printf("angle %d stuck at %d\n",deg,dsp.heading.angle.load());return 1;}
                Vec ref[2];
                for(int e=0;e<2;e++){
                    ref[e]=front.path[2*s+e];ref[e].resize(rate/5);
                    const float *d=data.data()+(size_t(deg+40)*4+2*s+e)*taps;
                    if(mode)for(unsigned i=0;i<taps;i++)for(unsigned k=0;k<eq.size() && i+k+lead<ref[e].size();k++)
                        ref[e][i+k+lead]+=d[i]*eq[k];
                }
                if(room && mode){
                    static unsigned length;
                    static const Vec change=load("Room",length);
                    EffectiveIR full("build",rate,mode);
                    full.furnish("build",room);
                    const float *d=change.data()+(size_t(deg+40)*4+2*s)*length;
                    for(int e=0;e<2;e++)for(size_t i=0;i<ref[e].size();i++){
                        auto &p=full.path[2*s+e],&q=front.path[2*s+e];
                        ref[e][i]+=(i<p.size()?p[i]:0)-(i<q.size()?q[i]:0)+(i<length?room*d[e*length+i]:0);
                    }
                }
                if(middle && mode==6){
                    static unsigned length;
                    static const Vec change=load("Center",length);
                    EffectiveIR full("build",rate,6,0,middle,voicing);
                    const float *c=change.data()+size_t(deg+40)*4*length,*p=data.data()+size_t(deg+40)*4*taps;
                    for(int e=0;e<2;e++){
                        Vec turned(length);
                        for(unsigned i=0;i<length;i++)turned[i]=c[e*length+i]+c[(2+e)*length+i];
                        turned=dsp.ear.applied(turned,voicing);
                        for(size_t i=0;i<ref[e].size();i++){
                        auto &a=full.path[2*s+e],&b=front.path[2*s+e];
                        double v=(i<a.size()?a[i]:0)-(i<b.size()?b[i]:0);
                        if(i<turned.size())v+=middle/2*turned[i];
                        if(i>=lead && i-lead<taps)v-=middle/2*(p[e*taps+i-lead]+p[(2+e)*taps+i-lead]);
                        ref[e][i]+=v;
                        }
                    }
                }
                x[s]=1;
                for(unsigned j=0;j<rate/5-B;j+=B){
                    dsp.render(x.data(),y.data(),1);x[s]=0;
                    for(unsigned i=0;i<B;i++)for(int e=0;e<2;e++)
                        worst=std::max(worst,fabs(double(ref[e][j+i])*front.trim-y[2*i+e]));
                }
            }
            // 500 Hz tone while the head swings +-35 degrees at up to 110 degrees/s. Compare the
            // largest second difference with the same tone at rest; a click would dominate it.
            double bend[2]={0,0};
            dsp.ambience=1;dsp.middle=.7f;
            for(int moving=0;moving<2;moving++){
                float a[2]={0,0},b[2]={0,0};
                for(unsigned n=0;n<rate*4;n+=B){
                    dsp.heading.yaw=moving?35*sin(n*M_PI/rate):0;
                    if(moving)dsp.ear.choice=n/(B*8)*29%(Ear::fits*Ear::cues); // sliders move too
                    for(unsigned i=0;i<B;i++)x[2*i]=x[2*i+1]=.1*sin(2*M_PI*500*(n+i)/rate);
                    dsp.render(x.data(),y.data(),1);
                    for(unsigned i=0;i<B;i++)for(int e=0;e<2;e++){
                        float v=y[2*i+e];
                        if(n>rate*1.5)bend[moving]=std::max(bend[moving],fabs(double(v)-2*b[e]+a[e]));
                        a[e]=b[e];b[e]=v;
                    }
                }
                std::fill(x.begin(),x.end(),0);
                dsp.ear.choice=Ear::neutral;
            }
            printf("block %u mode %d max impulse error %.3g, sweep/rest curvature %.2f\n",B,mode,worst,bend[1]/bend[0]);
            if(worst>1e-6 || bend[1]>2.5*bend[0])return 1;
        }
    }
}
