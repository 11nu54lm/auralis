// Run the actual realtime mixer against deterministic low-level test data.
#include "Calypso.hpp"
#include <cstdio>
int main(){
    Calypso dsp("build",44100,512);
    float x[1024],y[1024];
    // on, placement, surface, headphones, room, center. check_profiles.py has the same list.
    const Mapping list[]={{true,2,1,1,0,0},{true,1,1,1,0,0},{true,1,0,1,0,0},{true,1,0,0,0,0},{true,0,1,0,0,0},{true,2,0,1,0,0},{false,2,0,1,0,0}};
    for(auto &m:list){
        dsp.set(m);
        for(int b=0;b<120;b++){
            if(fread(x,sizeof(float),1024,stdin)!=1024)return 2;
            dsp.render(x,y,.5f);
            if(fwrite(y,sizeof(float),1024,stdout)!=1024)return 2;
        }
    }
    return dsp.clips.load() || dsp.invalid.load();
}
