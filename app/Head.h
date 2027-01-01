#pragma once
#import <AVFoundation/AVFoundation.h>
#import <Vision/Vision.h>
// Head yaw from the camera. Frames are analyzed in memory and dropped; nothing is stored or sent.
// Read once per audio block, so tracking does not wait for the display timer.
static std::atomic<float> headYaw{0}; // degrees, positive when the listener turns left

struct FacePose {bool found=false;double yaw=0,nose=0;};
// nose: horizontal nose offset from the eyes' midpoint, in eye distances. In an unmirrored
// image it moves right when the person turns to their own left.
static FacePose poseOf(VNImageRequestHandler *handler){
    FacePose pose;
    auto faces=[VNDetectFaceRectanglesRequest new];
    faces.revision=VNDetectFaceRectanglesRequestRevision3; // continuous yaw
    if(![handler performRequests:@[faces] error:nil])return pose;
    VNFaceObservation *best=nil;
    for(VNFaceObservation *f in faces.results)
        if(!best || f.boundingBox.size.width>best.boundingBox.size.width)best=f;
    if(!best.yaw)return pose;
    auto marks=[VNDetectFaceLandmarksRequest new];
    marks.inputFaceObservations=@[best];
    if(![handler performRequests:@[marks] error:nil])return pose;
    VNFaceLandmarks2D *m=marks.results.firstObject.landmarks;
    if(!m.nose.pointCount || !m.leftEye.pointCount || !m.rightEye.pointCount)return pose;
    auto middle=[](VNFaceLandmarkRegion2D *r){
        double x=0;
        for(NSUInteger i=0;i<r.pointCount;i++)x+=r.normalizedPoints[i].x;
        return x/r.pointCount;
    };
    double a=middle(m.leftEye),b=middle(m.rightEye);
    if(fabs(a-b)<.05)return pose;
    pose.nose=(middle(m.nose)-(a+b)/2)/fabs(a-b);
    pose.yaw=best.yaw.doubleValue*180/M_PI;
    pose.found=true;
    return pose;
}

// Turns raw poses into a stable angle relative to the listener's usual direction.
struct HeadFilter {
    double center=0,value=0,speed=0,last=0,seen=0,sum=0;
    double my=0,mn=0,cov=0; // sign calibration
    int samples=0;
    bool primed=false;
    void recenter(){samples=0;sum=0;primed=false;}
    bool centered()const{return samples>=20;}
    // Returns the angle to use now.
    double update(FacePose pose,double now){
        double dt=std::clamp(now-last,.005,.2);
        last=now;
        if(!pose.found){
            if(now-seen>.6){value*=exp(-dt/.5);speed=0;} // drift to the front, do not freeze
            return value;
        }
        if(now-seen>5)primed=false;
        seen=now;
        // Vision's sign depends on the image orientation. The nose offset does not.
        if(!my && !mn){my=pose.yaw;mn=pose.nose;}
        double k=1-exp(-dt/6);
        my+=(pose.yaw-my)*k;mn+=(pose.nose-mn)*k;
        cov=std::clamp(cov+(pose.yaw-my)*(pose.nose-mn)*dt,-3.,3.);
        double raw=pose.yaw;
        if(samples<20){
            sum+=raw;
            if(++samples==20)center=sum/20;
            return value=0;
        }
        if(fabs(raw-center)<15)center+=(raw-center)*(1-exp(-dt/45)); // follow slow posture changes
        if(fabs(cov)<.02)return value=0; // direction not known until the first small turn
        double x=(cov>0?1:-1)*(raw-center);
        if(!primed){value=x;speed=0;primed=true;return value;}
        // One Euro filter: steady at rest, quick when turning.
        auto pass=[&](double hz){double r=2*M_PI*hz*dt;return r/(r+1);};
        speed+=((x-value)/dt-speed)*pass(1.0);
        value+=(x-value)*pass(.7+.12*fabs(speed));
        return value;
    }
};

@interface HeadTracker : NSObject <AVCaptureVideoDataOutputSampleBufferDelegate> {
    AVCaptureSession *session;
    dispatch_queue_t queue;
    HeadFilter filter;
}
@property(atomic,copy) NSString *status;
@property(atomic) BOOL running,ready;
-(void)start;
-(void)stop;
-(void)recenter;
@end
@implementation HeadTracker
-(instancetype)init{
    if((self=[super init])){queue=dispatch_queue_create("local.audio.Auralis.head",DISPATCH_QUEUE_SERIAL);self.status=@"Off";}
    return self;
}
-(void)start{
    self.running=YES;self.ready=NO;self.status=@"Waiting for camera access";
    [AVCaptureDevice requestAccessForMediaType:AVMediaTypeVideo completionHandler:^(BOOL ok){
        dispatch_async(self->queue,^{
            if(!self.running || self->session)return;
            if(!ok){self.status=@"Camera access is off";return;}
            [self open];
        });
    }];
}
-(void)open{
    AVCaptureDevice *camera=AVCaptureDevice.systemPreferredCamera?:[AVCaptureDevice defaultDeviceWithMediaType:AVMediaTypeVideo];
    auto input=camera?[AVCaptureDeviceInput deviceInputWithDevice:camera error:nil]:nil;
    auto s=[AVCaptureSession new];
    if(!input || ![s canAddInput:input]){self.status=@"No camera available";return;}
    [s beginConfiguration];
    [s addInput:input];
    if([s canSetSessionPreset:AVCaptureSessionPreset640x480])s.sessionPreset=AVCaptureSessionPreset640x480;
    auto output=[AVCaptureVideoDataOutput new];
    output.alwaysDiscardsLateVideoFrames=YES;
    [output setSampleBufferDelegate:self queue:queue];
    if([s canAddOutput:output])[s addOutput:output];
    AVCaptureConnection *link=[output connectionWithMediaType:AVMediaTypeVideo];
    if(link.supportsVideoMirroring){link.automaticallyAdjustsVideoMirroring=NO;link.videoMirrored=NO;}
    [s commitConfiguration];
    filter=HeadFilter{};
    session=s;self.status=@"Looking for your face";
    [s startRunning];
}
-(void)stop{
    self.running=NO;self.ready=NO;self.status=@"Off";
    dispatch_async(queue,^{
        if(self.running)return;
        [self->session stopRunning];self->session=nil;
        headYaw=0;
    });
}
-(void)recenter{dispatch_async(queue,^{self->filter.recenter();});}
-(void)captureOutput:(AVCaptureOutput*)output didOutputSampleBuffer:(CMSampleBufferRef)buffer fromConnection:(AVCaptureConnection*)link{
    @autoreleasepool {
        CVPixelBufferRef image=CMSampleBufferGetImageBuffer(buffer);
        if(!self.running || !image)return;
        FacePose pose=poseOf([[VNImageRequestHandler alloc] initWithCVPixelBuffer:image options:@{}]);
        double now=NSProcessInfo.processInfo.systemUptime;
        double angle=filter.update(pose,now);
        if(!self.running)return;
        headYaw=angle;
        self.ready=pose.found && filter.centered();
        self.status=!pose.found && now-filter.seen>.6?@"Looking for your face":
            !filter.centered()?@"Look straight ahead":fabs(filter.cov)<.02?@"Turn your head a little":
            [NSString stringWithFormat:@"%.0f° %@",fabs(angle),angle>=.5?@"left":angle<=-.5?@"right":@""];
    }
}
@end

// Offline checks, no camera: --head [image ...]
static int headCheck(int argc,char **argv){
    for(int i=2;i<argc;i++){
        auto url=[NSURL fileURLWithPath:@(argv[i])];
        auto p=poseOf([[VNImageRequestHandler alloc] initWithURL:url options:@{}]);
        auto q=poseOf([[VNImageRequestHandler alloc] initWithURL:url orientation:kCGImagePropertyOrientationUpMirrored options:@{}]);
        printf("%s found=%d yaw=%.1f nose=%.3f | mirrored found=%d yaw=%.1f nose=%.3f\n",argv[i],p.found,p.yaw,p.nose,q.found,q.yaw,q.nose);
    }
    // Synthetic listener: camera 12 degrees off axis, noisy, with either yaw sign.
    bool good=true;
    for(int sign:{1,-1}){
        HeadFilter f;
        double jitter=0,error=0,previous=0;
        srand(1);
        for(int n=0;n<30*14;n++){
            double t=n/30.,turn=t<4?0:t<9?25*sin((t-4)*2*M_PI/5):0;
            auto noise=[]{return rand()/double(RAND_MAX)*2-1;};
            FacePose p;p.found=true;
            p.yaw=sign*(turn+12)+1.5*noise();p.nose=.5*sin((turn+12)*M_PI/180)+.02*noise();
            double v=f.update(p,100+t);
            if(t>5.5 && t<9)error=std::max(error,fabs(v-turn));
            if(t>11)jitter=std::max(jitter,fabs(v-previous));
            previous=v;
        }
        printf("yaw sign %+d: max tracking error %.1f deg, rest jitter %.2f deg/frame, end %.1f\n",sign,error,jitter,previous);
        good&=error<9 && jitter<.6 && fabs(previous)<3;
        for(int n=0;n<90;n++)previous=f.update({},114+n/30.);
        good&=fabs(previous)<.5;
    }
    puts(good?"head filter PASS":"head filter FAIL");
    return !good;
}
