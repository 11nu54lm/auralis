// Run the actual realtime mixer against deterministic low-level test data.
#include "Calypso.hpp"
#include <cstdio>
int main(){
    Calypso dsp("build/8030A-44100.fir","build/XM6-44100.fir",
                "build/Warm-44100.fir","build/Space-44100.fir","build/Depth-44100.fir","build/Focus-44100.fir",44100,512);
    float x[1024],y[1024];
    for(int mode:{2,3,4,3,5,6,3,0}){
        dsp.selection=mode;
        for(int b=0;b<120;b++){
            if(fread(x,sizeof(float),1024,stdin)!=1024) return 2;
            dsp.render(x,y,.5f);
            if(fwrite(y,sizeof(float),1024,stdout)!=1024) return 2;
        }
    }
    return dsp.clips.load() || dsp.invalid.load();
}
