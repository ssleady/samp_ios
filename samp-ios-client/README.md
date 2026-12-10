# SAMP iOS Client (Network + SwiftUI)

Минимальный нативный сетевой клиент SA-MP / open.mp для iOS на **C++17 + Objective-C++ + SwiftUI** с автосборкой `.ipa` через GitHub Actions (без необходимости иметь Mac).

## Что уже реализовано
- **SA-MP Query (`SampQuery`)**: проверка доступности сервера, пинг, название, режим, онлайн/максимум игроков (`'i'` и `'p'` пакеты).
- **Сетевое ядро (`SampClient` + `BitStream`)**: UDP-сокет, шифрование/дешифрование дейтаграмм SA-MP, handshake (`ID_OPEN_CONNECTION_REQUEST` -> `ID_CONNECTION_REQUEST` -> `RPC_ClientJoin`), чат (`RPC_Chat`, `RPC_ClientMessage`), команды (`RPC_ServerCommand`), диалоги (`RPC_ShowDialog`, `RPC_DialogResponse`).
- **iOS UI (`SwiftUI`)**: ввод IP, порта, ника, пароля; консоль чата и логов; отправка сообщений/команд; модальное окно для серверных диалогов.

## Как собрать `.ipa` с Windows
1. Создайте новый репозиторий на GitHub и загрузите туда содержимое этой папки (`samp-ios-client`).
2. Перейдите во вкладку **Actions** вашего репозитория -> выберите **Build iOS IPA** (запустится автоматически при пуше в `main`/`master` или вручную кнопкой **Run workflow**).
3. После завершения сборки скачайте артефакт **`SampIOSClient-ipa`** — внутри будет неподписанный `SampIOSClient.ipa`.
4. Установите `SampIOSClient.ipa` на iPhone через **Sideloadly**, **AltStore** или **TrollStore**.
