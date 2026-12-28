#pragma once
// English catalog names for Japanese songs. Searches Apple's public catalog for the title and
// artist, then reads the same songs from the US storefront. Nothing else is sent, and nothing at
// all when the option is off. Results are kept in the preferences so each song is asked once.
static BOOL japanese(NSString *s){
    return s && [s rangeOfString:@"[\\p{Hiragana}\\p{Katakana}\\p{Han}]" options:NSRegularExpressionSearch].location!=NSNotFound;
}
static NSString *plain(NSString *s){ // full and half width, case and spaces do not matter
    s=s.precomposedStringWithCompatibilityMapping.lowercaseString;
    return [[s componentsSeparatedByCharactersInSet:NSCharacterSet.whitespaceCharacterSet] componentsJoinedByString:@""];
}
static NSString *textOf(NSDictionary *d,NSString *key){
    id v=[d isKindOfClass:NSDictionary.class]?d[key]:nil;
    return [v isKindOfClass:NSString.class]?v:nil;
}
static double numberOf(NSDictionary *d,NSString *key){
    id v=[d isKindOfClass:NSDictionary.class]?d[key]:nil;
    return [v isKindOfClass:NSNumber.class]?[v doubleValue]:0;
}
// Songs that are the one playing: same title, artist and length. The same album comes first.
static NSArray<NSDictionary*> *matches(NSArray *found,NSString *title,NSString *artist,NSString *album,double seconds){
    NSMutableArray *best=[NSMutableArray new],*rest=[NSMutableArray new];
    for(NSDictionary *d in found){
        if(![plain(textOf(d,@"trackName")?:@"") isEqual:plain(title)] || ![plain(textOf(d,@"artistName")?:@"") isEqual:plain(artist)])continue;
        double length=numberOf(d,@"trackTimeMillis")/1000;
        if(seconds>0 && length>0 && fabs(length-seconds)>4)continue;
        [([plain(textOf(d,@"collectionName")?:@"") isEqual:plain(album)]?best:rest) addObject:d];
    }
    [best addObjectsFromArray:rest];
    return best.count>10?[best subarrayWithRange:NSMakeRange(0,10)]:best;
}
// @[title, artist, album]. A field without an English name keeps the original.
static NSArray<NSString*> *english(NSArray<NSDictionary*> *local,NSArray *us,NSString *title,NSString *artist,NSString *album){
    NSString *t=nil,*a=nil,*b=nil;
    auto use=[](NSString *s){return s.length && !japanese(s)?s:nil;};
    for(NSDictionary *d in local)for(NSDictionary *e in us){
        if(numberOf(e,@"artistId")==numberOf(d,@"artistId"))a=a?:use(textOf(e,@"artistName"));
        if(!numberOf(e,@"trackId") || numberOf(e,@"trackId")!=numberOf(d,@"trackId"))continue;
        t=t?:use(textOf(e,@"trackName"));
        if([plain(textOf(d,@"collectionName")?:@"") isEqual:plain(album)])b=b?:use(textOf(e,@"collectionName"));
    }
    return @[t?:title,a?:artist,b?:album];
}
@interface NameFinder : NSObject {
    NSURLSession *web;
    NSArray *key;
    double due;
    BOOL asked;
}
@property(nonatomic) BOOL enabled;
@property(nonatomic,readonly) NSArray<NSString*> *names; // nil: show the original
@property(nonatomic,copy) void (^changed)(void);
-(void)follow:(NSString*)title artist:(NSString*)artist album:(NSString*)album length:(double)seconds;
-(void)find:(NSString*)title artist:(NSString*)artist album:(NSString*)album length:(double)seconds then:(void(^)(NSArray<NSString*>*,BOOL))done;
@end
@implementation NameFinder
-(instancetype)init{
    if((self=[super init])){
        auto c=NSURLSessionConfiguration.ephemeralSessionConfiguration;
        c.timeoutIntervalForRequest=10;c.HTTPShouldSetCookies=NO;
        web=[NSURLSession sessionWithConfiguration:c];
    }
    return self;
}
-(void)get:(NSString*)path query:(NSDictionary<NSString*,NSString*>*)query then:(void(^)(NSArray*))done{
    auto u=[NSURLComponents componentsWithString:[@"https://itunes.apple.com/" stringByAppendingString:path]];
    NSMutableArray *items=[NSMutableArray new];
    for(NSString *k in query)[items addObject:[NSURLQueryItem queryItemWithName:k value:query[k]]];
    u.queryItems=items;
    // "+" is legal in a query but the server reads it as a space.
    u.percentEncodedQuery=[u.percentEncodedQuery stringByReplacingOccurrencesOfString:@"+" withString:@"%2B"];
    [[web dataTaskWithURL:u.URL completionHandler:^(NSData *data,NSURLResponse *reply,NSError*){
        id d=data && [reply isKindOfClass:NSHTTPURLResponse.class] && ((NSHTTPURLResponse*)reply).statusCode==200?
            [NSJSONSerialization JSONObjectWithData:data options:0 error:nil]:nil;
        id r=[d isKindOfClass:NSDictionary.class]?d[@"results"]:nil;
        dispatch_async(dispatch_get_main_queue(),^{done([r isKindOfClass:NSArray.class]?r:nil);});
    }] resume];
}
// done(names, answered). answered is NO when the network failed.
-(void)find:(NSString*)title artist:(NSString*)artist album:(NSString*)album length:(double)seconds then:(void(^)(NSArray<NSString*>*,BOOL))done{
    [self get:@"search" query:@{@"term":[NSString stringWithFormat:@"%@ %@",title,artist],@"country":@"jp",@"lang":@"ja_jp",@"media":@"music",@"entity":@"song",@"limit":@"25"}
         then:^(NSArray *found){
        if(!found){done(nil,NO);return;}
        auto local=matches(found,title,artist,album,seconds);
        if(!local.count){done(nil,YES);return;}
        NSMutableOrderedSet *ids=[NSMutableOrderedSet new];
        for(NSDictionary *d in local)
            for(NSString *k in @[@"trackId",@"artistId"])
                if(numberOf(d,k)>0)[ids addObject:[NSString stringWithFormat:@"%.0f",numberOf(d,k)]];
        [self get:@"lookup" query:@{@"id":[ids.array componentsJoinedByString:@","],@"country":@"us",@"lang":@"en_us"} then:^(NSArray *us){
            if(!us){done(nil,NO);return;}
            NSArray *n=english(local,us,title,artist,album);
            done([n isEqual:@[title,artist,album]]?nil:n,YES);
        }];
    }];
}
// Main thread, called often. Waits 2 s, so skipping through songs asks nothing.
-(void)follow:(NSString*)title artist:(NSString*)artist album:(NSString*)album length:(double)seconds{
    NSArray *track=_enabled && title.length?@[title,artist?:@"",album?:@""]:nil;
    double now=NSProcessInfo.processInfo.systemUptime;
    if(track!=key && ![track isEqual:key]){
        key=track;_names=nil;asked=NO;due=now+2;
        if(!track)return;
        if(!japanese([track componentsJoinedByString:@" "])){asked=YES;return;}
        NSDictionary *kept=[NSUserDefaults.standardUserDefaults dictionaryForKey:@"englishNames"][[track componentsJoinedByString:@"\n"]];
        NSArray *n=[kept isKindOfClass:NSDictionary.class]?kept[@"names"]:nil;
        double age=NSDate.date.timeIntervalSince1970-numberOf(kept,@"date");
        if(n.count==3){_names=n;asked=YES;}
        else if(kept && age<30*86400)asked=YES; // not in the catalog, look again after a month
    }
    if(!key || asked || now<due)return;
    asked=YES;
    [self find:track[0] artist:track[1] album:track[2] length:seconds then:^(NSArray<NSString*> *n,BOOL answered){
        if(answered && self.enabled){
            auto store=NSUserDefaults.standardUserDefaults;
            NSMutableDictionary *all=[[store dictionaryForKey:@"englishNames"] mutableCopy]?:[NSMutableDictionary new];
            if(all.count>=2000)[all removeAllObjects];
            all[[track componentsJoinedByString:@"\n"]]=@{@"names":n?:@[],@"date":@(NSDate.date.timeIntervalSince1970)};
            [store setObject:all forKey:@"englishNames"];
        }
        if(![track isEqual:self->key])return;
        if(!answered){self->asked=NO;self->due=NSProcessInfo.processInfo.systemUptime+60;return;}
        self->_names=n;
        if(self.changed)self.changed();
    }];
}
@end

// --names: matching checks without a network. --names title artist [album seconds]: one real lookup.
static int namesCheck(int argc,char **argv){
    if(argc>3){
        __block BOOL done=NO;
        [[NameFinder new] find:@(argv[2]) artist:@(argv[3]) album:argc>4?@(argv[4]):@"" length:argc>5?atof(argv[5]):0 then:^(NSArray *n,BOOL ok){
            printf("%s / %s -> %s\n",argv[2],argv[3],n?[n componentsJoinedByString:@" / "].UTF8String:ok?"no English name":"network failed");done=YES;
        }];
        while(!done)[NSRunLoop.mainRunLoop runUntilDate:[NSDate dateWithTimeIntervalSinceNow:.05]];
        return 0;
    }
    int bad=0;
    auto song=[](int track,int artist,NSString *t,NSString *a,NSString *b,int ms){
        return @{@"trackId":@(track),@"artistId":@(artist),@"trackName":t,@"artistName":a,@"collectionName":b,@"trackTimeMillis":@(ms)};
    };
    NSArray *jp=@[song(1,9,@"歌",@"人",@"別盤",200000),song(2,9,@"歌",@"人",@"盤",200500),song(3,9,@"歌 (Live)",@"人",@"盤",200000),
                  song(4,8,@"歌",@"他人",@"盤",200000),song(5,9,@"歌",@"人",@"盤",300000)];
    auto m=matches(jp,@"歌",@"人",@"盤",201);
    bad+=!(m.count==2 && [m[0][@"trackId"] intValue]==2); // no live, cover or other length; own album first
    auto same=[&](NSArray *us,NSArray *want){if(![english(m,us,@"歌",@"人",@"盤") isEqual:want]){++bad;puts("FAIL names");}};
    same(@[song(1,9,@"Song",@"Person",@"Other",0),song(2,9,@"Song",@"Person",@"Record",0)],@[@"Song",@"Person",@"Record"]);
    same(@[song(1,9,@"Song",@"Person",@"Other",0)],@[@"Song",@"Person",@"盤"]);     // only another release: keep the album
    same(@[@{@"artistId":@9,@"artistName":@"Person"}],@[@"歌",@"Person",@"盤"]);     // artist only
    same(@[song(2,9,@"歌",@"人",@"盤",0)],@[@"歌",@"人",@"盤"]);
    same(@[@"junk",@{@"trackId":@"2"}],@[@"歌",@"人",@"盤"]);
    bad+=!japanese(@"ギブス")+!japanese(@"群青")+japanese(@"First Love")+japanese(@"Beyoncé");
    printf("names %s\n",bad?"FAIL":"PASS");
    return bad!=0;
}
