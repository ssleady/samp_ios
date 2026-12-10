import Foundation
import SwiftUI

struct ChatEntry: Identifiable {
    let id = UUID()
    let text: String
    let color: Color
}

final class SampViewModel: NSObject, ObservableObject, SampBridgeDelegate {
    @Published var host: String = "127.0.0.1"
    @Published var portText: String = "7777"
    @Published var nickname: String = "iOS_Player"
    @Published var password: String = ""

    @Published var connectionState: SampConnectionState = .disconnected
    @Published var statusText: String = "Отключён"
    @Published var serverInfo: SampServerInfoObjC?
    @Published var chatLines: [ChatEntry] = []
    @Published var activeDialog: SampDialogObjC?

    private let bridge = SampBridge()

    override init() {
        super.init()
        bridge.delegate = self
    }

    private var parsedPort: UInt16 {
        UInt16(portText.trimmingCharacters(in: .whitespacesAndNewlines)) ?? 7777
    }

    func queryServer() {
        bridge.queryHost(host.trimmingCharacters(in: .whitespacesAndNewlines), port: parsedPort)
    }

    func toggleConnection() {
        if connectionState == .connected || connectionState == .connecting {
            bridge.disconnect()
        } else {
            bridge.connect(
                toHost: host.trimmingCharacters(in: .whitespacesAndNewlines),
                port: parsedPort,
                nickname: nickname.trimmingCharacters(in: .whitespacesAndNewlines),
                password: password
            )
        }
    }

    func sendChat(_ text: String) {
        let trimmed = text.trimmingCharacters(in: .whitespacesAndNewlines)
        guard !trimmed.isEmpty else { return }
        bridge.sendChat(trimmed)
    }

    func respondDialog(button: UInt8, listItem: Int = 0, inputText: String = "") {
        guard let dlg = activeDialog else { return }
        bridge.sendDialogResponse(dlg.dialogId, button: button, listItem: listItem, inputText: inputText)
        activeDialog = nil
    }

    // MARK: - SampBridgeDelegate

    func sampDidChange(_ state: SampConnectionState, reason: String) {
        connectionState = state
        switch state {
        case .disconnected:
            statusText = reason.isEmpty ? "Отключён" : reason
        case .querying:
            statusText = "Опрос сервера..."
        case .connecting:
            statusText = reason.isEmpty ? "Подключение..." : reason
        case .connected:
            statusText = "Подключён"
        case .error:
            statusText = reason.isEmpty ? "Ошибка" : reason
        @unknown default:
            statusText = "Неизвестно"
        }
    }

    func sampDidReceiveLog(_ line: String) {
        chatLines.append(ChatEntry(text: "[SYS] \(line)", color: .gray))
    }

    func sampDidReceiveChat(_ text: String, rgba: UInt32) {
        let r = Double((rgba >> 24) & 0xFF) / 255.0
        let g = Double((rgba >> 16) & 0xFF) / 255.0
        let b = Double((rgba >> 8) & 0xFF) / 255.0
        let color = Color(red: r, green: g, blue: b)
        chatLines.append(ChatEntry(text: text, color: color))
    }

    func sampDidReceiveServerInfo(_ info: SampServerInfoObjC) {
        serverInfo = info
    }

    func sampDidReceiveDialog(_ dialog: SampDialogObjC) {
        activeDialog = dialog
    }
}
