#import "BootViewController.h"
#import <QuartzCore/QuartzCore.h>
#include "../../common/protocol.h"
#include "../../common/darwin_socket.h"

static const char *BO_SOCKET_PATH = "/var/run/boot-omarchy.sock";

@interface BOBootViewController ()
@property(nonatomic, retain) UILabel *statusLabel;
@property(nonatomic, retain) UIButton *bootButton;
@end

@implementation BOBootViewController

static struct bo_message BORequest(uint32_t command) {
    struct bo_message response = {0};
    response.result = BO_RESULT_INTERNAL;
    strncpy(response.text, "Root worker is unavailable", sizeof(response.text)-1);
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd < 0)
        return response;
    struct sockaddr_un address = {0};
    address.sun_len = sizeof(address);
    address.sun_family = AF_UNIX;
    strncpy(address.sun_path, BO_SOCKET_PATH, sizeof(address.sun_path)-1);
    if (connect(fd, (struct sockaddr *)&address, sizeof(address)) == 0) {
        struct bo_message request = {0};
        request.magic = BO_MAGIC;
        request.version = BO_PROTOCOL_VERSION;
        request.bytes = sizeof(request);
        request.command = command;
        if (send(fd, &request, sizeof(request), 0) == sizeof(request))
            (void)recv(fd, &response, sizeof(response), MSG_WAITALL);
    }
    close(fd);
    return response;
}

- (void)viewDidLoad {
    [super viewDidLoad];
    self.view.backgroundColor = [UIColor colorWithRed:0.055 green:0.067
        blue:0.082 alpha:1.0];

    UIImageView *logo = [[[UIImageView alloc]
        initWithImage:[UIImage imageNamed:@"OmarchyLogo"]] autorelease];
    logo.contentMode = UIViewContentModeScaleAspectFit;
    logo.frame = CGRectMake(0, 0, 210, 210);
    logo.center = CGPointMake(self.view.bounds.size.width / 2.0, 230);
    logo.autoresizingMask = UIViewAutoresizingFlexibleLeftMargin |
        UIViewAutoresizingFlexibleRightMargin;
    [self.view addSubview:logo];

    UILabel *title = [[[UILabel alloc] initWithFrame:CGRectMake(40, 350,
        self.view.bounds.size.width - 80, 60)] autorelease];
#ifdef BO_QUALIFICATION_ONCE
    title.text = @"Boot Omarchy";
#else
    title.text = @"Boot Omarchy";
#endif
    title.textColor = [UIColor whiteColor];
    title.textAlignment = NSTextAlignmentCenter;
    title.font = [UIFont boldSystemFontOfSize:32];
    title.autoresizingMask = UIViewAutoresizingFlexibleWidth;
    [self.view addSubview:title];

    self.statusLabel = [[[UILabel alloc] initWithFrame:CGRectMake(50, 430,
        self.view.bounds.size.width - 100, 90)] autorelease];
    self.statusLabel.textColor = [UIColor colorWithWhite:0.75 alpha:1.0];
    self.statusLabel.textAlignment = NSTextAlignmentCenter;
    self.statusLabel.numberOfLines = 4;
    self.statusLabel.autoresizingMask = UIViewAutoresizingFlexibleWidth;
    [self.view addSubview:self.statusLabel];

    self.bootButton = [UIButton buttonWithType:UIButtonTypeSystem];
    self.bootButton.frame = CGRectMake((self.view.bounds.size.width - 300)/2,
        550, 300, 58);
    self.bootButton.autoresizingMask = UIViewAutoresizingFlexibleLeftMargin |
        UIViewAutoresizingFlexibleRightMargin;
    self.bootButton.backgroundColor = [UIColor colorWithRed:0.62 green:0.81
        blue:0.42 alpha:1.0];
#ifdef BO_QUALIFICATION_ONCE
    [self.bootButton setTitle:@"Boot"
        forState:UIControlStateNormal];
#else
    [self.bootButton setTitle:@"Boot Omarchy" forState:UIControlStateNormal];
#endif
    [self.bootButton setTitleColor:[UIColor blackColor]
        forState:UIControlStateNormal];
    self.bootButton.titleLabel.font = [UIFont boldSystemFontOfSize:20];
    self.bootButton.layer.cornerRadius = 12;
    [self.bootButton addTarget:self action:@selector(bootTapped:)
        forControlEvents:UIControlEventTouchUpInside];
    [self.view addSubview:self.bootButton];
#ifdef BO_QUALIFICATION_ONCE
    UILabel *wakeInstruction = [[[UILabel alloc] initWithFrame:CGRectMake(50,
        630, self.view.bounds.size.width - 100, 90)] autorelease];
    wakeInstruction.text = @"Tap Boot once. The iPad will wake automatically if Omarchy does not start.";
    wakeInstruction.textColor = [UIColor colorWithWhite:0.75 alpha:1.0];
    wakeInstruction.textAlignment = NSTextAlignmentCenter;
    wakeInstruction.numberOfLines = 3;
    wakeInstruction.font = [UIFont boldSystemFontOfSize:18];
    wakeInstruction.autoresizingMask = UIViewAutoresizingFlexibleWidth;
    [self.view addSubview:wakeInstruction];
#endif
    [self refreshStatus];
}

- (void)refreshStatus {
    struct bo_message response = BORequest(BO_COMMAND_STATUS);
    self.statusLabel.text = [NSString stringWithUTF8String:response.text];
    self.bootButton.enabled = response.result == BO_RESULT_OK;
    self.bootButton.alpha = self.bootButton.enabled ? 1.0 : 0.45;
}

- (void)bootTapped:(id)sender {
    (void)sender;
    self.bootButton.enabled = NO;
#ifdef BO_QUALIFICATION_ONCE
    self.statusLabel.text = @"Consuming the one qualification attempt…";
#else
    self.statusLabel.text = @"Verifying and preparing the handoff…";
#endif
    struct bo_message response = BORequest(BO_COMMAND_BOOT);
    self.statusLabel.text = [NSString stringWithUTF8String:response.text];
    self.bootButton.enabled = response.result == BO_RESULT_OK;
}

- (void)dealloc {
    [_statusLabel release];
    [_bootButton release];
    [super dealloc];
}

@end
