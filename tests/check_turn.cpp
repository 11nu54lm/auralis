// Head tracking: at every angle the output must equal the front response plus the stored
// change. Sweeping the angle or switching any setting must not click.
// check_turn [block]: one block size only, so that both can run side by side.
#include "EffectiveIR.hpp"
#include <cstdio>
#include <map>
using Vec=std::vector<float>;
constexpr unsigned rate=44100;
static EffectiveIR::Bank change(const std::string &name,int deg){
    static std::map<std::string,std::pair<unsigned,Vec>> cache;
    auto &c=cache[name];
    if(!c.first){
        std::ifstream f(Calypso::file("build","Turn"+name,rate),std::ios::binary);
        uint32_t info[4];
        f.read((char*)info,16);c.first=info[2];
        std::vector<__fp16> half(size_t(Heading::views)*4*info[2]);
        f.read((char*)half.data(),half.size()*2);
        if(!f)throw std::runtime_error(name);
        c.second.assign(half.begin(),half.end());
    }
    EffectiveIR::Bank b;
    for(int p=0;p<4;p++){
        auto from=c.second.begin()+(size_t(deg+Heading::most)*4+p)*c.first;
        b[p]=Vec(from,from+c.first);
    }
    return b;
}
static bool impulses(Calypso &dsp,unsigned B){
    Vec x(2*B),y(2*B);
    for(int k=0;k<12;k++)for(int deg:{0,7,-40}){
        Mapping m{true,k%3,k/6,k/3%2,deg==7?1.3f:0,deg==-40?.7f:0};
        std::string wall=Mapping::suffix(m.surface);
        EffectiveIR ref("build",rate,m);
        auto d=change("Pair"+wall,deg);
        if(m.center>0){
            auto c=change("Center"+wall,deg);
            for(int e=0;e<2;e++){
                Vec v;
                for(int s=0;s<2;s++){EffectiveIR::add(v,c[2*s+e],m.center/2);EffectiveIR::add(v,d[2*s+e],-m.center/2);}
                for(int s=0;s<2;s++)EffectiveIR::add(d[2*s+e],v,1);
            }
        }
        if(m.room>0){auto r=change("Room"+wall,deg);for(int p=0;p<4;p++)EffectiveIR::add(d[p],r[p],m.room);}
        EffectiveIR::filter(d,EffectiveIR::load("build","EQ"+std::to_string(m.tone()),rate)[0]);
        for(int p=0;p<4;p++)EffectiveIR::add(ref.path[p],d[p],1);
        dsp.set(m);dsp.heading.yaw=deg;
        double worst=0;
        for(int s=0;s<2;s++){
            std::fill(x.begin(),x.end(),0);
            for(unsigned j=0;j<rate*2.2;j+=B)dsp.render(x.data(),y.data(),1);
            if(dsp.heading.angle!=deg){printf("angle %d stuck at %d\n",deg,dsp.heading.angle.load());return false;}
            x[s]=1;
            for(unsigned j=0;j<rate/5;j+=B){
                dsp.render(x.data(),y.data(),1);x[s]=0;
                for(unsigned i=0;i<B;i++)for(int e=0;e<2;e++)
                    worst=std::max(worst,fabs(double(ref.path[2*s+e][j+i])*ref.trim-y[2*i+e]));
            }
        }
        if(worst>2e-6){printf("block %u setting %d angle %d error %.3g\n",B,k,deg,worst);return false;}
    }
    printf("block %u: impulses match at 0, 7 and -40 degrees in all 12 settings\n",B);
    return true;
}
// 500 Hz tone. A click would dominate the largest second difference.
static bool smooth(Calypso &dsp,unsigned B){
    Vec x(2*B),y(2*B);
    auto run=[&](auto &&control){
        float a[2]={0,0},b[2]={0,0};
        double bend=0;
        for(unsigned n=0;n<rate*4;n+=B){
            control(n);
            for(unsigned i=0;i<B;i++)x[2*i]=x[2*i+1]=.1*sin(2*M_PI*500*(n+i)/rate);
            dsp.render(x.data(),y.data(),1);
            for(unsigned i=0;i<B;i++)for(int e=0;e<2;e++){
                float v=y[2*i+e];
                if(n>rate*1.5)bend=std::max(bend,fabs(double(v)-2*b[e]+a[e]));
                a[e]=b[e];b[e]=v;
            }
        }
        return bend;
    };
    bool ok=true;
    double rest=0;
    dsp.heading.yaw=0;
    for(int k=0;k<=12;k++){ // the loudest setting at rest is the reference
        Mapping m{k<12,k%3,k/6,k/3%2,1,.7f};
        rest=std::max(rest,run([&](unsigned){dsp.set(m);}));
    }
    auto report=[&](const char *what,double bend){
        printf("block %u: %s, curvature %.2f of rest\n",B,what,bend/rest);
        ok&=bend<2.5*rest;
    };
    report("head sweep",run([&](unsigned n){dsp.set({true,2,1,1,1,.7f});dsp.heading.yaw=35*sin(n*M_PI/rate);}));
    dsp.heading.yaw=0;
    const char *names[]={"on and off","placement","wall surface","headphones","sliders","everything, faster than the fade"};
    for(int what=0;what<6;what++)report(names[what],run([&](unsigned n){
        int k=n/(what==5?rate/25:rate/5);
        Mapping m{true,2,1,1,1,.7f};
        if(what==0 || what==5)m.on=k%2;
        if(what==1 || what==5)m.placement=k%3;
        if(what==2 || what==5)m.surface=k/2%2;
        if(what==3 || what==5)m.phones=k/3%2;
        if(what==4)m.room=k%3,m.center=k%2;
        dsp.set(m);
    }));
    return ok;
}
int main(int argc,char **argv){
    for(unsigned B:{128u,512u}){
        if(argc>1 && unsigned(atoi(argv[1]))!=B)continue;
        Calypso dsp("build",rate,B);
        if(!impulses(dsp,B) || !smooth(dsp,B))return 1;
    }
}
