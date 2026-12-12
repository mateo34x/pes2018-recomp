// SPDX-License-Identifier: GPL-3.0-only
#import "InputView.h"
#import <GameController/GameController.h>

#include <algorithm>
#include <cmath>

@interface InputStick : UIControl
@property(nonatomic, readonly) CGPoint axes;
- (void)reset;
@end

@implementation InputStick {
    UITouch* _finger;
    UIView* _thumb;
    CGPoint _axes;
}

- (instancetype)initWithFrame:(CGRect)frame
{
    if ((self = [super initWithFrame:frame]))
    {
        self.backgroundColor = UIColor.tertiarySystemFillColor;
        self.layer.cornerRadius = 20;
        self.isAccessibilityElement = YES;
        self.accessibilityLabel = @"Joystick izquierdo";
        _thumb = [[UIView alloc] initWithFrame:CGRectMake(0, 0, 32, 32)];
        _thumb.layer.cornerRadius = 16;
        _thumb.userInteractionEnabled = NO;
        _thumb.backgroundColor = UIColor.systemBlueColor;
        [self addSubview:_thumb];
    }
    return self;
}

- (CGPoint)axes { return _axes; }

- (void)layoutSubviews
{
    [super layoutSubviews];
    const CGRect bounds = self.bounds;
    const CGFloat range = std::max(CGFloat(1), std::min(CGRectGetWidth(bounds), CGRectGetHeight(bounds)) / 2 - 18);
    _thumb.center = CGPointMake(CGRectGetMidX(bounds) + _axes.x * range, CGRectGetMidY(bounds) - _axes.y * range);
}

- (void)sample:(UITouch*)finger
{
    if (!finger) return;
    const CGRect bounds = self.bounds;
    const CGPoint location = [finger locationInView:self];
    const CGFloat range = std::max(CGFloat(1), std::min(CGRectGetWidth(bounds), CGRectGetHeight(bounds)) / 2 - 18);
    const CGFloat dx = (location.x - CGRectGetMidX(bounds)) / range;
    const CGFloat dy = (CGRectGetMidY(bounds) - location.y) / range;
    const CGFloat magnitude = std::max(CGFloat(1), std::hypot(dx, dy));
    _axes = CGPointMake(dx / magnitude, dy / magnitude);
    [self setNeedsLayout];
    [self sendActionsForControlEvents:UIControlEventValueChanged];
}

- (void)reset
{
    _finger = nil;
    _axes = CGPointZero;
    [self setNeedsLayout];
    [self sendActionsForControlEvents:UIControlEventValueChanged];
}

- (void)touchesBegan:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event
{
    if (!_finger) { _finger = touches.anyObject; [self sample:_finger]; }
}

- (void)touchesMoved:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event
{
    if (_finger && [touches containsObject:_finger]) [self sample:_finger];
}

- (void)touchesEnded:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event
{
    if (_finger && [touches containsObject:_finger]) [self reset];
}

- (void)touchesCancelled:(NSSet<UITouch*>*)touches withEvent:(UIEvent*)event
{
    [self touchesEnded:touches withEvent:event];
}
@end

namespace
{
    constexpr uint32_t TouchLT = 1u << 16;
    constexpr uint32_t TouchRT = 1u << 17;
    struct LayoutButton { NSString* title; NSString* accessibility; uint32_t mask; };
}

@implementation InputView {
    InputStick* _stick;
    uint32_t _pressed;
}

- (instancetype)initWithFrame:(CGRect)frame
{
    if ((self = [super initWithFrame:frame]))
    {
        self.axis = UILayoutConstraintAxisVertical;
        self.spacing = 6;
        _stick = [[InputStick alloc] initWithFrame:CGRectZero];
        [_stick.heightAnchor constraintEqualToConstant:76].active = YES;
        [_stick addTarget:self action:@selector(stickChanged) forControlEvents:UIControlEventValueChanged];
        [self addArrangedSubview:_stick];
        const LayoutButton rows[][5] = {
            {{@"↑", @"Arriba", xinput::Up}, {@"↓", @"Abajo", xinput::Down},
             {@"←", @"Izquierda", xinput::Left}, {@"→", @"Derecha", xinput::Right},
             {@"Inicio", @"Start", xinput::Start}},
            {{@"A", @"A", xinput::A}, {@"B", @"B", xinput::B}, {@"X", @"X", xinput::X},
             {@"Y", @"Y", xinput::Y}, {@"Atrás", @"Back", xinput::Back}},
            {{@"LB", @"LB", xinput::LB}, {@"RB", @"RB", xinput::RB}, {@"LT", @"LT", TouchLT},
             {@"RT", @"RT", TouchRT}, {}},
        };
        for (const auto& buttons : rows)
        {
            UIStackView* row = [UIStackView new];
            row.distribution = UIStackViewDistributionFillEqually;
            row.spacing = 4;
            for (const auto& entry : buttons)
            {
                if (!entry.title) continue;
                UIButton* button = [UIButton buttonWithType:UIButtonTypeSystem];
                UIButtonConfiguration* configuration = [UIButtonConfiguration tintedButtonConfiguration];
                configuration.title = entry.title;
                configuration.contentInsets = NSDirectionalEdgeInsetsMake(4, 0, 4, 0);
                button.configuration = configuration;
                [button.heightAnchor constraintGreaterThanOrEqualToConstant:44].active = YES;
                button.accessibilityLabel = entry.accessibility;
                button.tag = entry.mask;
                [button addTarget:self action:@selector(buttonDown:) forControlEvents:UIControlEventTouchDown | UIControlEventTouchDragEnter];
                [button addTarget:self action:@selector(buttonUp:) forControlEvents:UIControlEventTouchUpInside |
                    UIControlEventTouchUpOutside | UIControlEventTouchCancel | UIControlEventTouchDragExit];
                [row addArrangedSubview:button];
            }
            [self addArrangedSubview:row];
        }
    }
    return self;
}

- (void)stickChanged { if (self.changed) self.changed(); }

- (void)buttonDown:(UIButton*)button
{
    _pressed |= uint32_t(button.tag);
    [self stickChanged];
}

- (void)buttonUp:(UIButton*)button
{
    _pressed &= ~uint32_t(button.tag);
    [self stickChanged];
}

- (ios_host::input::Pad)touchPad
{
    const CGPoint axes = _stick.axes;
    return {true, uint16_t(_pressed), uint8_t(_pressed & TouchLT ? 255 : 0),
            uint8_t(_pressed & TouchRT ? 255 : 0), ios_host::input::Axis(axes.x), ios_host::input::Axis(axes.y)};
}

- (void)releaseControls
{
    _pressed = 0;
    [_stick reset];
}
@end

ios_host::input::Pads ReadGameControllers()
{
    using namespace ios_host::input;
    Pads pads{};
    size_t slot = 0;
    for (GCController* controller in GCController.controllers)
    {
        GCExtendedGamepad* gamepad = controller.extendedGamepad;
        if (!gamepad) continue;
        auto& pad = pads[slot++];
        pad.connected = true;
        const auto set = [&](GCControllerButtonInput* button, xinput::Button bit)
        {
            if (button.pressed) pad.buttons |= bit;
        };
        set(gamepad.dpad.up, xinput::Up);
        set(gamepad.dpad.down, xinput::Down);
        set(gamepad.dpad.left, xinput::Left);
        set(gamepad.dpad.right, xinput::Right);
        set(gamepad.buttonMenu, xinput::Start);
        set(gamepad.buttonOptions, xinput::Back);
        set(gamepad.leftThumbstickButton, xinput::LeftStick);
        set(gamepad.rightThumbstickButton, xinput::RightStick);
        set(gamepad.leftShoulder, xinput::LB);
        set(gamepad.rightShoulder, xinput::RB);
        set(gamepad.buttonA, xinput::A);
        set(gamepad.buttonB, xinput::B);
        set(gamepad.buttonX, xinput::X);
        set(gamepad.buttonY, xinput::Y);
        pad.leftTrigger = Trigger(gamepad.leftTrigger.value);
        pad.rightTrigger = Trigger(gamepad.rightTrigger.value);
        pad.leftX = Axis(gamepad.leftThumbstick.xAxis.value);
        pad.leftY = Axis(gamepad.leftThumbstick.yAxis.value);
        pad.rightX = Axis(gamepad.rightThumbstick.xAxis.value);
        pad.rightY = Axis(gamepad.rightThumbstick.yAxis.value);
        if (slot == pads.size()) break;
    }
    return pads;
}
