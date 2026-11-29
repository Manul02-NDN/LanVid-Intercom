import SwiftUI

@main
struct LanVidIntercomApp: App {
    @StateObject private var engine = IntercomClientEngine()

    var body: some Scene {
        WindowGroup {
            MainIntercomView(engine: engine)
                .preferredColorScheme(engine.themeMode == .dark ? .dark : .light)
                .onOpenURL { url in
                    engine.handleIncomingUrl(url)
                }
        }
    }
}
