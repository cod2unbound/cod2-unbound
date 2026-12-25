import SwiftUI
import AppKit

// Owner: ship-servers. The details panel beside the list (Servers board): the map art, map and mode,
// the name, the address with Copy, four facts, the ready check, the roster, and at the bottom, always
// visible, Join (“Join Anyway” when the ready check says the loadout needs a change) with the star.

struct ServerDetailsPanel: View {
    @ObservedObject var model: LauncherModel
    var server: GameServer?
    var image: NSImage?
    var compact = false
    @StateObject private var check = ServerReadyCheckModel()
    @Environment(\.palette) private var palette
    private let radius: CGFloat = 26, inset: CGFloat = 14
    var body: some View {
        VStack(spacing: 12) {
            if let server {
                ScrollView {
                    Group {
                        if server.hasReply { content(server) }
                        else { withoutReply(server) }
                    }
                    .padding(.bottom, 8)
                }
                .scrollIndicators(.automatic)
                .mask(VStack(spacing: 0) { Color.black; LinearGradient(colors: [.black, .clear], startPoint: .top, endPoint: .bottom).frame(height: 24) })
                .id(server.address)
                actions(server)
            } else {
                Spacer(minLength: 0)
                VStack(spacing: 12) {
                    Image(systemName: "dot.radiowaves.left.and.right").font(.system(size: 30, weight: .light)).foregroundStyle(palette.tertiary)
                        .accessibilityHidden(true)
                    Text("Select a server to see its map, rules and who’s playing.").font(.system(size: 13)).foregroundStyle(palette.secondary)
                        .multilineTextAlignment(.center).fixedSize(horizontal: false, vertical: true)
                }
                .padding(.horizontal, 24)
                .frame(maxWidth: .infinity)
                .accessibilityElement(children: .combine)
                .accessibilityAddTraits(.isStaticText)
                Spacer(minLength: 0)
            }
        }
        .padding(inset)
        .frame(maxHeight: .infinity, alignment: .top)
        .contentSurface(RoundedRectangle(cornerRadius: radius, style: .continuous))
        .accessibilityElement(children: .contain)
        .accessibilityLabel("Server details")
    }

    @ViewBuilder private func content(_ server: GameServer) -> some View {
        let facts = ServerFacts(server)
        let artRadius = Concentric.radius(in: radius, inset: inset)
        VStack(alignment: .leading, spacing: 12) {
            ZStack {
                MapArtFrame(map: server.map, image: image, size: .fill)
                LinearGradient(stops: [.init(color: .clear, location: 0.55), .init(color: .black.opacity(0.5), location: 1)], startPoint: .top, endPoint: .bottom)
            }
            .frame(height: compact ? 104 : 150)
            .clipShape(RoundedRectangle(cornerRadius: artRadius, style: .continuous))
            .shapeAudit(.inset, .rounded(artRadius), "details art")
            .accessibilityHidden(true)
            header(server, caption: "\(MapCatalog.displayName(server.map)) · \(GameModes.long(server.gametype))")
            Grid(alignment: .leading, horizontalSpacing: 8, verticalSpacing: 8) {
                GridRow { fact("Version", ServerVersion.label(server)); fact("Mod", server.mod.isEmpty ? "None" : server.mod) }
                GridRow { fact("Access", facts.access) }
            }
            .padding(.horizontal, 6)
            // Include the download hint when the server advertises that it sends files.
            if let line = HostingCustom.serverLine(mod: server.mod, map: server.map, allowsDownload: server.allowsDownload) {
                Label(line, systemImage: "arrow.down.to.line").font(.system(size: 12)).foregroundStyle(palette.secondary)
                    .fixedSize(horizontal: false, vertical: true).padding(.horizontal, 6)
            }
            if server.punkbuster { punkbuster } else {
                ReadyCheckCard(model: model, studio: model.studio, connection: model.serverConnection, check: check, server: server)
                    // The card holds its own controls; they don't reach into the panel's corners.
                    .shapeAudit(.container, .rounded(0), "ready-check group")
            }
            Rectangle().fill(palette.separator).frame(height: 1).padding(.horizontal, 6)
            roster(server)
        }
    }

    /// In place of the ready check: no loadout gets the player into this server.
    private var punkbuster: some View {
        HStack(alignment: .top, spacing: 8) {
            Image(systemName: "shield").font(.system(size: 14)).foregroundStyle(palette.secondary).accessibilityHidden(true)
            VStack(alignment: .leading, spacing: 3) {
                Text("Needs PunkBuster").font(.system(size: 13, weight: .semibold)).foregroundStyle(palette.heading)
                Text("This server lets nobody in without it, and CoD2 Unbound doesn’t include it.").font(.system(size: 12)).foregroundStyle(palette.secondary)
                    .fixedSize(horizontal: false, vertical: true)
            }
        }
        .padding(.vertical, 12).padding(.horizontal, 14)
        .frame(maxWidth: .infinity, alignment: .leading)
        .background(palette.well, in: RoundedRectangle(cornerRadius: 16, style: .continuous))
        .overlay(RoundedRectangle(cornerRadius: 16, style: .continuous).strokeBorder(palette.wellStroke, lineWidth: 1))
        .accessibilityElement(children: .combine)
    }

    /// A saved server without a reply: what is known of it, why the rest is missing, and how to ask again.
    private func withoutReply(_ server: GameServer) -> some View {
        VStack(alignment: .leading, spacing: 12) {
            ServerPlate(size: .fill, radius: Concentric.radius(in: radius, inset: inset)).frame(height: compact ? 104 : 150)
            header(server, caption: model.savedServerStatus(server))
            if let help = model.savedServerHelp(server) {
                Text(help).font(.system(size: 13)).foregroundStyle(palette.secondary)
                    .fixedSize(horizontal: false, vertical: true).padding(.horizontal, 6)
            }
            Button { model.refreshServer(server) } label: { Label("Refresh This Server", systemImage: "arrow.clockwise") }
                .glassAction().controlSize(.large).padding(.horizontal, 6)
        }
        .frame(maxWidth: .infinity, alignment: .leading)
    }

    private func header(_ server: GameServer, caption: String?) -> some View {
        // Without a name the address is the title, with Copy beside it, and isn't repeated below.
        let nameless = !server.hasReply && QuakeColors.plain(server.name) == server.address
        return VStack(alignment: .leading, spacing: 6) {
            if let caption { Eyebrow(text: caption, size: 12, tracking: 0.28) }
            HStack(spacing: 4) {
                QuakeName(name: server.name).font(.system(size: 20, weight: .bold)).lineLimit(2).accessibilityAddTraits(.isHeader)
                if nameless { CopyAddressButton { model.copyServer(server) } }
            }
            if !nameless {
                HStack(spacing: 4) {
                    // AppKit's selectable text loops answering VoiceOver for a relabelled view.
                    Text(server.address).font(.typewriter(13)).foregroundStyle(palette.address)
                        .accessibilityLabel("Address \(server.address)")
                    CopyAddressButton { model.copyServer(server) }
                }
            }
        }
        .padding(.horizontal, 6)
    }

    private func roster(_ server: GameServer) -> some View {
        VStack(alignment: .leading, spacing: 8) {
            HStack(alignment: .firstTextBaseline) {
                GroupLabel("Roster · \(server.playerCount) of \(server.maxPlayers)", header: false)
                Spacer()
                Text("Score · Ping").font(.system(size: 11)).foregroundStyle(palette.tertiary)
            }
            .accessibilityElement(children: .combine)
            .accessibilityLabel("Roster, \(server.playerCount) of \(server.maxPlayers) players")
            .accessibilityAddTraits(.isHeader)
            VStack(spacing: 2) {
                ForEach(server.players) { player in
                    HStack(spacing: 10) {
                        QuakeName(name: player.name).font(.system(size: 13)).lineLimit(1).frame(maxWidth: .infinity, alignment: .leading)
                        Text("\(player.score)").font(.system(size: 13, weight: .semibold)).foregroundStyle(palette.text).frame(width: 34, alignment: .trailing)
                        Text("\(player.ping) ms").font(.system(size: 13)).foregroundStyle(palette.tertiary).frame(width: 52, alignment: .trailing)
                    }
                    .monospacedDigit()
                    .frame(height: 26)
                    .accessibilityElement(children: .ignore)
                    .accessibilityLabel("\(QuakeColors.plain(player.name)), score \(player.score), \(player.ping) milliseconds")
                    .accessibilityAddTraits(.isStaticText)
                }
                if server.players.isEmpty {
                    Text(server.playerCount == 0 ? "Nobody is playing right now." : "This server didn’t list its players.")
                        .font(.system(size: 13)).foregroundStyle(palette.tertiary).frame(maxWidth: .infinity, alignment: .leading).padding(.vertical, 4)
                }
            }
        }
        .padding(.horizontal, 6)
    }

    private func actions(_ server: GameServer) -> some View {
        let favorite = model.isFavorite(server.address)
        let presentation = check.presentation(model, loadout: "")
        let unfixed = server.hasReply && !server.punkbuster && check.address == server.address && presentation.kind == .needsChange && model.serverConnection.overrides.isEmpty
        return GlassContainer(spacing: 8) {
            HStack(spacing: 8) {
                let join = Button { model.connect(server) } label: {
                    Label(unfixed ? "Join Anyway" : ReadyCheckCard.joinTitle(model, server), systemImage: "play.fill").frame(maxWidth: .infinity)
                }
                // Not the gold action where joining leads nowhere.
                Group { if server.punkbuster { join.glassAction() } else { join.prominentAction() } }.actionControlSize()
                .disabled(!model.canNavigate)
                .accessibilityLabel(unfixed ? "Join \(QuakeColors.plain(server.name)) anyway" :
                    ReadyCheckCard.joinTitle(model, server, nameServer: true))
                .help(unfixed ? "Join with your loadout as it is. The server may correct or refuse it." : "Join this server (Return in the list, or double-click a row)")
                Button { model.toggleFavorite(server) } label: {
                    Image(systemName: favorite ? "star.fill" : "star").font(.system(size: 15)).foregroundStyle(palette.accent).frame(width: 16, height: 16)
                }
                .glassAction(circle: true).actionControlSize()
                .accessibilityLabel(favorite ? "Remove from favorites" : "Add to favorites")
                .help(favorite ? "Remove from Favorites (⌘D)" : "Add to Favorites (⌘D)")
            }
        }
        // 26 from the panel's bottom edge, its corner radius, so the capsules don't sit in its corners.
        .padding(.horizontal, 6)
        .padding(.bottom, 12)
    }

    private func fact(_ label: String, _ value: String) -> some View {
        VStack(alignment: .leading, spacing: 3) {
            Text(label).font(.system(size: 11)).foregroundStyle(palette.tertiary)
            Text(value).font(.system(size: 13, weight: .semibold)).foregroundStyle(palette.text).lineLimit(1)
        }
        .frame(maxWidth: .infinity, alignment: .leading)
        .accessibilityElement(children: .combine)
        .accessibilityAddTraits(.isStaticText)
    }
}

/// The small copy button after the address; it shows a tick for a moment after copying.
private struct CopyAddressButton: View {
    var copy: () -> Void
    @State private var copied = false
    @Environment(\.palette) private var palette
    var body: some View {
        Button {
            copy(); copied = true
            Task { try? await Task.sleep(for: .seconds(1.5)); copied = false }
        } label: {
            Image(systemName: copied ? "checkmark" : "doc.on.doc").font(.system(size: 12, weight: .medium))
                .foregroundStyle(copied ? palette.positive : palette.secondary)
                .frame(width: 24, height: 24).contentShape(Rectangle())
        }
        .buttonStyle(.plain)
        .accessibilityLabel(copied ? "Address copied" : "Copy address")
        .help("Copy address (⇧⌘C)")
    }
}
