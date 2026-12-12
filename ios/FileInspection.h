// SPDX-License-Identifier: GPL-3.0-only
#import <Foundation/Foundation.h>

NSString* InspectGameFolder(NSURL* folder, NSString* expectedSHA256);
NSString* InspectSavedGameFolder();
BOOL HasSavedGameFolder();
void ForgetGameFolder();
