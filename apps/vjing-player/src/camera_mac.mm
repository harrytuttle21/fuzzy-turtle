// Fuzzy VJing Player — les webcams sur Mac (AVFoundation). Compile avec ARC. Licence : GPLv3.
#include "camera.h"

#import <AVFoundation/AVFoundation.h>
#include <cstring>

static QByteArray planeOf (CVPixelBufferRef b, size_t n, size_t bytes, size_t lines)          // sans la bourrure de fin de ligne
{
    QByteArray out ((qsizetype) (bytes * lines), Qt::Uninitialized);
    const auto* from = static_cast<const char*> (CVPixelBufferGetBaseAddressOfPlane (b, n));
    const size_t step = CVPixelBufferGetBytesPerRowOfPlane (b, n);
    for (size_t y = 0; y < lines; ++y) std::memcpy (out.data() + y * bytes, from + y * step, bytes);
    return out;
}

@interface FuzzyCameraReader : NSObject <AVCaptureVideoDataOutputSampleBufferDelegate>
{
@public
    camera::Sink sink;
}
@end
@implementation FuzzyCameraReader
- (void) captureOutput: (AVCaptureOutput*) output didOutputSampleBuffer: (CMSampleBufferRef) sample fromConnection: (AVCaptureConnection*) connection
{
    (void) output;
    (void) connection;
    CVPixelBufferRef b = CMSampleBufferGetImageBuffer (sample);
    if (b == nullptr || CVPixelBufferGetPlaneCount (b) != 2 || CVPixelBufferLockBaseAddress (b, kCVPixelBufferLock_ReadOnly) != kCVReturnSuccess) return;
    auto f = std::make_shared<video::Frame>();
    const size_t w = CVPixelBufferGetWidth (b) & ~size_t (1), h = CVPixelBufferGetHeight (b) & ~size_t (1);
    f->kind = video::Frame::Nv12;
    f->width = (int) w;
    f->height = (int) h;
    f->fullRange = CVPixelBufferGetPixelFormatType (b) == kCVPixelFormatType_420YpCbCr8BiPlanarFullRange;
    if (CFTypeRef matrix = CVBufferCopyAttachment (b, kCVImageBufferYCbCrMatrixKey, nullptr); matrix != nullptr)
    {
        f->bt601 = CFEqual (matrix, kCVImageBufferYCbCrMatrix_ITU_R_601_4);
        CFRelease (matrix);
    }
    f->plane[0] = planeOf (b, 0, w, h);
    f->plane[1] = planeOf (b, 1, w, h / 2);
    CVPixelBufferUnlockBaseAddress (b, kCVPixelBufferLock_ReadOnly);
    if (w > 0 && h > 0) sink (f);
}
@end

namespace camera
{
static NSArray<AVCaptureDevice*>* found()
{
    NSMutableArray<AVCaptureDeviceType>* types = [NSMutableArray arrayWithObject: AVCaptureDeviceTypeBuiltInWideAngleCamera];
    if (@available (macOS 14.0, *))
    {
        [types addObject: AVCaptureDeviceTypeExternal];
        [types addObject: AVCaptureDeviceTypeContinuityCamera];               // l'iPhone
    }
    else
    {
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
        [types addObject: AVCaptureDeviceTypeExternalUnknown];
#pragma clang diagnostic pop
    }
    return [AVCaptureDeviceDiscoverySession discoverySessionWithDeviceTypes: types mediaType: AVMediaTypeVideo position: AVCaptureDevicePositionUnspecified].devices;
}
static QList<Device> devices()
{
    @autoreleasepool
    {
        QList<Device> l;
        for (AVCaptureDevice* d in found()) l << Device { QString::fromNSString (d.uniqueID), QString::fromNSString (d.localizedName) };
        return l;
    }
}
static Access access()
{
    switch ([AVCaptureDevice authorizationStatusForMediaType: AVMediaTypeVideo])
    {
        case AVAuthorizationStatusAuthorized: return Access::Granted;
        case AVAuthorizationStatusNotDetermined: return Access::NotAsked;
        default: return Access::Denied;
    }
}
static void ask (std::function<void (bool)> answer)
{
    [AVCaptureDevice requestAccessForMediaType: AVMediaTypeVideo completionHandler: ^(BOOL yes) { answer (yes); }];
}
struct MacSource : Source
{
    AVCaptureSession* session = nil;
    AVCaptureVideoDataOutput* output = nil;
    FuzzyCameraReader* reader = nil;
    dispatch_queue_t queue = nil;
    ~MacSource() override
    {
        @autoreleasepool
        {
            [output setSampleBufferDelegate: nil queue: nil];
            if (queue != nil) dispatch_sync (queue, ^{});     // une image en cours finit d'abord
            [session stopRunning];
        }
    }
};
static std::unique_ptr<Source> open (const QString& id, QSize largest, Sink sink, QString& error)
{
    @autoreleasepool
    {
        AVCaptureDevice* device = [AVCaptureDevice deviceWithUniqueID: id.toNSString()];
        if (device == nil) { error = "it is not connected"; return {}; }
        NSError* why = nil;
        AVCaptureDeviceInput* input = [AVCaptureDeviceInput deviceInputWithDevice: device error: &why];
        if (input == nil) { error = why != nil ? QString::fromNSString (why.localizedDescription) : QString ("it cannot be opened"); return {}; }
        auto s = std::make_unique<MacSource>();
        s->session = [[AVCaptureSession alloc] init];
        s->output = [[AVCaptureVideoDataOutput alloc] init];
        s->reader = [[FuzzyCameraReader alloc] init];
        s->reader->sink = std::move (sink);
        s->queue = dispatch_queue_create ("org.fuzzyturtle.vjing.camera", dispatch_queue_attr_make_with_qos_class (DISPATCH_QUEUE_SERIAL, QOS_CLASS_USER_INITIATED, 0));
        s->output.videoSettings = @{ (__bridge NSString*) kCVPixelBufferPixelFormatTypeKey : @(kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange) };
        s->output.alwaysDiscardsLateVideoFrames = YES;       // jamais de retard qui s'accumule
        [s->output setSampleBufferDelegate: s->reader queue: s->queue];
        [s->session beginConfiguration];
        const bool fits = [s->session canAddInput: input] && [s->session canAddOutput: s->output];
        if (fits)
        {
            [s->session addInput: input];
            [s->session addOutput: s->output];
            NSArray<AVCaptureSessionPreset>* sizes = largest.height() >= 1080 ? @[ AVCaptureSessionPreset1920x1080, AVCaptureSessionPreset1280x720, AVCaptureSessionPreset640x480, AVCaptureSessionPresetHigh ]
                                                                              : @[ AVCaptureSessionPreset1280x720, AVCaptureSessionPreset640x480, AVCaptureSessionPresetHigh ];
            for (AVCaptureSessionPreset p in sizes) if ([s->session canSetSessionPreset: p]) { s->session.sessionPreset = p; break; }
        }
        [s->session commitConfiguration];
        if (! fits) { error = "it cannot be opened"; return {}; }
        [s->session startRunning];
        if (! s->session.running) { error = "it does not start"; return {}; }
        return s;
    }
}
System native() { return { devices, access, ask, open }; }
}
