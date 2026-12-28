// Inspect Music's HAL routing without creating a tap or reading audio.
#import <CoreAudio/CoreAudio.h>
#import <Foundation/Foundation.h>
#include <vector>
template<class T> std::vector<T> values(AudioObjectID obj, UInt32 key) {
    AudioObjectPropertyAddress a{key,kAudioObjectPropertyScopeGlobal,0};
    UInt32 bytes=0;
    if(AudioObjectGetPropertyDataSize(obj,&a,0,nullptr,&bytes) || !bytes) return {};
    std::vector<T> v(bytes/sizeof(T));
    if(AudioObjectGetPropertyData(obj,&a,0,nullptr,&bytes,v.data())) return {};
    v.resize(bytes/sizeof(T));
    return v;
}
int main(){
    @autoreleasepool {
        auto route=values<UInt32>(1,kAudioHardwarePropertyDefaultOutputDevice);
        if(route.empty()) return 1;
        for(auto obj:values<UInt32>(1,kAudioHardwarePropertyProcessObjectList)){
            auto ids=values<CFStringRef>(obj,kAudioProcessPropertyBundleID);
            if(ids.empty()) continue;
            NSString *bundle=CFBridgingRelease(ids.front());
            if(![bundle isEqualToString:@"com.apple.Music"]) continue;
            for(auto active:values<UInt32>(obj,kAudioProcessPropertyIsRunningOutput))
                printf("Music outputActive=%u\n",active);
            for(auto dev:values<UInt32>(obj,kAudioProcessPropertyDevices))
                printf("Music usesDefault=%d\n",dev==route.front());
        }
    }
}
