import type { LucideIcon } from "lucide-react"
import { Autocomplete } from "@base-ui/react/autocomplete"
import { cn } from "cn"
import { LayersIcon, PlusIcon, RadioIcon, SearchIcon, SettingsIcon } from "lucide-react"
import { useMemo, useRef, useState } from "react"

import type { Launcher } from "@/app-state"
import { dialogPanel } from "@/components/controls"
import { KeyCap } from "@/components/sheet"
import { Dialog, DialogContent, DialogTitle } from "@/components/ui/dialog"
import { savedServers } from "@/lib/home-servers.ts"
import { jumpItems } from "@/lib/jump.ts"
import type { JumpItem, JumpSection, JumpTarget } from "@/lib/jump.ts"
import { commandKey, isMac, launchKeys } from "@/lib/shortcuts.ts"
import { useStore } from "@/lib/use-store"

const icons = {
  Servers: RadioIcon,
  Loadouts: LayersIcon,
  Settings: SettingsIcon,
  Actions: PlusIcon,
} satisfies Record<JumpSection, LucideIcon>

/* Jump to: one field over the page. The first result is chosen while the player types, so Return is enough. */
export function JumpPalette({
  launcher,
  onClose,
  onGo,
}: {
  launcher: Launcher
  onClose: () => void
  onGo: (target: JumpTarget) => void
}) {
  const [typed, setTyped] = useState("")
  const chosen = useRef<JumpItem | undefined>(undefined)
  const { refreshing, rows } = useStore(launcher.servers)
  const { loadouts } = useStore(launcher.page)
  const mac = isMac(navigator.platform)
  const items = useMemo(
    () =>
      jumpItems(
        {
          servers: [...launcher.servers.list.servers.values()],
          recent: savedServers(launcher.servers, "recent"),
          loadouts,
          refreshing,
          launchKeys: launchKeys(mac),
        },
        typed
      ),
    [launcher, loadouts, mac, refreshing, rows, typed]
  )
  const sections = [...new Set(items.map(({ section }) => section))].map((value) => ({
    value,
    items: items.filter(({ section }) => section === value),
  }))
  const go = (item: JumpItem) => {
    onClose()
    onGo(item.target)
  }
  return (
    <Dialog
      open
      onOpenChange={(open) => {
        if (!open) {
          onClose()
        }
      }}
    >
      <DialogContent
        showCloseButton={false}
        className={cn(
          dialogPanel,
          "glass jump-top z-60 flex w-160 translate-y-0 flex-col gap-0.5 rounded-window bg-glass p-2"
        )}
      >
        <DialogTitle className="sr-only">Jump to</DialogTitle>
        <Autocomplete.Root
          inline
          open
          items={sections}
          mode="none"
          autoHighlight="always"
          value={typed}
          onValueChange={setTyped}
          itemToStringValue={(item: JumpItem) => item.title}
          onItemHighlighted={(item) => {
            chosen.current = item
          }}
        >
          <div className="mbe-1.5 flex h-12 items-center gap-2.5 border-be border-separator px-3.5">
            <SearchIcon aria-hidden className="size-4.5 text-muted-foreground" />
            <Autocomplete.Input
              autoFocus
              placeholder="Servers, loadouts, settings and actions"
              aria-label="Jump to"
              className="min-w-0 flex-1 border-0 bg-transparent text-subhead text-foreground outline-none placeholder:text-tertiary focus-visible:outline-none"
              onKeyDown={(event) => {
                const command = mac ? event.metaKey : event.ctrlKey
                if (event.key !== "Enter" || !command || chosen.current?.target.kind !== "server") {
                  return
                }
                event.preventDefault()
                go(chosen.current)
              }}
            />
            <KeyCap>esc</KeyCap>
          </div>
          <Autocomplete.Empty className="px-3 text-control text-muted-foreground empty:hidden">
            {typed.trim() && (
              <span className="block py-5 text-center">
                Nothing matches “{typed.trim()}”. Try a server, map, loadout or setting name.
              </span>
            )}
          </Autocomplete.Empty>
          <Autocomplete.List aria-label="Results" className="jump-list flex flex-col gap-0.5 overflow-y-auto">
            {(section: (typeof sections)[number]) => (
              <Autocomplete.Group key={section.value} items={section.items} className="flex flex-col gap-0.5">
                <Autocomplete.GroupLabel className="px-3 pbs-2 pbe-1 text-caption font-semibold text-tertiary">
                  {section.value}
                </Autocomplete.GroupLabel>
                <Autocomplete.Collection>
                  {(item: JumpItem) => {
                    const Icon = icons[item.section]
                    return (
                      <Autocomplete.Item
                        key={item.id}
                        value={item}
                        onClick={() => go(item)}
                        className="group/jump flex h-10 cursor-pointer items-center gap-3 rounded-well border border-transparent px-3 text-sm outline-none data-highlighted:border-selection-stroke data-highlighted:bg-selection data-highlighted:row-tones"
                      >
                        <Icon aria-hidden className="size-4.25 shrink-0 text-chip-icon" />
                        <span className="truncate font-semibold">{item.title}</span>
                        <span className="truncate text-control text-muted-foreground">{item.detail}</span>
                        <span
                          className={cn(
                            "ms-auto shrink-0 text-xs text-muted-foreground",
                            item.target.kind === "server" && "invisible group-data-highlighted/jump:visible"
                          )}
                        >
                          {item.key}
                        </span>
                      </Autocomplete.Item>
                    )
                  }}
                </Autocomplete.Collection>
              </Autocomplete.Group>
            )}
          </Autocomplete.List>
        </Autocomplete.Root>
        <div className="mbs-1.5 flex flex-wrap text-xs text-chip-text items-center gap-3.5 border-bs border-separator px-3 pbs-2.5 pbe-1.5">
          <span className="flex items-center gap-1.25">
            <KeyCap>↑</KeyCap>
            <KeyCap>↓</KeyCap>to move
          </span>
          <span className="flex items-center gap-1.25">
            <KeyCap>↩</KeyCap>to open
          </span>
          <span className="flex items-center gap-1.25">
            <KeyCap>{mac ? "⌘↩" : `${commandKey(mac)} ↩`}</KeyCap>to join a server
          </span>
        </div>
      </DialogContent>
    </Dialog>
  )
}
