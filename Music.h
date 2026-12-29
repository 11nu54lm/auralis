#pragma once
#include "Quality.h"
#include "Names.h"
// Public Music.sdef event codes. Only the serial music queue waits for Apple events.
using AE=NSAppleEventDescriptor;
static AE *objectSpec(OSType kind,OSType form,AE *key,AE *parent=nil){
    AE *rec=[AE recordDescriptor];
    [rec setDescriptor:[AE descriptorWithTypeCode:kind] forKeyword:'want'];
    [rec setDescriptor:[AE descriptorWithEnumCode:form] forKeyword:'form'];
    [rec setDescriptor:key forKeyword:'seld'];
    [rec setDescriptor:parent?:[AE nullDescriptor] forKeyword:'from'];
    return [rec coerceToDescriptorType:'obj '];
}
static AE *propertySpec(OSType code,AE *parent=nil){
    return objectSpec('prop','prop',[AE descriptorWithTypeCode:code],parent);
}
struct MusicEvents {
    AE *__strong destination;
    int error=0;
    AE *send(OSType group,OSType command,AE *object=nil,AE *value=nil){
        AE *event=[AE appleEventWithEventClass:group eventID:command targetDescriptor:destination
                                   returnID:kAutoGenerateReturnID transactionID:kAnyTransactionID];
        if(object)[event setParamDescriptor:object forKeyword:'----'];
        if(value)[event setParamDescriptor:value forKeyword:'data'];
        NSError *e=nil;
        AE *reply=[event sendEventWithOptions:NSAppleEventSendDefaultOptions timeout:2 error:&e];
        error=e?(int)e.code:[reply paramDescriptorForKeyword:'errn'].int32Value;
        return error?nil:[reply paramDescriptorForKeyword:'----'];
    }
    AE *get(OSType code,AE *parent=nil){return send('core','getd',propertySpec(code,parent));}
};
@interface Song : NSObject
@property(copy) NSString *title,*artist,*album,*reason,*kind,*output,*device; // output: how it is attached; device: its name
@property double rate;
@property int bitrate;
@property(strong) NSData *art;
@property double seconds,length,when;
@property BOOL playing,available;
@end
@implementation Song
@end

@interface MusicBridge : NSObject {
    dispatch_queue_t queue;
    NSArray *lastKey;
    NSData *cover;
    NSString *kind;
    CodecReader *codec;
    Song *shown;
    double retry,hz,missed;
    int kbps;
}
@property(atomic,strong) Song *snapshot;
@property(atomic) BOOL pending;
-(void)request:(OSType)command position:(double)position;
@end
@implementation MusicBridge
-(instancetype)init{
    if((self=[super init])){queue=dispatch_queue_create("local.audio.Auralis.music",DISPATCH_QUEUE_SERIAL);codec=[CodecReader new];}
    return self;
}
// Between two songs Music briefly has no current track. Keep the last song for up to 4 s, so
// the window goes straight to the next one. After that the song is really gone.
-(Song*)missing:(Song*)s at:(double)now{
    if(!missed)missed=now;
    if(shown && now-missed<4){
        Song *k=[Song new];
        k.title=shown.title;k.artist=shown.artist;k.album=shown.album;k.kind=shown.kind;
        k.rate=shown.rate;k.bitrate=shown.bitrate;k.art=shown.art;
        k.seconds=shown.seconds;k.length=shown.length;k.when=shown.when;
        k.playing=shown.playing;k.available=shown.available;k.output=s.output;k.device=s.device;
        return k;
    }
    shown=nil;lastKey=nil;cover=nil;
    return s;
}
-(Song*)found:(Song*)s{shown=s;missed=0;return s;}
-(Song*)read:(OSType)command position:(double)position{
    Song *s=[Song new];
    Output o=outputNow();
    s.output=linkText(o,[codec codecFor:o]);s.device=o.name;
    auto music=[NSRunningApplication runningApplicationsWithBundleIdentifier:@"com.apple.Music"].firstObject;
    if(!music){s.reason=@"Open Music to begin";shown=nil;missed=0;lastKey=nil;cover=nil;return s;}
    MusicEvents m{[AE descriptorWithProcessIdentifier:music.processIdentifier]};
    if(command=='setd')m.send('core','setd',propertySpec('pPos'),[AE descriptorWithDouble:position]);
    else if(command)m.send('hook',command);
    AE *play=m.get('pPlS');
    if(!play){
        if(m.error==-1743){shown=nil;s.reason=@"Allow control of Music in System Settings";return s;}
        s.reason=@"Connecting to Music…";
        return [self missing:s at:NSProcessInfo.processInfo.systemUptime];
    }
    s.available=YES;s.playing=play.enumCodeValue=='kPSP';
    AE *track=propertySpec('pTrk');
    s.title=m.get('pnam',track).stringValue;
    if(!s.title.length){
        s.reason=@"Choose a song to play";
        return [self missing:s at:NSProcessInfo.processInfo.systemUptime];
    }
    s.artist=m.get('pArt',track).stringValue?:@"";
    s.album=m.get('pAlb',track).stringValue?:@"";
    s.length=m.get('pDur',track).doubleValue;
    s.seconds=m.get('pPos').doubleValue;
    s.when=NSProcessInfo.processInfo.systemUptime;
    NSArray *key=@[s.title,s.artist,s.album,@(s.length)];
    if(![key isEqual:lastKey]){
        kind=m.get('pKnd',track).stringValue;
        hz=m.get('pSRt',track).doubleValue;kbps=m.get('pBRt',track).int32Value;
    }
    s.kind=kind;s.rate=hz;s.bitrate=kbps;
    if(![key isEqual:lastKey] || (!cover && s.when>=retry)){
        lastKey=key;
        AE *art=objectSpec('cArt','indx',[AE descriptorWithInt32:1],track);
        NSData *raw=m.get('pRaw',art).data;
        cover=raw.length>32?raw:nil;
        retry=s.when+6;
    }
    s.art=cover;
    return [self found:s];
}
-(void)request:(OSType)command position:(double)position{
    if(!command && self.pending)return;
    self.pending=YES;
    dispatch_async(queue,^{@autoreleasepool {
        self.snapshot=[self read:command position:position];
        self.pending=NO;
    }});
}
@end
