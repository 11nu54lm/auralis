#include <array>
#include "Music.h"
#include "EffectiveIR.hpp"
#include "Artwork.h"
#include "Scope.hpp"
#include "Head.h"
static Scope scope;
static NSArray<NSString*> *placementNames(){return @[@"Free-standing",@"Near Wall",@"Near Corner"];}
static NSArray<NSString*> *surfaceNames(){return @[@"Hard",@"Soft"];}
static bool connected=false,requested=false,demo=false;
// What the controls show. Starts off, the rest is restored from the last launch.
static Mapping mapping;
static NSString *route=@"Not connected";
static NSString *notice=@"Play something in Music, then connect";
#include "Wordmark.h"
#include "Drawing.h"

#include "Space.h"

constexpr int pulses=96; // beat history, 20 ms per slot, enough for the width of the full screen view
constexpr int statusBars=5; // menu bar glyph
#include "Stage.h"
#include "Waves.h"
// Menu bar glyph, heights in half points. A template image, so macOS picks the color.
static NSImage *statusGlyph(std::array<int,statusBars> h){
    NSImage *im=[NSImage imageWithSize:NSMakeSize(statusBars*3.5-1.5,16) flipped:NO drawingHandler:^BOOL(NSRect box){
        [NSColor.blackColor setFill];
        for(int k=0;k<statusBars;k++)
            [[NSBezierPath bezierPathWithRoundedRect:NSMakeRect(k*3.5,NSMidY(box)-h[k]/4.,2,h[k]/2.) xRadius:1 yRadius:1] fill];
        return YES;
    }];
    [im setTemplate:YES];
    return im;
}
// Cut to a width, so a long title does not push other menu bar items away.
static NSString *fitted(NSString *str,NSFont *font,double limit){
    auto wide=[&](NSString *t){return [t sizeWithAttributes:@{NSFontAttributeName:font}].width>limit;};
    if(!wide(str))return str;
    NSUInteger n=str.length;
    NSString *cut=@"…";
    while(n>0){
        n=[str rangeOfComposedCharacterSequenceAtIndex:n-1].location;
        cut=[[[str substringToIndex:n] stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceCharacterSet] stringByAppendingString:@"…"];
        if(!wide(cut))break;
    }
    return cut;
}
#include "Options.h"
// Hosts the full screen view. Esc and ⌃⌘F leave it.
@interface StageWindow : NSWindow
@end
@implementation StageWindow
-(BOOL)canBecomeKeyWindow{return YES;}
-(BOOL)canBecomeMainWindow{return YES;}
-(void)cancelOperation:(id)sender{if(self.styleMask&NSWindowStyleMaskFullScreen)[self toggleFullScreen:nil];}
-(void)keyDown:(NSEvent*)event{
    if(event.keyCode==53)[self cancelOperation:nil];
    else [super keyDown:event];
}
-(BOOL)performKeyEquivalent:(NSEvent*)event{
    auto mods=event.modifierFlags&NSEventModifierFlagDeviceIndependentFlagsMask;
    if((mods&(NSEventModifierFlagCommand|NSEventModifierFlagControl))==(NSEventModifierFlagCommand|NSEventModifierFlagControl) &&
       [event.charactersIgnoringModifiers.lowercaseString isEqualToString:@"f"]){[self cancelOperation:nil];return YES;}
    return [super performKeyEquivalent:event];
}
@end
@interface Monitor : NSObject <NSApplicationDelegate,NSWindowDelegate> {
    NSPoint pointer;
    double pointed; // when the pointer last moved
    id awake;       // keeps the display on
    double due;     // next frame of the full screen view
    double moved;   // last move, for the settings button
    BOOL waiting;   // the window was open and comes back afterwards
    std::array<int,statusBars> drawn;
    double refreshed;
    NSString *shownTip;
}
@property(nonatomic,strong) NSStatusItem *item;
@property(nonatomic,strong) NSWindow *window;
@property(nonatomic,strong) StageWindow *theater;
@property(nonatomic,strong) Waves *view;
@property(nonatomic,strong) OptionsPanel *options;
@property(nonatomic,strong) NSButton *titles; // English titles, also in the visualizer's settings
@property(nonatomic,strong) NSButton *gear; // over the visualizer while the pointer moves
@property(nonatomic,strong) NSSwitch *power,*panelPower; // same choice, player and panel
@property(nonatomic,strong) NSSegmentedControl *place,*walls,*phones,*ears,*zoom;
@property(nonatomic,strong) NSSlider *roomy,*voice;
@property(nonatomic,strong) NSButton *track;
@property(nonatomic,strong) NSMenuItem *powerItem;
@property(nonatomic) BOOL resume; // switching off paused head tracking
@property(nonatomic,strong) NSButton *connect;
@end
static Monitor *controls;
@implementation Monitor
-(void)show:(id)sender {
    if(self.theater){waiting=YES;[self.theater cancelOperation:nil];return;} // comes back once it has closed
    [NSApp activateIgnoringOtherApps:YES];
    [self.window makeKeyAndOrderFront:nil];
}
-(void)full:(id)sender{
    if(self.theater){[self.theater cancelOperation:nil];return;}
    NSScreen *screen=(self.window.visible?self.window.screen:nil)?:NSScreen.mainScreen;
    Stage *stage=[[Stage alloc] initWithFrame:NSMakeRect(0,0,screen.frame.size.width,screen.frame.size.height)];
    if(!stage){NSBeep();return;}
    self.theater=[[StageWindow alloc] initWithContentRect:screen.frame
        styleMask:NSWindowStyleMaskTitled|NSWindowStyleMaskResizable|NSWindowStyleMaskClosable|NSWindowStyleMaskFullSizeContentView
        backing:NSBackingStoreBuffered defer:NO];
    self.theater.title=@"Auralis";
    self.theater.titleVisibility=NSWindowTitleHidden;
    self.theater.titlebarAppearsTransparent=YES;
    self.theater.releasedWhenClosed=NO;
    self.theater.appearance=self.window.appearance;
    self.theater.collectionBehavior=NSWindowCollectionBehaviorFullScreenPrimary;
    self.theater.delegate=self;
    NSView *both=[[NSView alloc] initWithFrame:stage.frame];
    both.wantsLayer=YES;
    stage.autoresizingMask=NSViewWidthSizable|NSViewHeightSizable;
    self.gear=[NSButton buttonWithImage:[[NSImage imageWithSystemSymbolName:@"gearshape.fill" accessibilityDescription:@"Visualizer Settings"]
        imageWithSymbolConfiguration:[NSImageSymbolConfiguration configurationWithPointSize:18 weight:NSFontWeightMedium]] target:self action:@selector(adjust:)];
    self.gear.bordered=NO;self.gear.contentTintColor=NSColor.whiteColor;self.gear.toolTip=@"Visualizer Settings (⌘,)";
    self.gear.frame=NSMakeRect(stage.frame.size.width-64,24,40,40);
    self.gear.autoresizingMask=NSViewMinXMargin|NSViewMaxYMargin;
    self.gear.wantsLayer=YES;self.gear.layer.backgroundColor=CGColorCreateSRGB(.07,.05,.13,.5);self.gear.layer.cornerRadius=20;
    [both addSubview:stage];[both addSubview:self.gear];
    self.theater.contentView=both;
    [self.theater setFrame:screen.frame display:NO];
    self.view.stage=stage;
    waiting=self.window.visible;
    [NSApp activateIgnoringOtherApps:YES];
    [self.theater makeKeyAndOrderFront:nil];
    [self.theater makeFirstResponder:stage];
    [self.theater toggleFullScreen:nil];
}
-(void)leave{
    if(!self.theater)return;
    self.view.stage=nil;
    self.theater.delegate=nil;
    [self.theater orderOut:nil];
    self.theater=nil;self.gear=nil;
    [self.options close];
    [self keepAwake:NO];
    self.view.needsDisplay=YES;
    if(waiting)[self show:nil];
}
-(void)windowDidEnterFullScreen:(NSNotification*)note{
    [self.window orderOut:nil];
    [NSApp activateIgnoringOtherApps:YES];
    [self.theater makeKeyAndOrderFront:nil]; // so that Esc arrives here
    [self.theater makeFirstResponder:self.view.stage];
}
-(void)adjust:(id)sender{ // settings, over the visualizer if it is open
    if(self.options.visible){[self.options close];return;}
    if(!self.options){
        self.options=[[OptionsPanel alloc] initWithContentRect:NSMakeRect(0,0,optionsW,optionsH)
            styleMask:NSWindowStyleMaskTitled|NSWindowStyleMaskClosable|NSWindowStyleMaskFullSizeContentView
            backing:NSBackingStoreBuffered defer:NO];
        self.options.title=@"Visualizer Settings";
        self.options.titleVisibility=NSWindowTitleHidden;self.options.titlebarAppearsTransparent=YES;
        self.options.releasedWhenClosed=NO;self.options.hidesOnDeactivate=NO;
        self.options.appearance=self.window.appearance;
        self.options.movableByWindowBackground=YES;
        self.options.level=NSFloatingWindowLevel;
        self.options.collectionBehavior=NSWindowCollectionBehaviorFullScreenAuxiliary|NSWindowCollectionBehaviorMoveToActiveSpace;
        OptionsView *v=[[OptionsView alloc] initWithFrame:NSMakeRect(0,0,optionsW,optionsH)];
        v.source=self.view;
        v.english.target=self;v.english.action=@selector(translate:);
        v.english.state=self.titles.state;v.english.toolTip=self.titles.toolTip;
        self.options.contentView=v;
    }
    ((OptionsView*)self.options.contentView).device=self.view.device;
    self.options.contentView.needsDisplay=YES;
    NSRect in=self.theater?self.theater.frame:self.window.visible?self.window.frame:NSScreen.mainScreen.visibleFrame;
    [self.options setFrameOrigin:NSMakePoint(NSMidX(in)-optionsW/2,NSMidY(in)-optionsH/2)];
    [NSApp activateIgnoringOtherApps:YES];
    [self.options makeKeyAndOrderFront:nil];
}
-(void)windowDidExitFullScreen:(NSNotification*)note{[self leave];}
-(void)windowDidFailToEnterFullScreen:(NSWindow*)window{[self leave];}
-(void)windowWillClose:(NSNotification*)note{[self leave];}
-(void)keepAwake:(BOOL)on{
    if(on==(awake!=nil))return;
    if(on)awake=[NSProcessInfo.processInfo beginActivityWithOptions:NSActivityIdleDisplaySleepDisabled|NSActivityUserInitiatedAllowingIdleSystemSleep reason:@"Full screen view"];
    else{[NSProcessInfo.processInfo endActivity:awake];awake=nil;}
}
-(void)attend{ // while the full screen view is open
    if(!self.theater)return;
    double now=NSProcessInfo.processInfo.systemUptime;
    NSPoint p=NSEvent.mouseLocation;
    if(!NSEqualPoints(p,pointer)){pointer=p;pointed=moved=now;}
    else if(pointed>0 && now-pointed>2 && self.theater.keyWindow && NSPointInRect(p,self.theater.frame)){[NSCursor setHiddenUntilMouseMoves:YES];pointed=0;}
    CGFloat seen=now-moved<2.2 || self.options.visible?1:0;
    if(self.gear.alphaValue!=seen)self.gear.alphaValue=seen;
    if(self.gear.hidden!=(seen==0))self.gear.hidden=seen==0;
    if(self.options.visible){
        OptionsView *v=(OptionsView*)self.options.contentView;
        if(![v.device isEqual:self.view.device]){v.device=self.view.device;v.needsDisplay=YES;}
    }
    [self keepAwake:(self.theater.occlusionState&NSWindowOcclusionStateVisible) && [self.view feed:now].playing];
}
-(BOOL)applicationShouldHandleReopen:(NSApplication*)app hasVisibleWindows:(BOOL)visible{
    [self show:nil];return YES;
}
-(void)toggle:(id)sender{
    requested=!requested;
    self.connect.title=requested?@"Disconnect":@"Connect to Music";
}
-(void)track:(NSButton*)button{
    if(button.state==NSControlStateValueOn)[self.view.tracker start];
    else [self.view.tracker stop];
    self.view.needsDisplay=YES;
}
-(void)translate:(NSButton*)button{
    self.view.finder.enabled=button.state==NSControlStateValueOn;
    [NSUserDefaults.standardUserDefaults setBool:self.view.finder.enabled forKey:@"englishTitles"];
    self.titles.state=((OptionsView*)self.options.contentView).english.state=button.state;
    self.view.needsDisplay=YES;
}
// Any of the room's controls. Reads them all, then updates the sound, the drawing and the settings.
-(void)shape:(id)sender{
    mapping.placement=(int)self.place.selectedSegment;
    mapping.surface=(int)self.walls.selectedSegment;
    mapping.phones=self.phones.selectedSegment==0;
    mapping.ear=std::clamp<int>((int)self.ears.selectedSegment,0,2);
    mapping.room=round(self.roomy.doubleValue)/50;
    mapping.center=round(self.voice.doubleValue)/100;
    [self apply];
    if(demo)return;
    auto d=NSUserDefaults.standardUserDefaults;
    [d setInteger:mapping.placement forKey:@"placement"];
    [d setInteger:mapping.surface forKey:@"surface"];
    [d setInteger:mapping.phones forKey:@"phones"];
    [d setInteger:mapping.ear forKey:@"earProfile"];
    [d setDouble:round(self.roomy.doubleValue) forKey:@"room"];
    [d setDouble:round(self.voice.doubleValue) forKey:@"center"];
}
-(void)power:(id)sender{
    mapping.on=sender==self.powerItem?!mapping.on:((NSSwitch*)sender).state==NSControlStateValueOn;
    if(!mapping.on && self.view.tracker.running){ // do not leave the camera on for nothing
        self.track.state=NSControlStateValueOff;[self.view.tracker stop];
        self.resume=YES;
    }else if(mapping.on && self.resume){
        self.resume=NO;
        self.track.state=NSControlStateValueOn;[self.view.tracker start];
    }
    [self apply];
}
-(void)apply{
    self.power.state=self.panelPower.state=self.powerItem.state=mapping.on?NSControlStateValueOn:NSControlStateValueOff;
    for(NSControl *c in @[self.place,self.walls,self.phones,self.ears,self.roomy,self.voice,self.track])c.enabled=mapping.on;
    if(state.room)state.room->set(mapping);
    self.view.needsDisplay=YES;
}
-(void)quit:(id)sender{done=1;requested=false;}
-(void)install{
    [NSApplication sharedApplication];
    NSApp.delegate=self;
    [NSApp setActivationPolicy:NSApplicationActivationPolicyAccessory];
    [NSApp finishLaunching];
    self.item=[NSStatusBar.systemStatusBar statusItemWithLength:NSVariableStatusItemLength];
    self.item.button.font=[NSFont menuBarFontOfSize:0];
    self.item.button.accessibilityLabel=@"Auralis";
    NSMenu *menu=[NSMenu new];
    [menu addItemWithTitle:@"Show Window" action:@selector(show:) keyEquivalent:@""].target=self;
    NSMenuItem *wide=[menu addItemWithTitle:@"Full Screen Visualizer" action:@selector(full:) keyEquivalent:@"f"];
    wide.keyEquivalentModifierMask=NSEventModifierFlagCommand|NSEventModifierFlagControl;wide.target=self;
    NSMenuItem *adjust=[menu addItemWithTitle:@"Visualizer Settings…" action:@selector(adjust:) keyEquivalent:@","];
    adjust.target=self;
    [menu addItem:NSMenuItem.separatorItem];
    self.powerItem=[menu addItemWithTitle:@"Spatial Mapping" action:@selector(power:) keyEquivalent:@""];
    self.powerItem.target=self;
    [menu addItem:NSMenuItem.separatorItem];
    [menu addItemWithTitle:@"Quit Auralis" action:@selector(quit:) keyEquivalent:@""].target=self;
    self.item.menu=menu;
    self.window=[[NSWindow alloc] initWithContentRect:NSMakeRect(0,0,pageW,pageH)
        styleMask:NSWindowStyleMaskFullSizeContentView|NSWindowStyleMaskTitled|NSWindowStyleMaskClosable|NSWindowStyleMaskMiniaturizable
        backing:NSBackingStoreBuffered defer:NO];
    self.window.title=@"Auralis";
    self.window.titleVisibility=NSWindowTitleHidden;
    self.window.titlebarAppearsTransparent=YES;
    self.window.releasedWhenClosed=NO;
    self.window.appearance=[NSAppearance appearanceNamed:NSAppearanceNameDarkAqua];
    self.view=[[Waves alloc] initWithFrame:NSMakeRect(0,0,pageW,pageH)];
    self.window.contentView=self.view;
    auto power=[&](double y){
        NSSwitch *b=[NSSwitch new];
        b.controlSize=NSControlSizeSmall;
        NSSize size=b.fittingSize;
        b.frame=NSMakeRect(R-size.width,y-size.height/2,size.width,size.height);
        b.toolTip=@"Plays the music through speakers in a room. Off is the original sound at the same loudness.";
        [b setAccessibilityLabel:@"Spatial Mapping"];
        b.target=self;b.action=@selector(power:);
        return b;
    };
    self.power=power(752);
    self.panelPower=power(187);
    const double column=158; // left edge of the panel's controls
    NSColor *violet=[NSColor colorWithSRGBRed:.42 green:.36 blue:.62 alpha:1];
    auto choice=[&](NSArray *labels,double y,NSString *name,NSString *tip,NSInteger index){
        NSSegmentedControl *c=[NSSegmentedControl segmentedControlWithLabels:labels trackingMode:NSSegmentSwitchTrackingSelectOne target:self action:@selector(shape:)];
        c.frame=NSMakeRect(column,y-19,R-column,28);
        c.segmentDistribution=NSSegmentDistributionFillEqually;
        c.font=face(13);c.selectedSegmentBezelColor=violet;c.selectedSegment=index;c.toolTip=tip;
        [c setAccessibilityLabel:name];
        return c;
    };
    auto amount=[&](double y,NSString *name,NSString *tip){
        NSSlider *c=[NSSlider sliderWithValue:0 minValue:0 maxValue:100 target:self action:@selector(shape:)];
        c.frame=NSMakeRect(column,y-17,R-column-46,24);
        c.trackFillColor=[NSColor colorWithSRGBRed:.62 green:.56 blue:.82 alpha:1];c.toolTip=tip;
        [c setAccessibilityLabel:name];
        return c;
    };
    self.place=choice(placementNames(),224,@"Speaker Placement",@"Boundaries behind the speakers leave the bass less space to spread, so it gets stronger. Direction and distance stay the same.",mapping.placement);
    self.walls=choice(surfaceNames(),256,@"Wall Surface",@"Soft puts absorber panels on the walls. Reflections lose treble, the direct sound does not.",mapping.surface);
    self.roomy=amount(288,@"Room Reflections",@"Adds wall reflections and reverberation to move the sound out of your head. Start near 50 %.");
    self.voice=amount(320,@"Center Speaker",@"Plays vocals and other centered sounds from a measured speaker straight ahead. Start near 70 %.");
    self.phones=choice(@[@"WH-1000XM6",@"Other"],352,@"Headphones",@"Removes the WH-1000XM6's own coloration. Other plays without correction.",!mapping.phones);
    self.ears=choice(@[@"Measured",@"6 kHz Dip",@"6 kHz Lift"],384,@"Ear Profile",
                     @"Compare the measured response with two direction-dependent direct-sound corrections.",1);
    [self.ears setToolTip:@"Measured KEMAR response." forSegment:0];
    [self.ears setToolTip:@"CIPIC 027. Reduces the response around 6 kHz for a centered speaker straight ahead." forSegment:1];
    [self.ears setToolTip:@"CIPIC 008. Lifts the right-ear response from 5 to 8 kHz for a centered speaker straight ahead." forSegment:2];
    self.connect=[NSButton buttonWithTitle:@"Connect to Music" target:self action:@selector(toggle:)];
    self.connect.frame=NSMakeRect(R-118,38,118,28);
    self.connect.bordered=NO;self.connect.font=face(13);self.connect.contentTintColor=NSColor.whiteColor;
    NSButton *expand=[NSButton buttonWithTitle:@"" target:self action:@selector(full:)];
    expand.image=[[NSImage imageWithSystemSymbolName:@"arrow.up.left.and.arrow.down.right" accessibilityDescription:@"Full Screen Visualizer"]
        imageWithSymbolConfiguration:[NSImageSymbolConfiguration configurationWithPointSize:13 weight:NSFontWeightMedium]];
    expand.frame=NSMakeRect(R-118-38,38,28,28);expand.imagePosition=NSImageOnly;
    expand.bordered=NO;expand.contentTintColor=NSColor.whiteColor;
    expand.toolTip=@"Full Screen Visualizer (⌃⌘F)";[expand setAccessibilityLabel:@"Full Screen Visualizer"];
    expand.keyEquivalent=@"f";expand.keyEquivalentModifierMask=NSEventModifierFlagCommand|NSEventModifierFlagControl;
    [self.view addSubview:expand];
    NSSegmentedControl *zoom=self.zoom=[NSSegmentedControl segmentedControlWithLabels:@[@"Room 3D",@"20 ms",@"100 ms",@"Full"] trackingMode:NSSegmentSwitchTrackingSelectOne target:self.view action:@selector(zoom:)];
    zoom.frame=NSMakeRect(L,526,R-L,30);zoom.selectedSegment=0;
    [zoom setAccessibilityLabel:@"Room view or impulse response range"];
    NSButton *titles=self.titles=[NSButton checkboxWithTitle:@"English titles" target:self action:@selector(translate:)];
    titles.font=face(14);
    titles.frame=NSMakeRect(L,442,ceil(titles.fittingSize.width),26);
    titles.toolTip=@"Shows Japanese songs under their English catalog names. Sends the title and artist to Apple.";
    if(!demo){
        [NSUserDefaults.standardUserDefaults registerDefaults:@{@"englishTitles":@YES}];
        self.view.finder.enabled=[NSUserDefaults.standardUserDefaults boolForKey:@"englishTitles"];
    }
    titles.state=demo || self.view.finder.enabled?NSControlStateValueOn:NSControlStateValueOff;
    self.track=[NSButton checkboxWithTitle:@"Lock Speakers in Place" target:self action:@selector(track:)];
    self.track.font=face(14);
    self.track.frame=NSMakeRect(L,408,ceil(self.track.fittingSize.width),26);
    self.track.toolTip=@"Follows your head with the camera, so the speakers stay where they are when you turn. Video is analyzed on this Mac and never saved.";
    if(!demo){
        style.load();
        auto d=NSUserDefaults.standardUserDefaults;
        [d registerDefaults:@{@"placement":@1,@"surface":@1,@"phones":@1,
                              @"room":@30,@"center":@70,@"earProfile":@1}];
        self.place.selectedSegment=std::clamp<NSInteger>([d integerForKey:@"placement"],0,Mapping::placements-1);
        self.walls.selectedSegment=std::clamp<NSInteger>([d integerForKey:@"surface"],0,Mapping::surfaces-1);
        self.phones.selectedSegment=[d integerForKey:@"phones"]?0:1;
        self.ears.selectedSegment=std::clamp<NSInteger>([d integerForKey:@"earProfile"],0,2);
        self.roomy.doubleValue=[d doubleForKey:@"room"];
        self.voice.doubleValue=[d doubleForKey:@"center"];
    }
    self.view.settings=@[self.panelPower,self.place,self.walls,self.roomy,self.voice,self.phones,self.ears,self.track,zoom,titles];
    for(NSView *v in self.view.settings)[v setFrameOrigin:NSMakePoint(v.frame.origin.x+pageW,v.frame.origin.y)];
    for(NSView *v in [self.view.settings arrayByAddingObjectsFromArray:@[self.power,self.connect]])[self.view addSubview:v];
    zoom.font=face(13);zoom.selectedSegmentBezelColor=violet;
    [self.view layoutPage];
    state.gain=1;
    [self shape:nil];
    CGFloat available=NSScreen.mainScreen.visibleFrame.size.height-40;
    if(available<pageH){
        CGFloat scale=available/pageH;
        [self.window setContentSize:NSMakeSize(pageW*scale,pageH*scale)];
    }
    [self.window center];
    if(!demo)[self show:nil]; // previews stay off screen and never take the keyboard

}
-(void)updateStatus{ // 10 times a second, touching the menu bar only on a change
    double now=NSProcessInfo.processInfo.systemUptime;
    if(now-refreshed<.1)return;
    refreshed=now;
    NSStatusBarButton *b=self.item.button;
    auto h=[self.view bars];
    if(!b.image || h!=drawn){drawn=h;b.image=statusGlyph(h);}
    BOOL off=!connected && !demo;
    if(b.appearsDisabled!=off)b.appearsDisabled=off;
    NSArray<NSString*> *song=[self.view playing];
    NSString *tip=song?(song[1].length?[NSString stringWithFormat:@"%@ - %@",song[0],song[1]]:song[0]):
                  off?@"Auralis: not connected":@"Auralis";
    if([tip isEqual:shownTip])return;
    shownTip=tip;
    b.toolTip=tip;
    b.accessibilityLabel=song?[@"Auralis, " stringByAppendingString:tip]:tip;
    b.title=song?[@" " stringByAppendingString:fitted(song[0],b.font,150)]:@"";
    b.imagePosition=song?NSImageLeading:NSImageOnly;
}
-(void)pump{@autoreleasepool{
    NSDate *until=[NSDate dateWithTimeIntervalSinceNow:1./30];
    BOOL halfway=self.theater!=nil;
    // Fixed deadlines at 60 fps, so the time spent drawing does not add up.
    auto next=[&]{
        double now=NSProcessInfo.processInfo.systemUptime;
        due=std::max(due+1./60,now-1./60);
        return [NSDate dateWithTimeIntervalSinceNow:std::max(.001,due-now)];
    };
    if(halfway)until=next();
    while(!done && until.timeIntervalSinceNow>0){
        NSEvent *event=[NSApp nextEventMatchingMask:NSEventMaskAny untilDate:until inMode:NSDefaultRunLoopMode dequeue:YES];
        if(event){
            if(event.type==NSEventTypeKeyDown && (event.modifierFlags&NSEventModifierFlagCommand) &&
               [event.charactersIgnoringModifiers isEqualToString:@"q"]){done=1;break;}
            if(event.type==NSEventTypeKeyDown && (event.modifierFlags&NSEventModifierFlagCommand) &&
               [event.charactersIgnoringModifiers isEqualToString:@","]){[self adjust:nil];continue;}
            [NSApp sendEvent:event];
        }
        if(halfway && until.timeIntervalSinceNow<=0){ // one extra frame between two ticks
            halfway=NO;[self.view coast];
            until=next();
        }
    }
    [self attend];
    [self.view tick];[self updateStatus];[NSApp updateWindows];
}}
@end
