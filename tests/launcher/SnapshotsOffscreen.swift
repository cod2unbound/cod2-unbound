import AppKit
import SwiftUI

// `--offscreen`: the same screens without a window on the desktop, for a look while somebody uses
// the Mac. The window is never ordered in, so there is no system glass, focus or toolbar here; the
// other modes stay the proof for those. A sheet or the Filters popover is drawn in a window of its own.

extension Snapshots {
    @MainActor static func offscreen(_ names: Set<String>, output: URL) async -> Bool {
        var complete = true
        for dark in [true, false] {
            for screen in screens where names.contains(screen) {
                let model = LauncherModel(snapshot: true)
                model.preview(screen)
                let sheet = model.sheet, filters = model.serverFiltersPresented
                model.sheet = nil; model.serverFiltersPresented = false
                let name = "\(screen)-\(dark ? "dark" : "light")"
                func picture(_ view: some View, _ suffix: String, size: NSSize?) async {
                    let palette = dark ? Palette.dark : Palette.light
                    let host = NSHostingView(rootView: view.environment(\.usesGlass, false).environment(\.colorScheme, dark ? .dark : .light)
                        .environment(\.palette, palette).background(palette.panel).background(palette.ground))
                    let window = NSWindow(contentRect: NSRect(origin: .zero, size: size ?? host.fittingSize), styleMask: [.borderless], backing: .buffered, defer: true)
                    window.isReleasedWhenClosed = false
                    window.appearance = NSAppearance(named: dark ? .darkAqua : .aqua)
                    window.contentView = host
                    host.layoutSubtreeIfNeeded()
                    try? await Task.sleep(for: .milliseconds(700))
                    if window.isVisible { print("FAIL: \(name) opened a window"); complete = false }
                    guard let rep = NSBitmapImageRep(bitmapDataPlanes: nil, pixelsWide: Int(host.bounds.width) * 2, pixelsHigh: Int(host.bounds.height) * 2,
                                                     bitsPerSample: 8, samplesPerPixel: 4, hasAlpha: true, isPlanar: false, colorSpaceName: .deviceRGB,
                                                     bytesPerRow: 0, bitsPerPixel: 0) else { complete = false; return }
                    rep.size = host.bounds.size
                    host.cacheDisplay(in: host.bounds, to: rep)
                    do { try rep.representation(using: .png, properties: [:])?.write(to: output.appendingPathComponent(name + suffix + ".png")) }
                    catch { print("FAIL: \(name): \(error)"); complete = false }
                }
                await picture(root(model, dark: dark, glass: false, screen: screen), "", size: size(of: surface(for: screen)))
                if let sheet { await picture(AppSheetView(model: model, sheet: sheet), "-sheet", size: nil) }
                if filters { await picture(ServerFiltersPopover(model: model), "-filters", size: nil) }
            }
        }
        return complete
    }
}
