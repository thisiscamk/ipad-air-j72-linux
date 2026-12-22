#import "AppDelegate.h"
#import "BootViewController.h"

@implementation BOAppDelegate

- (BOOL)application:(UIApplication *)application
    didFinishLaunchingWithOptions:(NSDictionary *)options {
    (void)application;
    (void)options;
    self.window = [[[UIWindow alloc] initWithFrame:[UIScreen mainScreen].bounds]
        autorelease];
    self.window.rootViewController = [[[BOBootViewController alloc] init]
        autorelease];
    [self.window makeKeyAndVisible];
    return YES;
}

- (void)dealloc {
    [_window release];
    [super dealloc];
}

@end
