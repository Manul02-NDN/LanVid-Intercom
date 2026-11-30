# LanVid Intercom Mobile (iOS & Android)

Окремий мультиплатформений мобільний застосунок інтеркому для **iOS (SwiftUI)** та **Android (Kotlin Jetpack Compose)**, який працює в єдиній системі з десктопним пультом **LanVid Intercom** (macOS / Windows / Linux) по протоколу `LVSP v1`.

## Ключові можливості
- **Мале навантаження на Wi-Fi та висока розбірливість голосу**: Opus VOIP `16 кбіт/с` Wideband (8 кГц), кадри `20 мс`, **In-Band FEC** + **PLC**, опційний **DTX** (`0 кбіт/с` у паузах; за замовчуванням вимкнено заради рівного потоку без «обрізаних» складів), 160 Гц HPF + 2.8 кГц presence EQ та 48 кГц STFT шумодав.
- **Ізольовані групи (до 8 груп)**: повна акустична ізоляція між групами + внутрішньогруповий **Mix-Minus** (без самолуни, один 16 кбіт/с потік на телефон).
- **Автопошук у локальній мережі**: mDNS `_lanvid._udp` + UDP `:5025` broadcast + підключення по QR-коду (`lanvid://intercom?...`) або ручному `IP:5024`.
- **Фонова робота**: iOS `UIBackgroundModes: [audio]` та Android `IntercomForegroundService` (`microphone`).

## Збірка iOS (`mobile/ios/`)
```bash
cd mobile/ios
./scripts/build_core.sh       # збирає build/LanVidCore.xcframework (iPhone + Simulator)
xcodegen generate             # генерує LanVidIntercom.xcodeproj
open LanVidIntercom.xcodeproj # оберіть ваш iPhone та натисніть Run (⌘R)
```

## Збірка Android (`mobile/android/`)
Відкрийте папку `mobile/android` в **Android Studio** (потрібен Android NDK + CMake 3.22+) або зберіть через Gradle:
```bash
cd mobile/android
LANVID_SDK_ROOT=/path/to/lanvid gradle assembleDebug   # Gradle 9.x + JDK 21 (wrapper не включено)
```
