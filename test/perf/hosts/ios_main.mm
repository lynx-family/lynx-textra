// Copyright 2026 The Lynx Authors. All rights reserved.
// Licensed under the Apache License Version 2.0 that can be found in the
// LICENSE file in the root directory of this source tree.
#import <UIKit/UIKit.h>

#include "test/perf/shaping_benchmark.h"

@interface TextraPerfSceneDelegate : UIResponder <UIWindowSceneDelegate>
@property(nonatomic, strong) UIWindow* window;
@end

@implementation TextraPerfSceneDelegate
- (void)scene:(UIScene*)scene
    willConnectToSession:(UISceneSession*)session
                 options:(UISceneConnectionOptions*)options {
  self.window = [[UIWindow alloc] initWithWindowScene:(UIWindowScene*)scene];
  self.window.rootViewController = [[UIViewController alloc] init];
  [self.window makeKeyAndVisible];
}
@end

// Each request keeps the original native timers and main-thread execution.
static NSData* RunRequest(NSDictionary* request, NSString* metadata) {
  NSData* data = [NSJSONSerialization dataWithJSONObject:request
                                                 options:0
                                                   error:nil];
  NSString* input = [[NSString alloc] initWithData:data
                                          encoding:NSUTF8StringEncoding];
  std::string response;
  const int status =
      RunShapingBenchmark(input.UTF8String, metadata.UTF8String, &response);
  NSMutableDictionary* reply;
  if (status) {
    reply = [@{
      @"error" : @"benchmark failed",
      @"code" : @(status)
    } mutableCopy];
  } else {
    NSData* result = [NSData dataWithBytes:response.data()
                                    length:response.size()];
    reply =
        [[NSJSONSerialization JSONObjectWithData:result
                                         options:NSJSONReadingMutableContainers
                                           error:nil] mutableCopy];
  }
  reply[@"request_id"] = request[@"request_id"];
  return [NSJSONSerialization dataWithJSONObject:reply options:0 error:nil];
}

@interface TextraPerfDelegate : UIResponder <UIApplicationDelegate>
@property(nonatomic, strong) UIWindow* window;
@property(nonatomic, strong) NSTimer* timer;
@end

@implementation TextraPerfDelegate
- (BOOL)application:(UIApplication*)application
    didFinishLaunchingWithOptions:(NSDictionary*)options {
  NSString* directory = NSSearchPathForDirectoriesInDomains(
                            NSDocumentDirectory, NSUserDomainMask, YES)
                            .firstObject;
  NSString* requestPath =
      [directory stringByAppendingPathComponent:@"request.json"];
  NSString* responsePath =
      [directory stringByAppendingPathComponent:@"response.json"];
  NSData* data = [NSData
      dataWithContentsOfFile:[NSBundle.mainBundle pathForResource:@"metadata"
                                                           ofType:@"json"]];
  if (!data) return NO;
  NSMutableDictionary* description =
      [[NSJSONSerialization JSONObjectWithData:data
                                       options:NSJSONReadingMutableContainers
                                         error:nil] mutableCopy];
  if (!description) return NO;
  description[@"font_root"] = [NSBundle.mainBundle.resourcePath
      stringByAppendingPathComponent:@"fonts"];
  NSString* metadata = [[NSString alloc]
      initWithData:[NSJSONSerialization dataWithJSONObject:description
                                                   options:0
                                                     error:nil]
          encoding:NSUTF8StringEncoding];
  __block BOOL batchRunning = NO;
  self.timer = [NSTimer
      scheduledTimerWithTimeInterval:0.01
                             repeats:YES
                               block:^(NSTimer* timer) {
                                 if (batchRunning) return;
                                 NSData* data = [NSData
                                     dataWithContentsOfFile:requestPath];
                                 if (!data) return;
                                 [NSFileManager.defaultManager
                                     removeItemAtPath:requestPath
                                                error:nil];
                                 NSDictionary* request = [NSJSONSerialization
                                     JSONObjectWithData:data
                                                options:0
                                                  error:nil];
                                 NSArray* requests = request[@"requests"];
                                 if (![requests isKindOfClass:NSArray.class]) {
                                   [RunRequest(request, metadata)
                                       writeToFile:responsePath
                                        atomically:YES];
                                   return;
                                 }
                                 batchRunning = YES;
                                 NSString* output =
                                     [directory stringByAppendingPathComponent:
                                                    @"response.jsonl"];
                                 [NSData.data writeToFile:output atomically:NO];
                                 NSFileHandle* stream = [NSFileHandle
                                     fileHandleForWritingAtPath:output];
                                 NSOperation* previous = nil;
                                 for (NSDictionary* item in requests) {
                                   // Yield the runloop between cases without
                                   // moving benchmark work off main.
                                   NSBlockOperation* operation = [NSBlockOperation
                                       blockOperationWithBlock:^{
                                         @autoreleasepool {
                                           [stream
                                               writeData:RunRequest(item,
                                                                    metadata)];
                                           [stream
                                               writeData:
                                                   [@"\n"
                                                       dataUsingEncoding:
                                                           NSUTF8StringEncoding]];
                                         }
                                       }];
                                   if (previous)
                                     [operation addDependency:previous];
                                   [NSOperationQueue.mainQueue
                                       addOperation:operation];
                                   previous = operation;
                                 }
                                 NSBlockOperation* completion =
                                     [NSBlockOperation
                                         blockOperationWithBlock:^{
                                           [stream closeFile];
                                           batchRunning = NO;
                                         }];
                                 if (previous)
                                   [completion addDependency:previous];
                                 [NSOperationQueue.mainQueue
                                     addOperation:completion];
                               }];
  return YES;
}
@end

int main(int argc, char** argv) {
  @autoreleasepool {
    return UIApplicationMain(argc, argv, nil,
                             NSStringFromClass(TextraPerfDelegate.class));
  }
}
