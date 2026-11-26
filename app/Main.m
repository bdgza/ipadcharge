#include "battery.h"
#import <UIKit/UIKit.h>
#include "shared.h"
#include <math.h>

static NSString *reading(double x, NSString *format){
    return isfinite(x)?[NSString stringWithFormat:format,x]:@"Unavailable";
}
@interface Gauge : UIView
@property double percent;
@end
@implementation Gauge
-(void)drawRect:(CGRect)rect{
    CGRect shell=CGRectInset(self.bounds,2,5);shell.size.width-=6;
    UIBezierPath *outline=[UIBezierPath bezierPathWithRoundedRect:shell cornerRadius:6];
    [[UIColor darkGrayColor] setStroke];outline.lineWidth=2;[outline stroke];
    [[UIColor darkGrayColor] setFill];UIRectFill(CGRectMake(CGRectGetMaxX(shell)+2,CGRectGetMidY(shell)-5,4,10));
    CGRect fill=CGRectInset(shell,4,4);fill.size.width*=isfinite(_percent)?_percent/100:0;
    [[UIColor colorWithRed:.18 green:.65 blue:.32 alpha:1] setFill];
    [[UIBezierPath bezierPathWithRoundedRect:fill cornerRadius:3] fill];
}
@end
@interface Panel : UITableViewController
@end
@implementation Panel {
    Config cfg; Status status; Battery b; BOOL measured,online,configured;
    NSTimer *timer; Gauge *gauge; double previous,systemDifference; NSString *feedback; double startDeadline;
}
-(void)viewDidLoad{
    [super viewDidLoad];self.title=@"iPadCharge";previous=NAN;
    self.tableView.cellLayoutMarginsFollowReadableWidth=YES;
    self.tableView.rowHeight=52;
}
-(void)viewWillAppear:(BOOL)animated{
    [super viewWillAppear:animated];[self refresh];timer=[NSTimer scheduledTimerWithTimeInterval:2 target:self selector:@selector(refresh) userInfo:nil repeats:YES];
}
-(void)viewDidDisappear:(BOOL)animated{[timer invalidate];timer=nil;[super viewDidDisappear:animated];}
-(void)refresh{
    RegistrySample r={0};measured=read_registry(&r)==0;
    if(measured){decode_battery(&r,&b,&previous);systemDifference=r.iops_remaining-b.reported_percent;CFRelease(r.properties);}
    configured=config_read(&cfg)==0;online=status_read(&status)==0;
    NSUserDefaults *prefs=[NSUserDefaults standardUserDefaults];
    long boot=boot_time();
    if(configured && cfg.session && boot && [prefs boolForKey:@"restoreAfterBoot"] &&
       [prefs integerForKey:@"lastBoot"] && [prefs integerForKey:@"lastBoot"]!=boot){
        [prefs setInteger:boot forKey:@"lastBoot"];
        if(online)[self apply:"enable" value:0];
        else [self startOwner];
    }
    if(startDeadline && online)startDeadline=0;
    if(startDeadline && monotime()>startDeadline){
        startDeadline=0;
        config_edit("disable",0,0);
        feedback=@"Controller unavailable. Check that Socket is active and retry.";
    }
    [self.tableView reloadData];
}
-(NSInteger)numberOfSectionsInTableView:(UITableView*)t{return 4;}
-(NSInteger)tableView:(UITableView*)t numberOfRowsInSection:(NSInteger)s{return ((NSInteger[]){3,2,5,2})[s];}
-(NSString*)tableView:(UITableView*)t titleForHeaderInSection:(NSInteger)s{return @[@"Battery charge",@"Battery statistics",@"Charge management",@""][s];}
-(NSString*)tableView:(UITableView*)t titleForFooterInSection:(NSInteger)s{
    if(s==3)return feedback;
    if(s!=0)return nil;
    if(!measured)return @"Battery measurements unavailable";
    return [NSString stringWithFormat:@"Raw %@   ·   Snapshot %@   ·   System − reported %@",reading(b.raw_percent,@"%.2f%%"),reading(isfinite(b.update_time)?time(NULL)-b.update_time:NAN,@"%.0f s old"),reading(systemDifference,@"%+.1f pp")];
}
-(UITableViewCell*)tableView:(UITableView*)t cellForRowAtIndexPath:(NSIndexPath*)ip{
    UITableViewCell *c=[[UITableViewCell alloc]initWithStyle:UITableViewCellStyleValue1 reuseIdentifier:nil];
    NSInteger s=ip.section,i=ip.row;
    c.selectionStyle=UITableViewCellSelectionStyleNone;
    if(s==0 && i==0){
        c.textLabel.text=reading(measured?b.display_percent:NAN,@"%.0f%%");
        c.textLabel.font=[UIFont boldSystemFontOfSize:34];
        gauge=[[Gauge alloc]initWithFrame:CGRectMake(0,0,96,44)];gauge.backgroundColor=[UIColor clearColor];gauge.percent=measured?b.display_percent:NAN;c.accessoryView=gauge;
    }else if(s==0 && i==1){
        c.textLabel.text=!measured || b.external==UNKNOWN?@"Power unknown":b.external==YES?@"External power connected":@"Power disconnected";
        c.detailTextLabel.text=!measured || b.charging==UNKNOWN?@"Charging unknown":b.charging==YES?@"Charging":@"Not charging";
    }else if(s==0){
        c.textLabel.text=@"Controller status";c.detailTextLabel.text=!configured?@"Configuration error":online?[NSString stringWithUTF8String:status.message]:(startDeadline?@"Starting controller…":@"Controller offline");
        if(online && status.enabled && status.held)c.detailTextLabel.text=@"Charging inhibited";
        c.detailTextLabel.adjustsFontSizeToFitWidth=YES;
    }else if(s==1){
        NSArray *titles=i?@[@"Battery current",@"Battery voltage"]:@[@"Battery health",@"Temperature"];
        NSArray *values=i?@[reading(measured?b.current_ma:NAN,@"%+.0f mA"),reading(measured?b.voltage_mv/1000:NAN,@"%.2f V")]:@[reading(measured?b.health:NAN,@"%.1f%%"),reading(measured?b.temperature:NAN,@"%.1f °C")];
        UIStackView *stack=[[UIStackView alloc]init];stack.distribution=UIStackViewDistributionFillEqually;
        for(int j=0;j<2;j++){
            UILabel *label=[[UILabel alloc]init];label.font=[UIFont systemFontOfSize:13];label.textColor=[UIColor grayColor];label.text=titles[j];
            UILabel *v=[[UILabel alloc]init];v.font=[UIFont boldSystemFontOfSize:18];v.text=values[j];
            UIStackView *col=[[UIStackView alloc]initWithArrangedSubviews:@[label,v]];col.axis=UILayoutConstraintAxisVertical;[stack addArrangedSubview:col];
        }
        stack.translatesAutoresizingMaskIntoConstraints=NO;[c.contentView addSubview:stack];
        UILayoutGuide *g=c.contentView.layoutMarginsGuide;
        [NSLayoutConstraint activateConstraints:@[[stack.leadingAnchor constraintEqualToAnchor:g.leadingAnchor],[stack.trailingAnchor constraintEqualToAnchor:g.trailingAnchor],[stack.centerYAnchor constraintEqualToAnchor:c.contentView.centerYAnchor]]];
    }else if(s==2){
        c.textLabel.text=@[@"Automatic management",@"Resume charging at",@"Stop charging at",@"Monitoring interval",@"Resume on first open after reboot"][i];
        if(!i){UISwitch *sw=[[UISwitch alloc]init];sw.on=online && status.enabled;sw.enabled=configured && !startDeadline;
            [sw addTarget:self action:@selector(toggle:) forControlEvents:UIControlEventValueChanged];c.accessoryView=sw;}
        else if(i==4){UISwitch *resume=[[UISwitch alloc]init];resume.on=[[NSUserDefaults standardUserDefaults] boolForKey:@"restoreAfterBoot"];[resume addTarget:self action:@selector(resumeChanged:) forControlEvents:UIControlEventValueChanged];c.accessoryView=resume;}
        else{c.detailTextLabel.text=configured?[NSString stringWithFormat:i==3?@"%d seconds":@"%d%%",i==1?cfg.low:i==2?cfg.high:cfg.interval]:@"Unavailable";c.accessoryType=UITableViewCellAccessoryDisclosureIndicator;}
    }else{c.textLabel.text=i?@"Restore default settings":@"Restore normal charging";c.textLabel.textColor=self.view.tintColor;}
    return c;
}
-(CGFloat)tableView:(UITableView*)table heightForFooterInSection:(NSInteger)section{
    if(section==2)return configured?48:8;
    return UITableViewAutomaticDimension;
}
-(UIView*)tableView:(UITableView*)table viewForFooterInSection:(NSInteger)section{
    if(section!=2 || !configured)return nil;
    UIView *footer=[[UIView alloc]init];
    UILayoutGuide *g=footer.readableContentGuide;
    UIView *track=[[UIView alloc]init];track.backgroundColor=[UIColor colorWithWhite:.83 alpha:1];track.layer.cornerRadius=4;
    track.translatesAutoresizingMaskIntoConstraints=NO;[footer addSubview:track];
    [NSLayoutConstraint activateConstraints:@[[track.leadingAnchor constraintEqualToAnchor:g.leadingAnchor constant:16],[track.trailingAnchor constraintEqualToAnchor:g.trailingAnchor constant:-16],[track.centerYAnchor constraintEqualToAnchor:footer.centerYAnchor],[track.heightAnchor constraintEqualToConstant:8]]];
    UILayoutGuide *offset=[[UILayoutGuide alloc]init];[track addLayoutGuide:offset];
    UIView *band=[[UIView alloc]init];band.translatesAutoresizingMaskIntoConstraints=NO;band.backgroundColor=[UIColor colorWithRed:.18 green:.65 blue:.32 alpha:1];band.layer.cornerRadius=4;[track addSubview:band];
    [NSLayoutConstraint activateConstraints:@[[offset.leadingAnchor constraintEqualToAnchor:track.leadingAnchor],[offset.widthAnchor constraintEqualToAnchor:track.widthAnchor multiplier:MAX(.00001,cfg.low/100.)],[band.leadingAnchor constraintEqualToAnchor:offset.trailingAnchor],[band.widthAnchor constraintEqualToAnchor:track.widthAnchor multiplier:(cfg.high-cfg.low)/100.],[band.topAnchor constraintEqualToAnchor:track.topAnchor],[band.heightAnchor constraintEqualToAnchor:track.heightAnchor]]];
    return footer;
}
-(void)apply:(const char*)cmd value:(int)n{
    if(!strcmp(cmd,"restore") || !strcmp(cmd,"defaults") || !strcmp(cmd,"disable"))startDeadline=0;
    feedback=config_edit(cmd,n,online?status.session:0)?@"Change failed. Check the range and installation permissions.":@"Preference saved.";
    [self refresh];
}
-(void)startOwner{
    if(request_start())feedback=@"Unable to save the controller start request.";
    else {startDeadline=monotime()+20;feedback=@"Starting background management…";}
}
-(void)resumeChanged:(UISwitch*)sw{
    NSUserDefaults *p=[NSUserDefaults standardUserDefaults];
    [p setInteger:boot_time() forKey:@"lastBoot"];
    [p setBool:sw.on forKey:@"restoreAfterBoot"];
}
-(void)toggle:(UISwitch*)sw{
    [[NSUserDefaults standardUserDefaults] setInteger:boot_time() forKey:@"lastBoot"];
    if(sw.on && !online){[self startOwner];[self refresh];}
    else [self apply:sw.on?"enable":"disable" value:0];
}
-(void)tableView:(UITableView*)t didSelectRowAtIndexPath:(NSIndexPath*)ip{
    if(ip.section==3){[self apply:ip.row?"defaults":"restore" value:0];return;}
    if(ip.section!=2 || !ip.row || ip.row==4)return;
    NSInteger i=ip.row;
    NSString *title=@[@"",@"Resume charging at (%)",@"Stop charging at (%)",@"Interval (1–120 seconds)"][i];
    UIAlertController *a=[UIAlertController alertControllerWithTitle:title message:nil preferredStyle:UIAlertControllerStyleAlert];
    [a addTextFieldWithConfigurationHandler:^(UITextField *f){f.keyboardType=UIKeyboardTypeNumberPad;f.text=[NSString stringWithFormat:@"%d",i==1?cfg.low:i==2?cfg.high:cfg.interval];}];
    [a addAction:[UIAlertAction actionWithTitle:@"Cancel" style:UIAlertActionStyleCancel handler:nil]];
    [a addAction:[UIAlertAction actionWithTitle:@"Save" style:UIAlertActionStyleDefault handler:^(UIAlertAction *action){
        (void)action; NSString *v=a.textFields.firstObject.text;
        if(!v.length || v.length>3 || [v rangeOfCharacterFromSet:[[NSCharacterSet decimalDigitCharacterSet] invertedSet]].location!=NSNotFound){feedback=@"Enter a whole number.";[self refresh];return;}
        [self apply:i==1?"low":i==2?"high":"interval" value:v.intValue];
    }]];
    [self presentViewController:a animated:YES completion:nil];
}
@end
@interface App : UIResponder <UIApplicationDelegate>
@property(nonatomic,strong) UIWindow *window;
@end
@implementation App
-(BOOL)application:(UIApplication*)app didFinishLaunchingWithOptions:(NSDictionary*)options{
    self.window=[[UIWindow alloc]initWithFrame:[UIScreen mainScreen].bounds];
    self.window.rootViewController=[[UINavigationController alloc]initWithRootViewController:[[Panel alloc]initWithStyle:UITableViewStyleGrouped]];
    [self.window makeKeyAndVisible];return YES;
}
@end
int main(int argc,char **argv){@autoreleasepool{return UIApplicationMain(argc,argv,nil,NSStringFromClass([App class]));}}
