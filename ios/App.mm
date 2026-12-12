// SPDX-License-Identifier: GPL-3.0-only
#import <AVFoundation/AVFoundation.h>
#import <QuartzCore/CAMetalLayer.h>
#import <UIKit/UIKit.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>

#include "FileInspection.h"
#include "InputView.h"
#include "ios/audio.h"
#include "ios/host_memory.h"
#include "ios/triangle.h"
#include "guest_memory.h"
#include "platform.h"
#include "probe.h"

#include <array>
#include <bit>
#include <cmath>
#include <exception>
#include <sys/utsname.h>

int pes_ios_dispatcher_probe(const char* directory);

namespace
{
    constexpr int DefaultFPS = 30;

    NSString* PortVersion()
    {
        return [NSBundle.mainBundle objectForInfoDictionaryKey:@"PESPortVersion"];
    }

    NSString* DeviceModel()
    {
        utsname info{};
        return uname(&info) == 0 ? @(info.machine) : @"Desconocido";
    }

    NSString* MemorySummary()
    {
        auto totalMiB = NSProcessInfo.processInfo.physicalMemory / (1024 * 1024);
        const auto memory = ios_host::ReadMemoryMetrics();
        if (!memory.footprintBytes)
            return [NSString stringWithFormat:@"RAM física: %llu MiB", (unsigned long long)totalMiB];
        return [NSString stringWithFormat:@"RAM física: %llu MiB · huella de la app: %llu MiB",
                (unsigned long long)totalMiB, (unsigned long long)(memory.footprintBytes / (1024 * 1024))];
    }

    UILabel* Label(NSString* text, UIFontTextStyle style = UIFontTextStyleBody)
    {
        UILabel* label = [UILabel new];
        label.text = text;
        label.font = [UIFont preferredFontForTextStyle:style];
        label.adjustsFontForContentSizeCategory = YES;
        label.numberOfLines = 0;
        return label;
    }

    UIButton* Button(NSString* title, id target, SEL action)
    {
        UIButton* button = [UIButton buttonWithType:UIButtonTypeSystem];
        UIButtonConfiguration* config = [UIButtonConfiguration tintedButtonConfiguration];
        config.title = title;
        config.contentInsets = NSDirectionalEdgeInsetsMake(10, 14, 10, 14);
        button.configuration = config;
        [button addTarget:target action:action forControlEvents:UIControlEventTouchUpInside];
        return button;
    }
}

@interface TriangleView : UIView
@property(nonatomic, readonly) NSUInteger touchCount;
@end

@implementation TriangleView {
    NSMutableSet<UITouch*>* _touches;
}
+ (Class)layerClass { return CAMetalLayer.class; }
- (instancetype)initWithFrame:(CGRect)frame
{
    if ((self = [super initWithFrame:frame]))
    {
        self.multipleTouchEnabled = YES;
        _touches = [NSMutableSet set];
        self.backgroundColor = UIColor.blackColor;
    }
    return self;
}
- (NSUInteger)touchCount { return _touches.count; }
- (void)touchesBegan:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event { [_touches unionSet:touches]; }
- (void)touchesEnded:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event { [_touches minusSet:touches]; }
- (void)touchesCancelled:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event { [_touches minusSet:touches]; }
@end

@interface DiagnosticController : UIViewController <UIDocumentPickerDelegate>
- (void)setRenderingActive:(BOOL)active;
@end

@implementation DiagnosticController {
    TriangleView* _surface;
    InputView* _pad;
    UILabel* _graphics;
    UILabel* _input;
    UILabel* _storage;
    UILabel* _files;
    UILabel* _hardware;
    NSURL* _logURL;
    NSMutableString* _log;
    NSString* _expectedHash;
    std::unique_ptr<ios_host::Triangle> _renderer;
    CADisplayLink* _clock;
    NSUInteger _audioProbe;
    UIButton* _choose;
    UIButton* _forget;
    int _targetFPS;
    NSUInteger _frames;
    CFTimeInterval _sampleStart;
    CFTimeInterval _lastFrameReport;
    dispatch_queue_t _guestDiagnostics;
    BOOL _ppcFixtureRunning;
    BOOL _xenosFragment;
    BOOL _pendingXenosPresent;
    BOOL _firstFrame;
    BOOL _failed;
}

- (void)viewDidLoad
{
    [super viewDidLoad];
    platform::Initialise();
    self.title = @"PES2018-iOS";
    self.view.backgroundColor = UIColor.systemBackgroundColor;
    _targetFPS = DefaultFPS;
    _guestDiagnostics = dispatch_queue_create("ios.guest-diagnostics", DISPATCH_QUEUE_SERIAL);

    NSURL* cache = [NSFileManager.defaultManager URLsForDirectory:NSCachesDirectory inDomains:NSUserDomainMask].firstObject;
    _logURL = [cache URLByAppendingPathComponent:@"pes2018-ios-diagnostico.txt"];
    _log = [NSMutableString string];
    _hardware = Label([NSString stringWithFormat:@"%@ · iOS %@\n%@", DeviceModel(),
                       UIDevice.currentDevice.systemVersion, MemorySummary()]);
    [self log:[NSString stringWithFormat:@"%@ · %@ · hilos Darwin: %@ · páginas: %zu B", PortVersion(),
               _hardware.text, platform::IsMainThread() ? @"principal" : @"secundario", ios_host::AddressSpace::PageSize()]];

    UIScrollView* scroll = [UIScrollView new];
    scroll.delaysContentTouches = NO;
    scroll.translatesAutoresizingMaskIntoConstraints = NO;
    [self.view addSubview:scroll];
    UILayoutGuide* safe = self.view.safeAreaLayoutGuide;
    [NSLayoutConstraint activateConstraints:@[
        [scroll.topAnchor constraintEqualToAnchor:safe.topAnchor],
        [scroll.bottomAnchor constraintEqualToAnchor:safe.bottomAnchor],
        [scroll.leadingAnchor constraintEqualToAnchor:safe.leadingAnchor],
        [scroll.trailingAnchor constraintEqualToAnchor:safe.trailingAnchor],
    ]];

    UIStackView* panel = [UIStackView new];
    panel.translatesAutoresizingMaskIntoConstraints = NO;
    panel.axis = UILayoutConstraintAxisVertical;
    panel.spacing = 12;
    [scroll addSubview:panel];
    [NSLayoutConstraint activateConstraints:@[
        [panel.topAnchor constraintEqualToAnchor:scroll.contentLayoutGuide.topAnchor constant:16],
        [panel.bottomAnchor constraintEqualToAnchor:scroll.contentLayoutGuide.bottomAnchor constant:-24],
        [panel.leadingAnchor constraintEqualToAnchor:scroll.contentLayoutGuide.leadingAnchor constant:20],
        [panel.trailingAnchor constraintEqualToAnchor:scroll.contentLayoutGuide.trailingAnchor constant:-20],
        [panel.widthAnchor constraintEqualToAnchor:scroll.frameLayoutGuide.widthAnchor constant:-40],
    ]];

    [panel addArrangedSubview:Label(@"Inicio", UIFontTextStyleLargeTitle)];
    [panel addArrangedSubview:Label([NSString stringWithFormat:@"%@ · El juego todavía no está disponible en esta compilación.", PortVersion()])];
    [panel addArrangedSubview:Label(@"Gráficos", UIFontTextStyleTitle2)];
    _surface = [[TriangleView alloc] initWithFrame:CGRectZero];
    _surface.layer.cornerRadius = 12;
    _surface.clipsToBounds = YES;
    [_surface.heightAnchor constraintEqualToConstant:170].active = YES;
    [panel addArrangedSubview:_surface];
    _graphics = Label(@"Preparando MoltenVK…");
    [panel addArrangedSubview:_graphics];
    [panel addArrangedSubview:Button(@"Cambiar fragmento GLSL / Xenos", self, @selector(toggleXenosFragment))];
    UISegmentedControl* cap = [[UISegmentedControl alloc] initWithItems:@[@"30 FPS", @"60 FPS"]];
    cap.accessibilityLabel = @"Límite de FPS del diagnóstico";
    cap.selectedSegmentIndex = 0;
    [cap addTarget:self action:@selector(changeFPS:) forControlEvents:UIControlEventValueChanged];
    [panel addArrangedSubview:cap];
    [panel addArrangedSubview:Label(@"Controles y audio", UIFontTextStyleTitle2)];
    _pad = [[InputView alloc] initWithFrame:CGRectZero];
    __weak DiagnosticController* weakSelf = self;
    _pad.changed = ^{ [weakSelf publishControls]; };
    [panel addArrangedSubview:_pad];
    _input = Label(@"Prueba el joystick y los botones o conecta un mando.");
    [panel addArrangedSubview:_input];
    [panel addArrangedSubview:Button(@"Probar salida PCM", self, @selector(testAudio))];
    [panel addArrangedSubview:Label(@"Archivos del juego", UIFontTextStyleTitle2)];
    _choose = Button(@"Examinar carpeta de Archivos", self, @selector(chooseFolder));
    [panel addArrangedSubview:_choose];
    _forget = Button(@"Olvidar carpeta guardada", self, @selector(forgetFolder));
    _forget.enabled = HasSavedGameFolder();
    [panel addArrangedSubview:_forget];
    _files = Label(@"Comprobación local de la cabecera XEX2 y los archivos CPK.");
    [panel addArrangedSubview:_files];
    [panel addArrangedSubview:Label(@"Diagnóstico", UIFontTextStyleTitle2)];
    [panel addArrangedSubview:_hardware];
    _storage = Label(@"Memoria virtual y escritura en el directorio temporal.");
    [panel addArrangedSubview:_storage];
    [panel addArrangedSubview:Button(@"Probar memoria y almacenamiento", self, @selector(testMemory))];
    [panel addArrangedSubview:Button(@"Probar dispatcher Xbox 360", self, @selector(testDispatcher))];
    [panel addArrangedSubview:Button(@"Ejecutar prueba recompilada PowerPC", self, @selector(testRecompiledPpc))];
    [panel addArrangedSubview:Button(@"Exportar registro", self, @selector(exportLog:))];

    [NSNotificationCenter.defaultCenter addObserver:self selector:@selector(thermalChanged)
        name:NSProcessInfoThermalStateDidChangeNotification object:nil];
    [NSNotificationCenter.defaultCenter addObserver:self selector:@selector(audioInterrupted:)
        name:AVAudioSessionInterruptionNotification object:nil];
    [NSNotificationCenter.defaultCenter addObserver:self selector:@selector(memoryWarning)
        name:UIApplicationDidReceiveMemoryWarningNotification object:nil];
    if (_forget.enabled) [self inspectFolder:nil expectedHash:nil];
}

- (void)dealloc
{
    [_clock invalidate];
    [NSNotificationCenter.defaultCenter removeObserver:self];
}

- (void)log:(NSString*)entry
{
    [_log appendFormat:@"%@ %@\n", NSDate.date, entry];
    if (_log.length > 32768) [_log deleteCharactersInRange:NSMakeRange(0, _log.length - 32768)];
    [_log writeToURL:_logURL atomically:YES encoding:NSUTF8StringEncoding error:nullptr];
}

- (void)setRenderingActive:(BOOL)active
{
    if (const auto failure = ios_host::audio::SetSceneActive(active)) [self log:@(failure)];
    if (active)
    {
        if (!_clock)
        {
            _clock = [CADisplayLink displayLinkWithTarget:self selector:@selector(frame:)];
            [self updateFrameLimit];
            [_clock addToRunLoop:NSRunLoop.mainRunLoop forMode:NSRunLoopCommonModes];
            _sampleStart = 0;
            _lastFrameReport = 0;
            _frames = 0;
            [self log:@"Escena activa"];
        }
        return;
    }
    if (!_clock) return;
    [_clock invalidate];
    _clock = nil;
    [_pad releaseControls];
    ios_host::input::Publish({});
    try { if (_renderer) _renderer->Suspend(); }
    catch (const std::exception& error) { [self graphicsError:@(error.what())]; }
    [self log:@"Escena inactiva"];
}

- (void)changeFPS:(UISegmentedControl*)control
{
    _targetFPS = control.selectedSegmentIndex == 0 ? 30 : 60;
    [self updateFrameLimit];
}

- (void)updateFrameLimit
{
    NSProcessInfoThermalState thermal = NSProcessInfo.processInfo.thermalState;
    int limit = _targetFPS;
    if (thermal == NSProcessInfoThermalStateCritical) limit = 15;
    else if (thermal == NSProcessInfoThermalStateSerious) limit = 30;
    _clock.preferredFramesPerSecond = limit;
}

- (void)thermalChanged
{
    dispatch_async(dispatch_get_main_queue(), ^{
        [self updateFrameLimit];
        [self log:[NSString stringWithFormat:@"Estado térmico de iOS: %ld", (long)NSProcessInfo.processInfo.thermalState]];
    });
}

- (void)memoryWarning
{
    _hardware.text = [NSString stringWithFormat:@"%@ · iOS %@\n%@", DeviceModel(),
                      UIDevice.currentDevice.systemVersion, MemorySummary()];
    [self log:[NSString stringWithFormat:@"Aviso de memoria · %@", MemorySummary()]];
}

- (void)graphicsError:(NSString*)reason
{
    _renderer.reset();
    _failed = YES;
    _graphics.text = [@"Error gráfico: " stringByAppendingString:reason];
    [self log:_graphics.text];
}

- (void)frame:(CADisplayLink*)tick
{
    if (!_failed && _surface.window && CGRectGetWidth(_surface.bounds) > 0 && CGRectGetHeight(_surface.bounds) > 0)
    {
        auto* layer = (CAMetalLayer*)_surface.layer;
        const CGFloat scale = _surface.window.traitCollection.displayScale;
        const CGSize size = CGSizeMake(std::round(CGRectGetWidth(_surface.bounds) * scale),
                                       std::round(CGRectGetHeight(_surface.bounds) * scale));
        if (!CGSizeEqualToSize(layer.drawableSize, size))
        {
            layer.contentsScale = scale;
            layer.drawableSize = size;
        }
        try
        {
            if (!_renderer)
            {
                NSURL* cache = [NSFileManager.defaultManager URLsForDirectory:NSCachesDirectory inDomains:NSUserDomainMask].firstObject;
                _renderer = std::make_unique<ios_host::Triangle>((__bridge const void*)layer,
                    NSBundle.mainBundle.resourceURL.fileSystemRepresentation, cache.fileSystemRepresentation);
                [self log:[NSString stringWithFormat:@"MoltenVK inicializado · %@", @(_renderer->DeviceDescription().c_str())]];
                [self log:[NSString stringWithFormat:@"Capacidades GPU · %@", @(_renderer->Capabilities().c_str())]];
            }
            if (_renderer->Draw(uint32_t(size.width), uint32_t(size.height)))
            {
                ++_frames;
                if (_xenosFragment && !_renderer->UsingXenosFragment())
                {
                    _xenosFragment = NO;
                    _pendingXenosPresent = NO;
                    [self log:@"El swapchain reconstruido volvió al fragmento GLSL"];
                }
                if (_pendingXenosPresent)
                {
                    _pendingXenosPresent = NO;
                    [self log:@"Xenos → SPIR-V · presentación aceptada por Vulkan"];
                }
                if (!_firstFrame)
                {
                    _firstFrame = YES;
                    [self log:@"Primera presentación Vulkan aceptada"];
                }
            }
            if (_sampleStart == 0) _sampleStart = tick.timestamp;
            if (tick.timestamp - _sampleStart >= 1)
            {
                _graphics.text = [NSString stringWithFormat:@"MoltenVK · %.1f FPS de presentación · límite %ld",
                    _frames / (tick.timestamp - _sampleStart), (long)_clock.preferredFramesPerSecond];
                if (!_lastFrameReport || tick.timestamp - _lastFrameReport >= 15)
                {
                    [self log:_graphics.text];
                    _lastFrameReport = tick.timestamp;
                }
                _frames = 0;
                _sampleStart = tick.timestamp;
            }
        }
        catch (const std::exception& error) { [self graphicsError:@(error.what())]; }
    }
    [self publishControls];
}

- (void)publishControls
{
    if (!_clock) return;
    auto pads = ReadGameControllers();
    const bool external = pads[0].connected;
    pads[0] = ios_host::input::MergeTouch(pads[0], [_pad touchPad]);
    ios_host::input::Publish(pads);
    xinput::State guest{};
    ios_host::input::Read(0, guest);
    const auto& pad = guest.gamepad;
    NSString* status = [NSString stringWithFormat:@"%@ · Toques en el triángulo: %lu\nEje: %d, %d · Botones: %04X · LT/RT: %u/%u",
        external ? @"Mando conectado" : @"Controles táctiles", (unsigned long)_surface.touchCount,
        int(int16_t(uint16_t(pad.thumbLX))), int(int16_t(uint16_t(pad.thumbLY))),
        unsigned(pad.buttons), unsigned(pad.leftTrigger), unsigned(pad.rightTrigger)];
    if (![_input.text isEqualToString:status]) _input.text = status;
}

- (void)toggleXenosFragment
{
    if (!_renderer)
    {
        [self message:@"Vulkan" text:@"Espera a que se inicialice el renderer."];
        return;
    }
    const auto error = _renderer->UseXenosFragment(!_xenosFragment);
    if (!error.empty())
    {
        NSString* status = [NSString stringWithFormat:@"Xenos → SPIR-V: %s", error.c_str()];
        [self log:status];
        [self message:@"Fragmento Xenos" text:status];
        return;
    }
    _xenosFragment = !_xenosFragment;
    _pendingXenosPresent = _xenosFragment;
    if (!_xenosFragment) [self log:@"Fragmento GLSL seleccionado"];
}

- (void)testAudio
{
    using namespace apu::pcm;
    const NSUInteger probe = ++_audioProbe;
    ios_host::audio::Stop();
    if (const auto failure = ios_host::audio::Start())
    {
        [self log:@(failure)];
        [self message:@"Audio PCM" text:@(failure)];
        return;
    }

    constexpr size_t blocks = 28;
    constexpr double pi = 3.141592653589793;
    std::array<uint8_t, FrameBytes> frame{};
    size_t queued = 0;
    for (size_t block = 0; block < blocks; ++block)
    {
        for (size_t sample = 0; sample < SamplesPerChannel; ++sample)
        {
            const auto index = block * SamplesPerChannel + sample;
            const double envelope = std::sin(pi * index / (blocks * SamplesPerChannel - 1));
            // Two original components exercise the centre and right-surround
            // inputs of the same 5.1 mixer used for guest PCM.
            const auto write = [&](size_t channel, double hz)
            {
                const float amplitude = float(0.20 * envelope * std::sin(2 * pi * hz * index / Frequency));
                const uint32_t bits = __builtin_bswap32(std::bit_cast<uint32_t>(amplitude));
                std::memcpy(frame.data() + (channel * SamplesPerChannel + sample) * sizeof(bits), &bits, sizeof(bits));
            };
            write(2, 440);
            write(5, 660);
        }
        if (!ios_host::audio::SubmitGuestPcm(frame)) break;
        ++queued;
    }
    [self log:[NSString stringWithFormat:@"PCM 48 kHz · %zu/%zu bloques 5.1 encolados para AVAudioEngine", queued, blocks]];

    __weak DiagnosticController* weakSelf = self;
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, NSEC_PER_SEC / 2), dispatch_get_main_queue(), ^{
        DiagnosticController* owner = weakSelf;
        if (!owner || owner->_audioProbe != probe) return;
        ios_host::audio::Stop();
    });
}

- (void)audioInterrupted:(NSNotification*)notification
{
    const BOOL began = [notification.userInfo[AVAudioSessionInterruptionTypeKey] integerValue] == AVAudioSessionInterruptionTypeBegan;
    const BOOL canResume = ([notification.userInfo[AVAudioSessionInterruptionOptionKey] unsignedIntegerValue] &
        AVAudioSessionInterruptionOptionShouldResume) != 0;
    dispatch_async(dispatch_get_main_queue(), ^{
        if (const auto failure = ios_host::audio::SetInterrupted(began, canResume)) [self log:@(failure)];
    });
}

- (void)testMemory
{
    NSURL* temporary = NSFileManager.defaultManager.temporaryDirectory;
    ios_host::AddressSpace space;
    const auto error = space.Reserve(temporary.fileSystemRepresentation);
    if (error)
    {
        _storage.text = [NSString stringWithFormat:@"No se pudo reservar la memoria virtual (%d).", error.value()];
    }
    else
    {
        volatile uint8_t* base = space.Base();
        base[guest::kCachedBase] = 73;
        const bool aliases = base[guest::kPhysicalBase] == 73 && base[guest::kApertureBase] == 73;
        _storage.text = aliases ? @"Reserva virtual de 4 GiB, tres alias y archivo temporal verificados." :
                                  @"La reserva existe, pero no comparten datos los tres alias.";
    }
    [self log:_storage.text];
}

- (void)testDispatcher
{
    static BOOL running = NO;
    if (running) return;
    running = YES;
    [self log:@"Dispatcher con memoria invitada: iniciando"];
    dispatch_async(_guestDiagnostics, ^{
        int result = -1;
        try { result = pes_ios_dispatcher_probe(NSFileManager.defaultManager.temporaryDirectory.fileSystemRepresentation); }
        catch (...) { result = -2; }
        dispatch_async(dispatch_get_main_queue(), ^{
            running = NO;
            NSString* status = result == 0 ? @"Dispatcher con memoria invitada: PASS (eventos, semáforos, handles, temporizadores, mutex, esperas, big-endian, alias, protección de página, tabla de funciones, llamada indirecta nativa y atómicas de host)." :
                [NSString stringWithFormat:@"Dispatcher con memoria invitada: FAIL (%d)", result];
            [self log:status];
            [self message:@"Kernel Xbox 360" text:status];
        });
    });
}

- (void)testRecompiledPpc
{
    if (_ppcFixtureRunning) return;
    _ppcFixtureRunning = YES;
    [self log:@"XenonRecomp · prueba PowerPC original: iniciando"];
    dispatch_async(_guestDiagnostics, ^{
        const char* failure = nullptr;
        try { failure = RunPpcFixture(NSFileManager.defaultManager.temporaryDirectory.fileSystemRepresentation); }
        catch (...) { failure = "error al preparar el invitado"; }
        NSString* status = failure
            ? [NSString stringWithFormat:@"XenonRecomp · prueba PowerPC original: FAIL (%s)", failure]
            : @"XenonRecomp · prueba PowerPC original: PASS (GPR, FPR, VMX128, LR, CTR, CR, XER, llamadas y reserva atómica).";
        dispatch_async(dispatch_get_main_queue(), ^{
            self->_ppcFixtureRunning = NO;
            [self log:status];
            [self message:@"XenonRecomp" text:status];
        });
    });
}

- (void)chooseFolder
{
    UIAlertController* prompt = [UIAlertController alertControllerWithTitle:@"Verificar carpeta"
        message:@"Puedes indicar el SHA-256 de referencia de default.xex." preferredStyle:UIAlertControllerStyleAlert];
    [prompt addTextFieldWithConfigurationHandler:^(UITextField* field) {
        field.placeholder = @"SHA-256 (opcional)";
        field.autocorrectionType = UITextAutocorrectionTypeNo;
        field.autocapitalizationType = UITextAutocapitalizationTypeNone;
    }];
    [prompt addAction:[UIAlertAction actionWithTitle:@"Cancelar" style:UIAlertActionStyleCancel handler:nil]];
    __weak DiagnosticController* weakSelf = self;
    __weak UIAlertController* weakPrompt = prompt;
    [prompt addAction:[UIAlertAction actionWithTitle:@"Elegir carpeta" style:UIAlertActionStyleDefault handler:^(UIAlertAction*) {
        NSString* sha = [weakPrompt.textFields.firstObject.text stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceAndNewlineCharacterSet];
        NSCharacterSet* hex = [NSCharacterSet characterSetWithCharactersInString:@"0123456789abcdefABCDEF"];
        if (sha.length && (sha.length != 64 || [sha rangeOfCharacterFromSet:hex.invertedSet].location != NSNotFound))
        {
            dispatch_async(dispatch_get_main_queue(), ^{
                [weakSelf message:@"SHA-256 inválido" text:@"Introduce 64 caracteres hexadecimales."];
            });
            return;
        }
        DiagnosticController* owner = weakSelf;
        if (!owner) return;
        owner->_expectedHash = sha;
        UIDocumentPickerViewController* picker = [[UIDocumentPickerViewController alloc]
            initForOpeningContentTypes:@[UTTypeFolder] asCopy:NO];
        picker.delegate = owner;
        [owner presentViewController:picker animated:YES completion:nil];
    }]];
    [self presentViewController:prompt animated:YES completion:nil];
}

- (void)documentPicker:(UIDocumentPickerViewController*)picker didPickDocumentsAtURLs:(NSArray<NSURL*>*)urls
{
    NSURL* folder = urls.firstObject;
    if (!folder) return;
    NSString* sha = _expectedHash;
    _expectedHash = nil;
    [self inspectFolder:folder expectedHash:sha];
}

- (void)inspectFolder:(NSURL*)folder expectedHash:(NSString*)sha
{
    _choose.enabled = NO;
    _forget.enabled = NO;
    _files.text = folder ? @"Leyendo los archivos…" : @"Abriendo la carpeta guardada…";
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY, 0), ^{
        NSString* result = folder ? InspectGameFolder(folder, sha) : InspectSavedGameFolder();
        dispatch_async(dispatch_get_main_queue(), ^{
            self->_files.text = result;
            self->_choose.enabled = YES;
            self->_forget.enabled = HasSavedGameFolder();
            [self log:@"Lectura de Archivos finalizada"];
        });
    });
}

- (void)forgetFolder
{
    ForgetGameFolder();
    _forget.enabled = NO;
    _files.text = @"Selecciona una carpeta en Archivos.";
}

- (void)documentPickerWasCancelled:(UIDocumentPickerViewController*)picker { _expectedHash = nil; }

- (void)exportLog:(UIButton*)sender
{
    if (![_log writeToURL:_logURL atomically:YES encoding:NSUTF8StringEncoding error:nullptr])
    {
        [self message:@"Diagnóstico" text:@"No se pudo escribir el registro."];
        return;
    }
    UIActivityViewController* share = [[UIActivityViewController alloc] initWithActivityItems:@[_logURL] applicationActivities:nil];
    share.popoverPresentationController.sourceView = sender;
    [self presentViewController:share animated:YES completion:nil];
}

- (void)message:(NSString*)title text:(NSString*)text
{
    UIAlertController* alert = [UIAlertController alertControllerWithTitle:title message:text preferredStyle:UIAlertControllerStyleAlert];
    [alert addAction:[UIAlertAction actionWithTitle:@"Aceptar" style:UIAlertActionStyleDefault handler:nil]];
    [self presentViewController:alert animated:YES completion:nil];
}
@end

@interface DiagnosticScene : UIResponder <UIWindowSceneDelegate>
@property(nonatomic, strong) UIWindow* window;
@end

@implementation DiagnosticScene {
    DiagnosticController* _diagnostic;
}
- (void)scene:(UIScene*)scene willConnectToSession:(UISceneSession*)session options:(UISceneConnectionOptions*)options
{
    if (![scene isKindOfClass:UIWindowScene.class]) return;
    self.window = [[UIWindow alloc] initWithWindowScene:(UIWindowScene*)scene];
    _diagnostic = [DiagnosticController new];
    self.window.rootViewController = [[UINavigationController alloc] initWithRootViewController:_diagnostic];
    [self.window makeKeyAndVisible];
}
- (void)sceneDidBecomeActive:(UIScene*)scene { [_diagnostic setRenderingActive:YES]; }
- (void)sceneWillResignActive:(UIScene*)scene { [_diagnostic setRenderingActive:NO]; }
- (void)sceneDidDisconnect:(UIScene*)scene
{
    [_diagnostic setRenderingActive:NO];
    self.window = nil;
    _diagnostic = nil;
}
@end

@interface DiagnosticApp : UIResponder <UIApplicationDelegate>
@end
@implementation DiagnosticApp
@end

int main(int argc, char* argv[])
{
    @autoreleasepool
    {
        return UIApplicationMain(argc, argv, nil, NSStringFromClass(DiagnosticApp.class));
    }
}
