#import "SampBridge.h"
#include "../Core/SampClient.hpp"

@implementation SampServerInfoObjC
@end

@implementation SampDialogObjC
@end

@interface SampBridge () {
    samp::SampClient _client;
}
@end

@implementation SampBridge

- (instancetype)init {
    self = [super init];
    if (self) {
        __weak typeof(self) weakSelf = self;

        _client.setStateCallback([weakSelf](samp::ConnectionState state, const std::string &reason) {
            NSString *nsReason = [NSString stringWithUTF8String:reason.c_str()] ?: @"";
            SampConnectionState objcState = static_cast<SampConnectionState>(state);
            dispatch_async(dispatch_get_main_queue(), ^{
                [weakSelf.delegate sampDidChangeState:objcState reason:nsReason];
            });
        });

        _client.setLogCallback([weakSelf](const std::string &line) {
            NSString *nsLine = [NSString stringWithUTF8String:line.c_str()] ?: @"";
            dispatch_async(dispatch_get_main_queue(), ^{
                [weakSelf.delegate sampDidReceiveLog:nsLine];
            });
        });

        _client.setChatCallback([weakSelf](const samp::ChatLine &chat) {
            NSString *nsText = [NSString stringWithUTF8String:chat.text.c_str()] ?: @"";
            uint32_t rgba = chat.rgba;
            dispatch_async(dispatch_get_main_queue(), ^{
                [weakSelf.delegate sampDidReceiveChat:nsText rgba:rgba];
            });
        });

        _client.setServerInfoCallback([weakSelf](const samp::ServerInfo &info) {
            SampServerInfoObjC *obj = [[SampServerInfoObjC alloc] init];
            obj.reachable = info.reachable;
            obj.passworded = info.passworded;
            obj.players = info.players;
            obj.maxPlayers = info.maxPlayers;
            obj.pingMs = info.pingMs;
            obj.hostname = [NSString stringWithUTF8String:info.hostname.c_str()] ?: @"";
            obj.gamemode = [NSString stringWithUTF8String:info.gamemode.c_str()] ?: @"";
            obj.language = [NSString stringWithUTF8String:info.language.c_str()] ?: @"";
            dispatch_async(dispatch_get_main_queue(), ^{
                [weakSelf.delegate sampDidReceiveServerInfo:obj];
            });
        });

        _client.setDialogCallback([weakSelf](const samp::DialogData &dlg) {
            SampDialogObjC *obj = [[SampDialogObjC alloc] init];
            obj.dialogId = dlg.id;
            obj.style = dlg.style;
            obj.title = [NSString stringWithUTF8String:dlg.title.c_str()] ?: @"";
            obj.button1 = [NSString stringWithUTF8String:dlg.button1.c_str()] ?: @"OK";
            obj.button2 = [NSString stringWithUTF8String:dlg.button2.c_str()] ?: @"";
            obj.info = [NSString stringWithUTF8String:dlg.info.c_str()] ?: @"";
            dispatch_async(dispatch_get_main_queue(), ^{
                [weakSelf.delegate sampDidReceiveDialog:obj];
            });
        });
    }
    return self;
}

- (void)queryHost:(NSString *)host port:(uint16_t)port {
    _client.queryAsync(host.UTF8String ?: "", port);
}

- (void)connectToHost:(NSString *)host port:(uint16_t)port nickname:(NSString *)nickname password:(NSString *)password {
    _client.connect(host.UTF8String ?: "", port, nickname.UTF8String ?: "Player", password.UTF8String ?: "");
}

- (void)disconnect {
    _client.disconnect();
}

- (void)sendChat:(NSString *)text {
    _client.sendChat(text.UTF8String ?: "");
}

- (void)sendDialogResponse:(NSInteger)dialogId button:(uint8_t)button listItem:(NSInteger)listItem inputText:(NSString *)inputText {
    _client.sendDialogResponse(static_cast<int16_t>(dialogId), button, static_cast<int16_t>(listItem), inputText.UTF8String ?: "");
}

@end
