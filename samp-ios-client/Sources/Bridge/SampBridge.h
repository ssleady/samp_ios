#import <Foundation/Foundation.h>

NS_ASSUME_NONNULL_BEGIN

typedef NS_ENUM(NSInteger, SampConnectionState) {
    SampConnectionStateDisconnected = 0,
    SampConnectionStateQuerying,
    SampConnectionStateConnecting,
    SampConnectionStateConnected,
    SampConnectionStateError
};

@interface SampServerInfoObjC : NSObject
@property (nonatomic, assign) BOOL reachable;
@property (nonatomic, assign) BOOL passworded;
@property (nonatomic, assign) NSInteger players;
@property (nonatomic, assign) NSInteger maxPlayers;
@property (nonatomic, assign) NSInteger pingMs;
@property (nonatomic, copy) NSString *hostname;
@property (nonatomic, copy) NSString *gamemode;
@property (nonatomic, copy) NSString *language;
@end

@interface SampDialogObjC : NSObject
@property (nonatomic, assign) NSInteger dialogId;
@property (nonatomic, assign) NSInteger style;
@property (nonatomic, copy) NSString *title;
@property (nonatomic, copy) NSString *button1;
@property (nonatomic, copy) NSString *button2;
@property (nonatomic, copy) NSString *info;
@end

@protocol SampBridgeDelegate <NSObject>
- (void)sampDidChangeState:(SampConnectionState)state reason:(NSString *)reason NS_SWIFT_NAME(sampDidChange(_:reason:));
- (void)sampDidReceiveLog:(NSString *)line;
- (void)sampDidReceiveChat:(NSString *)text rgba:(uint32_t)rgba;
- (void)sampDidReceiveServerInfo:(SampServerInfoObjC *)info;
- (void)sampDidReceiveDialog:(SampDialogObjC *)dialog;
@end

@interface SampBridge : NSObject
@property (nonatomic, weak, nullable) id<SampBridgeDelegate> delegate;

- (void)queryHost:(NSString *)host port:(uint16_t)port;
- (void)connectToHost:(NSString *)host port:(uint16_t)port nickname:(NSString *)nickname password:(NSString *)password;
- (void)disconnect;
- (void)sendChat:(NSString *)text;
- (void)sendDialogResponse:(NSInteger)dialogId button:(uint8_t)button listItem:(NSInteger)listItem inputText:(NSString *)inputText;
@end

NS_ASSUME_NONNULL_END
