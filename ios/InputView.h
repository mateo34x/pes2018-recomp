// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#import <UIKit/UIKit.h>

#include "ios/input.h"

@interface InputView : UIStackView
@property(nonatomic, copy) void (^changed)(void);
- (ios_host::input::Pad)touchPad;
- (void)releaseControls;
@end

ios_host::input::Pads ReadGameControllers();
