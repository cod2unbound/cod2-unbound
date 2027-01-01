import { isHtmlElement } from "@/lib/targets.ts"
import { Popover } from "@base-ui/react/popover"
import { cn } from "cn"
import { PlusIcon, XIcon } from "lucide-react"
import { useEffect, useId, useRef, useState } from "react"

import { Scene, Section } from "@/components/parts"
import { Button } from "@/components/ui/button"
import { customMaps, hostedMapName } from "@/core/hosted-content"
import type { HostedServer } from "@/core/hosted-server"
import { hostedMaps, stockMap } from "@/core/hosted-server"
import { mapRegion, mapScenery } from "@/core/maps"
import type { Hosting } from "@/lib/hosting"

const picture = "aspect-4/3 w-full overflow-hidden rounded-control border border-border"
const tag = "absolute flex items-center justify-center bg-art-tag text-art-tag-text"

/* A drawing stands in for the map's loading screen. */
function MapPicture({ map, className }: { map: string; className?: string }) {
  const scenery = mapScenery(map)
  return (
    <span className={cn("block", picture, className)}>
      <Scene kind={scenery === "europe" ? "village" : scenery} />
    </span>
  )
}

const region = (map: string) =>
  (mapRegion(map) ?? "").toLowerCase().replaceAll(/\b\w/g, (letter) => letter.toUpperCase())

/* The rotation as pictures in order: drag one, or move the focused one with the arrow keys. */
export function Rotation({ hosting, server }: { hosting: Hosting; server: HostedServer }) {
  const [dragged, setDragged] = useState<string | null>(null)
  const [over, setOver] = useState<number | null>(null)
  const [moved, setMoved] = useState("")
  const list = useRef<HTMLDivElement>(null)
  const refocus = useRef(false)
  const keys = useId()
  const content = hosting.content(server.id)
  const custom = customMaps(server, content)
  const left = hostedMaps.filter((map) => !server.maps.includes(map))
  const leftCustom = custom.filter(({ map }) => !server.maps.includes(map))
  const title = (map: string) => hostedMapName(content, map)

  // Moving a tile takes it out of the page for a moment, and its focus with it.
  useEffect(() => {
    if (!refocus.current) {
      return
    }
    refocus.current = false
    const place = server.maps.indexOf(moved)
    list.current?.querySelectorAll<HTMLElement>("[data-map]")[place]?.focus()
  }, [moved, server.maps])

  function move(map: string, place: number, keyboard = false) {
    if (hosting.moveMap(map, place) === null) {
      return
    }
    refocus.current = keyboard
    setMoved(map)
  }

  return (
    <Section heading="h2" title="Maps, in order" foot="Drag to reorder. The server starts on the first map.">
      <span id={keys} className="sr-only">
        Use the Left and Right arrow keys to move this map.
      </span>
      <span role="status" className="sr-only">
        {moved && server.maps.includes(moved)
          ? `${title(moved)} is map ${server.maps.indexOf(moved) + 1} of ${server.maps.length}`
          : ""}
      </span>
      <div className="rounded-panel border border-border bg-card p-3">
        <div className="grid grid-cols-4 gap-x-2.5 gap-y-3 @md:grid-cols-6">
          {/* The tile that adds a map stands in the same grid, but is no map of the list. */}
          <div ref={list} role="list" aria-label="Maps, in order" className="contents">
            {server.maps.map((map, index) => {
              const name = title(map)
              const own = !hostedMaps.includes(stockMap(map.toLowerCase()))
              return (
                <div
                  key={map}
                  data-map={map}
                  role="listitem"
                  tabIndex={0}
                  aria-label={`${name}${own ? ", custom map" : ""}, map ${index + 1}${index === 0 ? ", the server starts here" : ""}`}
                  aria-describedby={keys}
                  draggable
                  onDragStart={(event) => {
                    event.dataTransfer.effectAllowed = "move"
                    event.dataTransfer.setData("text/plain", name)
                    setDragged(map)
                  }}
                  onDragEnd={() => {
                    setDragged(null)
                    setOver(null)
                  }}
                  onDragOver={(event) => {
                    if (dragged === null) {
                      return
                    }
                    event.preventDefault()
                    setOver(index)
                  }}
                  onDrop={(event) => {
                    if (dragged === null) {
                      return
                    }
                    event.preventDefault()
                    move(dragged, index)
                  }}
                  onKeyDown={(event) => {
                    if (
                      event.target !== event.currentTarget ||
                      event.altKey ||
                      event.ctrlKey ||
                      event.metaKey ||
                      event.shiftKey
                    ) {
                      return
                    }
                    const step = { ArrowLeft: -1, ArrowRight: 1 }[event.key]
                    if (step === undefined) {
                      return
                    }
                    event.preventDefault()
                    move(map, index + step, true)
                  }}
                  className={cn(
                    "relative flex min-w-0 cursor-grab flex-col gap-1.5 rounded-control outline-none focus-visible:outline-3 focus-visible:outline-solid focus-visible:outline-offset-2 focus-visible:outline-ring/75",
                    dragged === map && "opacity-45",
                    dragged !== null &&
                      dragged !== map &&
                      over === index &&
                      "outline-3 outline-offset-2 outline-ring/75 outline-solid"
                  )}
                >
                  <MapPicture map={map} />
                  <span
                    aria-hidden
                    className={cn(
                      tag,
                      "inset-bs-1.5 inset-s-1.5 h-5 min-w-5 rounded-key px-1.25 font-stencil text-control font-extrabold"
                    )}
                  >
                    {index + 1}
                  </span>
                  <button
                    type="button"
                    aria-label={`Remove ${name}`}
                    title={server.maps.length > 1 ? undefined : "A server needs at least one map"}
                    disabled={server.maps.length < 2}
                    onClick={() => hosting.removeMap(map)}
                    className={cn(
                      tag,
                      "inset-e-1.25 inset-bs-1.25 size-5.5 cursor-pointer rounded-full border border-art-tag-edge outline-none focus-visible:outline-3 focus-visible:outline-solid focus-visible:outline-offset-1 focus-visible:outline-ring/75 disabled:cursor-default disabled:opacity-40"
                    )}
                  >
                    <XIcon aria-hidden className="size-2.5" strokeWidth={2.8} />
                  </button>
                  {own && (
                    <span
                      aria-hidden
                      className={cn(
                        tag,
                        "inset-be-7 inset-s-1.5 h-4.5 rounded-key px-1.5 text-caption font-semibold"
                      )}
                    >
                      Custom
                    </span>
                  )}
                  <span className="truncate text-xs font-semibold text-foreground">{name}</span>
                </div>
              )
            })}
          </div>
          <Popover.Root>
            <Popover.Trigger
              disabled={!left.length && !leftCustom.length}
              aria-label="Add Map. Shows the maps that aren’t in the rotation yet"
              className="flex min-w-0 cursor-pointer flex-col gap-1.5 rounded-control text-start text-brand outline-none focus-visible:outline-3 focus-visible:outline-solid focus-visible:outline-offset-2 focus-visible:outline-ring/75 disabled:cursor-default disabled:opacity-45"
            >
              <span className="flex aspect-4/3 w-full items-center justify-center rounded-control border border-dashed border-selection-stroke">
                <PlusIcon aria-hidden className="size-4.5" />
              </span>
              <span className="truncate text-xs font-semibold">Add Map</span>
            </Popover.Trigger>
            <Popover.Portal>
              <Popover.Positioner className="isolate z-50" side="left" sideOffset={10} collisionPadding={16}>
                <Popover.Popup className="glass bg-glass-solid flex max-h-(--available-height) w-123 max-w-(--available-width) flex-col gap-3 rounded-panel p-3.5 text-foreground outline-none">
                  <div className="flex items-baseline justify-between px-1 pbs-0.5">
                    <Popover.Title className="t-panel m-0">Add a map</Popover.Title>
                    <span role="status" className="t-help tabular-nums">
                      {left.length + leftCustom.length
                        ? `${left.length + leftCustom.length} not in the rotation`
                        : "Every map is in the rotation"}
                    </span>
                  </div>
                  <div className="-mx-1 flex min-h-0 flex-col gap-3 overflow-y-auto px-1">
                    {left.length > 0 && (
                      <Picks
                        maps={left.map((map) => ({ map, second: region(map) }))}
                        title={title}
                        add={(map) => hosting.addMap(map)}
                      />
                    )}
                    {leftCustom.length > 0 && (
                      <>
                        <h3 className="t-label m-0 px-1 pbs-0.5">From this server’s custom files</h3>
                        <Picks
                          maps={leftCustom.map(({ map, file }) => ({ map, second: file }))}
                          title={title}
                          add={(map) => hosting.addMap(map)}
                          custom
                        />
                      </>
                    )}
                  </div>
                  <div className="flex items-center justify-between px-1">
                    <span className="t-help">Click a map to add it to the end of the rotation.</span>
                    <Popover.Close render={<Button />}>Done</Popover.Close>
                  </div>
                </Popover.Popup>
              </Popover.Positioner>
            </Popover.Portal>
          </Popover.Root>
        </div>
      </div>
    </Section>
  )
}

function Picks({
  maps,
  title,
  add,
  custom = false,
}: {
  maps: Array<{ map: string; second: string }>
  title: (map: string) => string
  add: (map: string) => void
  custom?: boolean
}) {
  return (
    <div className="grid grid-cols-4 gap-1">
      {maps.map(({ map, second }, index) => (
        <button
          key={map}
          type="button"
          aria-label={
            custom ? `Add ${title(map)}, a custom map from ${second}` : `Add ${title(map)}, ${second}`
          }
          onClick={(event) => {
            // The tile goes away: its neighbour takes the focus, so that several can be added in a row.
            const tiles = event.currentTarget.parentElement?.children
            const next = tiles?.[index + 1] ?? tiles?.[index - 1]
            if (isHtmlElement(next)) {
              next.focus({ preventScroll: true })
            }
            add(map)
          }}
          className="flex min-w-0 cursor-pointer flex-col gap-1.5 rounded-banner border border-transparent p-1.5 text-start outline-none hover:border-selection-stroke hover:bg-selection focus-visible:outline-3 focus-visible:outline-solid focus-visible:outline-ring/75"
        >
          <MapPicture map={map} />
          <span className="flex min-w-0 flex-col gap-px px-0.5">
            <span className="truncate text-xs font-semibold text-foreground">{title(map)}</span>
            <span className="truncate text-caption text-tertiary">{second}</span>
          </span>
        </button>
      ))}
    </div>
  )
}
