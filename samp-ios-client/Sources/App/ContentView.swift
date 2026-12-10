import SwiftUI

struct ContentView: View {
    @StateObject private var vm = SampViewModel()
    @State private var chatInput: String = ""
    @State private var dialogInput: String = ""

    var body: some View {
        NavigationView {
            VStack(spacing: 12) {
                connectionCard
                if let info = vm.serverInfo, info.reachable {
                    serverInfoBanner(info)
                }
                chatConsole
                chatInputBar
            }
            .padding()
            .navigationTitle("SAMP iOS Client")
            .navigationBarTitleDisplayMode(.inline)
            .sheet(item: Binding(
                get: { vm.activeDialog.map { DialogBoxItem(dialog: $0) } },
                set: { if $0 == nil { vm.activeDialog = nil } }
            )) { item in
                dialogSheet(item.dialog)
            }
        }
        .navigationViewStyle(StackNavigationViewStyle())
    }

    private var connectionCard: some View {
        VStack(spacing: 8) {
            HStack {
                TextField("IP / домен", text: $vm.host)
                    .textFieldStyle(RoundedBorderTextFieldStyle())
                    .autocapitalization(.none)
                    .disableAutocorrection(true)

                TextField("Порт", text: $vm.portText)
                    .textFieldStyle(RoundedBorderTextFieldStyle())
                    .keyboardType(.numberPad)
                    .frame(width: 76)
            }

            HStack {
                TextField("Никнейм", text: $vm.nickname)
                    .textFieldStyle(RoundedBorderTextFieldStyle())
                    .autocapitalization(.none)
                    .disableAutocorrection(true)

                SecureField("Пароль (если есть)", text: $vm.password)
                    .textFieldStyle(RoundedBorderTextFieldStyle())
            }

            HStack(spacing: 10) {
                Button("Проверить (Query)") {
                    vm.queryServer()
                }
                .buttonStyle(.bordered)

                Button(vm.connectionState == .connected || vm.connectionState == .connecting ? "Отключиться" : "Подключиться") {
                    vm.toggleConnection()
                }
                .buttonStyle(.borderedProminent)
                .tint(vm.connectionState == .connected ? .red : .blue)

                Spacer()
                Text(vm.statusText)
                    .font(.caption)
                    .foregroundColor(.secondary)
                    .lineLimit(1)
            }
        }
        .padding(10)
        .background(Color(.secondarySystemBackground))
        .cornerRadius(10)
    }

    private func serverInfoBanner(_ info: SampServerInfoObjC) -> some View {
        HStack {
            VStack(alignment: .leading, spacing: 2) {
                Text(info.hostname.isEmpty ? "SA-MP Server" : info.hostname)
                    .font(.subheadline).bold()
                    .lineLimit(1)
                Text("\(info.gamemode) • \(info.players)/\(info.maxPlayers) игроков • \(info.pingMs) мс")
                    .font(.caption)
                    .foregroundColor(.secondary)
            }
            Spacer()
        }
        .padding(8)
        .background(Color.green.opacity(0.12))
        .cornerRadius(8)
    }

    private var chatConsole: some View {
        ScrollViewReader { proxy in
            ScrollView {
                LazyVStack(alignment: .leading, spacing: 4) {
                    ForEach(vm.chatLines) { entry in
                        Text(entry.text)
                            .font(.system(size: 13, design: .monospaced))
                            .foregroundColor(entry.color)
                            .id(entry.id)
                    }
                }
                .frame(maxWidth: .infinity, alignment: .leading)
                .padding(8)
            }
            .background(Color.black.opacity(0.9))
            .cornerRadius(10)
            .onChange(of: vm.chatLines.count) { _ in
                if let last = vm.chatLines.last {
                    withAnimation {
                        proxy.scrollTo(last.id, anchor: .bottom)
                    }
                }
            }
        }
    }

    private var chatInputBar: some View {
        HStack {
            TextField("Сообщение или /команда...", text: $chatInput)
                .textFieldStyle(RoundedBorderTextFieldStyle())
                .autocapitalization(.none)
                .disableAutocorrection(true)

            Button("Отправить") {
                vm.sendChat(chatInput)
                chatInput = ""
            }
            .buttonStyle(.borderedProminent)
            .disabled(vm.connectionState != .connected)
        }
    }

    private func dialogSheet(_ dlg: SampDialogObjC) -> some View {
        NavigationView {
            VStack(alignment: .leading, spacing: 12) {
                ScrollView {
                    Text(dlg.info)
                        .font(.body)
                        .frame(maxWidth: .infinity, alignment: .leading)
                }

                if dlg.style == 1 || dlg.style == 3 {
                    TextField("Введите текст...", text: $dialogInput)
                        .textFieldStyle(RoundedBorderTextFieldStyle())
                }

                HStack {
                    if !dlg.button2.isEmpty {
                        Button(dlg.button2) {
                            vm.respondDialog(button: 0, inputText: dialogInput)
                            dialogInput = ""
                        }
                        .buttonStyle(.bordered)
                    }
                    Spacer()
                    Button(dlg.button1.isEmpty ? "OK" : dlg.button1) {
                        vm.respondDialog(button: 1, inputText: dialogInput)
                        dialogInput = ""
                    }
                    .buttonStyle(.borderedProminent)
                }
            }
            .padding()
            .navigationTitle(dlg.title)
            .navigationBarTitleDisplayMode(.inline)
        }
    }
}

private struct DialogBoxItem: Identifiable {
    let dialog: SampDialogObjC
    var id: Int { dialog.dialogId }
}
