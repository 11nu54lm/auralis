#pragma once
#import <OSLog/OSLog.h>
// What Music is really playing. AppleScript only knows the library entry, but Music logs
// the stream it selected. The log is read on this Mac and nothing is stored. Undocumented
// text, so every miss falls back to the library information, then to showing nothing.
struct Format {
    NSString *__strong label=nil,*__strong detail=nil;
    BOOL lossless=NO;
};
static NSString *kilohertz(double hz){return [NSString stringWithFormat:@"%.4g kHz",hz/1000];}
static NSString *field(NSString *line,NSString *name){
    NSRange a=[line rangeOfString:[name stringByAppendingString:@": "]];
    if(a.location==NSNotFound)return nil;
    NSString *rest=[line substringFromIndex:NSMaxRange(a)];
    return [[rest componentsSeparatedByString:@";"].firstObject stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet];
}
// "activeFormat: tier: Lossless; groupID: audio-alac-stereo-44100-24; bitDepth: 24-bit; ..."
static Format formatOf(NSString *line){
    Format f;
    NSString *tier=field(line,@"tier"),*codec=field(line,@"codec"),*rate=field(line,@"bitrate");
    if(!tier.length)return f;
    BOOL high=[tier isEqual:@"HighResolutionLossless"];
    if(high || [tier isEqual:@"Lossless"]){
        f.lossless=YES;f.label=high?@"HI-RES LOSSLESS":@"LOSSLESS";
        // sampleRate is truncated there ("44khz"), the group name has the exact value.
        NSArray *parts=[field(line,@"groupID") componentsSeparatedByString:@"-"];
        int hz=parts.count>1?[parts[parts.count-2] intValue]:0,bits=[field(line,@"bitDepth") intValue];
        NSMutableArray *a=[NSMutableArray new];
        if(bits>0)[a addObject:[NSString stringWithFormat:@"%d-bit",bits]];
        if(hz>=8000)[a addObject:kilohertz(hz)];
        f.detail=[a componentsJoinedByString:@" / "];
        return f;
    }
    if([tier isEqual:@"Spatial"] || [codec hasPrefix:@"ec"])f.label=@"DOLBY ATMOS";
    else f.label=[codec isEqual:@"aach"]?@"HE-AAC":codec.length?codec.uppercaseString:@"LOSSY";
    f.detail=rate.length?[rate stringByReplacingOccurrencesOfString:@"kbps" withString:@" kbps"]:@"";
    return f;
}
// Library information, for local files. The kind text is localized.
static Format formatOf(NSString *kind,double hz,int kbps){
    Format f;
    auto has=[&](NSString *s){return [kind rangeOfString:s options:NSCaseInsensitiveSearch].location!=NSNotFound;};
    if(!kind.length || has(@"Apple Music"))return f; // streams: the entry says nothing about the variant
    if(has(@"lossless") || has(@"ロスレス") || has(@"AIFF") || has(@"WAV")){
        f.lossless=YES;f.label=hz>48000?@"HI-RES LOSSLESS":@"LOSSLESS";
        f.detail=hz>0?kilohertz(hz):@"";
    }else if(has(@"AAC") || has(@"MPEG") || has(@"MP3")){
        f.label=has(@"AAC")?@"AAC":@"MP3";
        f.detail=kbps>0?[NSString stringWithFormat:@"%d kbps",kbps]:@"";
    }
    return f;
}
struct Finding {Format format;NSDate *__strong began=nil;};
// Lines in time order: the last format logged since the last track began.
static void take(Finding &r,NSString *line,NSDate *date){
    if([line containsString:@"ITEM BEGIN"]){r.began=date;r.format=Format{};}
    else if([line containsString:@"activeFormat: tier"]){
        Format f=formatOf(line);
        if(f.label)r.format=f;
    }
}
static Finding readLog(NSDate *since){
    Finding r;
    @autoreleasepool {
        OSLogStore *store=[OSLogStore localStoreAndReturnError:nil]; // needs an administrator account
        if(!store)return r;
        auto want=[NSPredicate predicateWithFormat:@"process == 'Music' AND subsystem == 'com.apple.amp.mediaplaybackcore' AND category == 'PlaybackEvents' AND (composedMessage CONTAINS 'activeFormat: tier' OR composedMessage CONTAINS 'ITEM BEGIN')"];
        for(OSLogEntry *e in [store entriesEnumeratorWithOptions:0 position:[store positionWithDate:since] predicate:want error:nil])
            take(r,e.composedMessage,e.date);
    }
    return r;
}
// How the default output is attached. Every Bluetooth codec macOS uses for music is lossy.
static NSString *attachment(UInt32 transport,UInt32 source){
    switch(transport){
        case kAudioDeviceTransportTypeBluetooth: case kAudioDeviceTransportTypeBluetoothLE: return @"Bluetooth";
        case kAudioDeviceTransportTypeUSB: return @"Wired USB";
        case kAudioDeviceTransportTypeHDMI: return @"Wired HDMI";
        case kAudioDeviceTransportTypeDisplayPort: return @"Wired DisplayPort";
        case kAudioDeviceTransportTypeThunderbolt: return @"Wired Thunderbolt";
        case kAudioDeviceTransportTypePCI: case kAudioDeviceTransportTypeFireWire: return @"Wired";
        case kAudioDeviceTransportTypeAirPlay: return @"AirPlay";
        case kAudioDeviceTransportTypeBuiltIn: return source=='hdpn'?@"Wired headphone jack":@"Built-in speaker";
        case kAudioDeviceTransportTypeVirtual: case kAudioDeviceTransportTypeAggregate: return @"Virtual device";
    }
    return @"Other output";
}
struct Output {
    AudioObjectID dev=0;
    UInt32 transport=0,source=0;
    Float64 rate=0;
    NSString *__strong uid=nil,*__strong name=nil;
};
static Output outputNow(){
    auto read=[](AudioObjectID id,UInt32 key,UInt32 scope,auto &value){
        AudioObjectPropertyAddress a{key,scope,kAudioObjectPropertyElementMain};
        UInt32 size=sizeof value;
        return AudioObjectGetPropertyData(id,&a,0,nullptr,&size,&value)==0;
    };
    Output o;
    if(!read(kAudioObjectSystemObject,kAudioHardwarePropertyDefaultOutputDevice,kAudioObjectPropertyScopeGlobal,o.dev) || !o.dev)return Output{};
    read(o.dev,kAudioDevicePropertyTransportType,kAudioObjectPropertyScopeGlobal,o.transport);
    read(o.dev,kAudioDevicePropertyDataSource,kAudioObjectPropertyScopeOutput,o.source);
    read(o.dev,kAudioDevicePropertyNominalSampleRate,kAudioObjectPropertyScopeGlobal,o.rate);
    CFStringRef uid=nullptr;
    if(read(o.dev,kAudioDevicePropertyDeviceUID,kAudioObjectPropertyScopeGlobal,uid) && uid)o.uid=CFBridgingRelease(uid);
    CFStringRef name=nullptr;
    if(read(o.dev,kAudioObjectPropertyName,kAudioObjectPropertyScopeGlobal,name) && name)o.name=CFBridgingRelease(name);
    return o;
}
static NSString *linkText(const Output &o,NSString *codec){
    if(!o.dev)return @"";
    NSString *s=attachment(o.transport,o.source);
    if(codec.length)s=[NSString stringWithFormat:@"%@ %@",s,codec];
    return o.rate>0?[NSString stringWithFormat:@"%@  ·  %@",s,kilohertz(o.rate)]:s;
}
// The Bluetooth address that starts a device UID ("AA-BB-CC-DD-EE-FF:output") or a log text.
static NSString *addressIn(NSString *text){
    if(!text)return nil;
    NSRange r=[text rangeOfString:@"([0-9A-Fa-f]{2}[:-]){5}[0-9A-Fa-f]{2}" options:NSRegularExpressionSearch];
    return r.location==NSNotFound?nil:[[text substringWithRange:r] stringByReplacingOccurrencesOfString:@"-" withString:@":"].uppercaseString;
}
// bluetoothd logs two lines per connection, one after the other:
//   "Configuring A2DP audio device AA:BB:CC:DD:EE:FF MTU=895, RTP_len=879"
//   "A2DP configured at 44.1 KHz. Codec: AAC-LC, VBR max: 256 kbps. ..."
// Lines arrive newest first. The rate must match the device now: in a call it does not.
struct CodecSearch {
    NSString *__strong address=nil;
    double rate=0;
    NSString *__strong configured=nil,*__strong codec=nil;
    BOOL take(NSString *line){ // YES when the search is over
        if([line hasPrefix:@"A2DP configured at "]){configured=line;return NO;}
        if(![line hasPrefix:@"Configuring A2DP audio device "])return NO;
        NSString *text=configured;configured=nil;
        if(!text || ![addressIn(line) isEqual:address])return NO;
        double khz=[text substringFromIndex:19].doubleValue;
        NSRange a=[text rangeOfString:@"Codec: "];
        if(a.location!=NSNotFound && fabs(khz*1000-rate)<100){
            NSString *name=[[text substringFromIndex:NSMaxRange(a)] componentsSeparatedByCharactersInSet:[NSCharacterSet characterSetWithCharactersInString:@",."]].firstObject;
            if(name.length && name.length<=16)codec=[name isEqual:@"AAC-LC"]?@"AAC":name;
        }
        return YES;
    }
};
static NSString *readCodec(NSString *address,double rate){
    CodecSearch c{address,rate};
    @autoreleasepool {
        OSLogStore *store=[OSLogStore localStoreAndReturnError:nil];
        if(!store)return nil;
        auto want=[NSPredicate predicateWithFormat:@"process == 'bluetoothd' AND subsystem == 'com.apple.bluetooth' AND category == 'Server.A2DP' AND (composedMessage BEGINSWITH 'Configuring A2DP audio device ' OR composedMessage BEGINSWITH 'A2DP configured at ')"];
        for(OSLogEntry *e in [store entriesEnumeratorWithOptions:OSLogEnumeratorReverse position:[store positionWithDate:NSDate.date] predicate:want error:nil])
            if(e.date.timeIntervalSinceNow<-86400 || c.take(e.composedMessage))break;
    }
    return c.codec;
}
// The codec is logged only on connection, so the log is read twice after the output changes,
// the second time in case the first was too early, and then not again.
@interface CodecReader : NSObject {
    dispatch_queue_t queue;
    NSArray *key;
    NSString *codec;
}
-(NSString*)codecFor:(const Output&)o;
@end
@implementation CodecReader
-(instancetype)init{
    if((self=[super init]))
        queue=dispatch_queue_create("local.audio.Auralis.codec",dispatch_queue_attr_make_with_qos_class(DISPATCH_QUEUE_SERIAL,QOS_CLASS_BACKGROUND,0));
    return self;
}
// Returns at once with what is known so far.
-(NSString*)codecFor:(const Output&)o{
    NSString *address=o.transport==kAudioDeviceTransportTypeBluetooth?addressIn(o.uid):nil;
    double rate=o.rate;
    @synchronized(self){
        NSArray *now=address?@[@(o.dev),address,@(rate)]:nil;
        if(now==key || [now isEqual:key])return codec;
        key=now;codec=nil;
        if(!now)return nil;
        for(int wait:{2,20})dispatch_after(dispatch_time(DISPATCH_TIME_NOW,wait*NSEC_PER_SEC),queue,^{
            @synchronized(self){if(self->key!=now)return;}
            NSString *found=readCodec(address,rate);
            @synchronized(self){if(self->key==now)self->codec=found;}
        });
        return nil;
    }
}
@end

// Reads the log a few times after a track change, then once a minute, at background priority.
@interface QualityReader : NSObject {
    dispatch_queue_t queue;
    NSArray *key;
    NSDate *changed;
    double started,next;
    int tries;
    BOOL first,busy;
}
@property(nonatomic,readonly) Format format;
-(BOOL)follow:(NSArray*)track kind:(NSString*)kind rate:(double)hz bitrate:(int)kbps playing:(BOOL)playing;
@end
@implementation QualityReader
-(instancetype)init{
    if((self=[super init])){
        queue=dispatch_queue_create("local.audio.Auralis.quality",dispatch_queue_attr_make_with_qos_class(DISPATCH_QUEUE_SERIAL,QOS_CLASS_BACKGROUND,0));
        first=YES;
    }
    return self;
}
// Main thread. YES when the shown format changed.
-(BOOL)follow:(NSArray*)track kind:(NSString*)kind rate:(double)hz bitrate:(int)kbps playing:(BOOL)playing{
    double now=NSProcessInfo.processInfo.systemUptime;
    BOOL fresh=NO;
    if(track!=key && ![track isEqual:key]){
        first=key==nil;
        key=track;changed=NSDate.date;started=now;tries=0;next=now+(first?8:1); // at launch, after the camera and audio have started
        fresh=_format.label!=nil;_format=Format{};
    }
    if(!key || busy || now<next || (!playing && tries>3))return fresh;
    busy=YES;
    BOOL launch=first;
    NSDate *since=[changed dateByAddingTimeInterval:launch?-1200:-12];
    NSArray *asked=key;
    dispatch_async(queue,^{
        Finding r=readLog(since);
        dispatch_async(dispatch_get_main_queue(),^{
            self->busy=NO;
            if(![asked isEqual:self->key])return;
            const double wait[]={2,4,8,60};
            self->next=NSProcessInfo.processInfo.systemUptime+wait[std::min(self->tries,3)];
            ++self->tries;
            // After a track change the log must contain that track's start.
            if(r.format.label && (launch || r.began))self->_format=r.format;
            else if(!self->_format.label && self->tries>2)self->_format=formatOf(kind,hz,kbps);
        });
    });
    return fresh;
}
@end

// --quality: parser checks, then what is playing now. Reads only.
static int qualityCheck(){
    int bad=0;
    auto expect=[&](Format f,NSString *label,NSString *detail){
        BOOL ok=(f.label==label || [f.label isEqual:label]) && (!label || [f.detail isEqual:detail]);
        if(!ok){++bad;printf("FAIL %s %s, wanted %s %s\n",f.label.UTF8String?:"-",f.detail.UTF8String?:"-",label.UTF8String?:"-",detail.UTF8String?:"-");}
    };
    NSString *high=@"x ╲╭ activeFormat: tier: HighResolutionLossless; groupID: audio-alac-stereo-96000-24; bitDepth: 24-bit; sampleRate: 96khz; codec: alac; channels: 2; layout: Stereo";
    NSString *cd=@"activeFormat: tier: Lossless; groupID: audio-alac-stereo-44100-16; bitDepth: 16-bit; sampleRate: 44khz; codec: alac; channels: 2; layout: Stereo";
    expect(formatOf(high),@"HI-RES LOSSLESS",@"24-bit / 96 kHz");
    expect(formatOf(cd),@"LOSSLESS",@"16-bit / 44.1 kHz");
    expect(formatOf(@"activeFormat: tier: HighQualityStereo; bitrate: 256kbps; groupID: audio-stereo-256; codec: aac; channels: 2; layout: Stereo"),@"AAC",@"256 kbps");
    expect(formatOf(@"activeFormat: tier: LowBandwidthStereo; bitrate: 64kbps; groupID: audio-HE-stereo-64; codec: aach; channels: 2"),@"HE-AAC",@"64 kbps");
    expect(formatOf(@"activeFormat: tier: Spatial; bitrate: 768kbps; groupID: audio-atmos-2768; codec: ec+3; channels: 16; layout: 9.1.6"),@"DOLBY ATMOS",@"768 kbps");
    expect(formatOf(@"activeFormat: something new"),nil,nil);
    expect(formatOf(@"Appleロスレス・オーディオファイル",96000,0),@"HI-RES LOSSLESS",@"96 kHz");
    expect(formatOf(@"MPEGオーディオファイル",44100,320),@"MP3",@"320 kbps");
    expect(formatOf(@"Apple Music AACオーディオファイル",44100,256),nil,nil);
    Finding r;
    take(r,high,NSDate.date);take(r,@"ITEM BEGIN 1 2",NSDate.date);
    expect(r.format,nil,nil); // the previous track's format must not leak
    take(r,cd,NSDate.date);expect(r.format,@"LOSSLESS",@"16-bit / 44.1 kHz");
    bad+=![attachment('blue',0) isEqual:@"Bluetooth"]+![attachment('usb ',0) isEqual:@"Wired USB"]+
         ![attachment('bltn','hdpn') isEqual:@"Wired headphone jack"]+![attachment('bltn','ispk') isEqual:@"Built-in speaker"];
    // Newest first, as the log is read. Made-up addresses.
    NSString *aac=@"A2DP configured at 44.1 KHz. Codec: AAC-LC, VBR max: 256 kbps. 1 frames * (12+744) bytes = 756 per RTP (max=879) every 23.22 ms";
    NSString *sbc=@"A2DP configured at 48.0 KHz. Codec: SBC, 5 frames";
    NSString *one=@"Configuring A2DP audio device 02:00:00:00:00:A1 MTU=895, RTP_len=879",*two=@"Configuring A2DP audio device 02:00:00:00:00:B2 MTU=895, RTP_len=879";
    auto codec=[&](NSString *uid,double rate,NSArray *lines,NSString *wanted){
        CodecSearch c{addressIn(uid),rate};
        for(NSString *line in lines)if(c.take(line))break;
        if(c.codec!=wanted && ![c.codec isEqual:wanted]){++bad;printf("FAIL codec %s, wanted %s\n",c.codec.UTF8String?:"-",wanted.UTF8String?:"-");}
    };
    codec(@"02-00-00-00-00-A1:output",44100,@[aac,one],@"AAC");
    codec(@"02-00-00-00-00-a1:output",44100,@[sbc,two,aac,one],@"AAC"); // another device connected later
    codec(@"02-00-00-00-00-B2:output",48000,@[sbc,two,aac,one],@"SBC");
    codec(@"02-00-00-00-00-A1:output",16000,@[aac,one],nil); // in a call
    codec(@"02-00-00-00-00-A1:output",44100,@[sbc,one,aac,one],nil); // only the last connection counts
    codec(@"02-00-00-00-00-A1:output",44100,@[one,aac,two],nil);
    codec(@"02-00-00-00-00-A1:output",44100,@[],nil);
    Output link;link.dev=1;link.transport='blue';link.rate=44100;
    bad+=![linkText(link,@"AAC") isEqual:@"Bluetooth AAC  ·  44.1 kHz"]+![linkText(link,nil) isEqual:@"Bluetooth  ·  44.1 kHz"];
    Output o=outputNow();
    NSString *address=o.transport==kAudioDeviceTransportTypeBluetooth?addressIn(o.uid):nil;
    NSString *output=linkText(o,address?readCodec(address,o.rate):nil);
    double t=NSProcessInfo.processInfo.systemUptime;
    Finding now=readLog([NSDate dateWithTimeIntervalSinceNow:-1200]);
    printf("log: %s %s, track began %s, read in %.2f s\noutput: %s, %s\nquality parser %s\n",now.format.label.UTF8String?:"nothing",now.format.detail.UTF8String?:"",
        now.began?[NSDateFormatter localizedStringFromDate:now.began dateStyle:NSDateFormatterNoStyle timeStyle:NSDateFormatterMediumStyle].UTF8String:"unknown",
        NSProcessInfo.processInfo.systemUptime-t,output.UTF8String,o.name.UTF8String?:"no name",bad?"FAIL":"PASS");
    return bad!=0;
}
