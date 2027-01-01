import { cn } from "cn"
import { FolderIcon, LayersIcon, PlusIcon, TriangleAlertIcon } from "lucide-react"
import { useRef, useState } from "react"

import { useConfirm } from "@/components/confirm"
import {
  dialogFooter,
  dialogPanel,
  dialogText,
  dialogTitle,
  fieldInput,
  sheetButton,
  sheetHead,
  sheetPanel,
  sheetProminent,
  sheetSymbol,
  sheetTop,
  switchLook,
} from "@/components/controls"
import { FolderWord } from "@/components/folder-word"
import { Problem, WideRow } from "@/components/hosting-rows"
import type { SettingsProps } from "@/components/hosting-rows"
import { Banner, Group, Row, Section } from "@/components/parts"
import { Badge } from "@/components/ui/badge"
import { Button, buttonVariants } from "@/components/ui/button"
import {
  Dialog,
  DialogClose,
  DialogContent,
  DialogDescription,
  DialogFooter,
  DialogTitle,
} from "@/components/ui/dialog"
import {
  DropdownMenu,
  DropdownMenuContent,
  DropdownMenuItem,
  DropdownMenuTrigger,
} from "@/components/ui/dropdown-menu"
import { Input } from "@/components/ui/input"
import { Switch } from "@/components/ui/switch"
import {
  checkDownloadAddress,
  contentSummary,
  downloadAddressDetail,
  downloadsLine,
  fileSize,
  hostedFileBadge,
  hostedFileDetail,
  hostedFileId,
  hostedFileTitle,
} from "@/core/hosted-content"
import type { HostedServer } from "@/core/hosted-server"
import type { Hosting } from "@/lib/hosting"
import { folderFieldSource, folderSource, mapSources } from "@/lib/hosting-files"
import type { HostingSource } from "@/lib/hosting-files"
import { browserRate } from "@/lib/hosting-list"
import { saveFile } from "@/lib/save-file"
import { useStore } from "@/lib/use-store"

/* The maps and mods of one server: what was added, each with Remove, and Add… for more. */
export function FilesSheet({
  hosting,
  server,
  open,
  onClose,
}: {
  hosting: Hosting
  server: HostedServer
  open: boolean
  onClose: () => void
}) {
  const state = useStore(hosting)
  const confirm = useConfirm()
  const content = hosting.content(server.id)
  const none = !content.length
  const busy = state.copying || hosting.running()?.id === server.id
  const add = (sources: ReadonlyArray<HostingSource>) =>
    void hosting.addFiles(sources, ({ title, message }) =>
      confirm({ title, body: message, action: "Replace", keep: "Keep Current" })
    )
  return (
    <Dialog
      open={open}
      onOpenChange={(next) => {
        if (!next && !state.copying) {
          onClose()
        }
      }}
    >
      <DialogContent showCloseButton={false} className={cn(dialogPanel, sheetPanel, sheetTop, "w-150")}>
        <div className={sheetHead}>
          <span className={sheetSymbol}>
            <LayersIcon aria-hidden />
          </span>
          <div className="flex min-w-0 flex-col gap-1">
            <DialogTitle className={cn(dialogTitle, "text-subhead font-panel")}>
              Maps and mods on this server
            </DialogTitle>
            <DialogDescription className={cn(dialogText, "wrap-anywhere")}>
              Players need these files to join “{server.name || "My Server"}”. Add .iwd map files, or a mod
              folder with .iwd files in it.
            </DialogDescription>
          </div>
        </div>
        {state.filesProblem && (
          <Banner tone="bad" role="alert" icon={<TriangleAlertIcon aria-hidden />}>
            <span className="font-semibold wrap-anywhere">{state.filesProblem.title}</span>
            <br />
            <span className="text-muted-foreground">{state.filesProblem.detail}</span>
          </Banner>
        )}
        {none ? (
          <div className="flex flex-col items-center gap-2 rounded-crate border border-input bg-muted px-5 py-7.5 text-center">
            <LayersIcon aria-hidden className="size-7 text-tertiary" strokeWidth={1.3} />
            <span className="text-sm font-semibold text-heading">No maps or mods yet</span>
            <span className="t-help max-w-95">
              This server plays the stock maps. Add a map pack or a mod and its maps appear in Add Map.
            </span>
          </div>
        ) : (
          <Group
            inGlass
            role="list"
            aria-label="Maps and mods on this server"
            className="max-h-80 shrink-0 overflow-y-auto"
          >
            {content.map((file) => (
              <Row
                key={hostedFileId(file)}
                role="listitem"
                tight
                icon={file.kind === "mod" ? <FolderIcon aria-hidden /> : <LayersIcon aria-hidden />}
                title={
                  <span className="flex min-w-0 items-center gap-2">
                    <span className="truncate">{hostedFileTitle(file)}</span>
                    <Badge>{hostedFileBadge(file)}</Badge>
                  </span>
                }
                detail={hostedFileDetail(file)}
              >
                <span className="t-help whitespace-nowrap tabular-nums">{fileSize(file.bytes)}</span>
                <Button
                  size="sm"
                  aria-label={`Remove ${hostedFileTitle(file)}`}
                  disabled={busy}
                  onClick={() => void hosting.removeFile(file)}
                >
                  Remove
                </Button>
              </Row>
            ))}
          </Group>
        )}
        <span className="t-help px-1.5" role="status">
          {state.copying
            ? "Copying…"
            : `${none ? "" : contentSummary(content).replace(" · ", ", ") + ". "}Added files are copied into this browser, for this server only. Your own files are never changed.`}
        </span>
        <FolderWord className="px-1.5" lead="For a mod folder, your browser may say “upload”." />
        <DialogFooter className={dialogFooter}>
          <AddFiles hosting={hosting} prominent={none} onAdd={add} />
          <DialogClose
            render={
              <Button
                size="md"
                variant={none ? undefined : "prominent"}
                className={none ? sheetButton : sheetProminent}
                disabled={state.copying}
              />
            }
          >
            Done
          </DialogClose>
        </DialogFooter>
      </DialogContent>
    </Dialog>
  )
}

/* Add…: archives with maps, or a mod's folder. A browser has a picker for each. */
function AddFiles({
  hosting,
  prominent,
  onAdd,
}: {
  hosting: Hosting
  prominent: boolean
  onAdd: (sources: ReadonlyArray<HostingSource>) => void
}) {
  const { copying } = useStore(hosting)
  const files = useRef<HTMLInputElement>(null),
    folder = useRef<HTMLInputElement>(null)
  const chooseFolder = async () => {
    if (!Cod2Fs.hasFsAccess()) {
      return folder.current?.click()
    }
    try {
      onAdd([folderSource(await Cod2Fs.pickDirectory())])
    } catch {
      /* Closed without a choice. */
    }
  }
  return (
    <>
      <input
        ref={files}
        type="file"
        hidden
        multiple
        aria-label="Map files"
        onChange={(event) => {
          const input = event.currentTarget
          onAdd(mapSources(input.files ?? []))
          // The same file can be chosen again after a problem.
          input.value = ""
        }}
      />
      <input
        ref={folder}
        type="file"
        hidden
        multiple
        aria-label="Mod folder"
        {...{ webkitdirectory: "" }}
        onChange={(event) => {
          const input = event.currentTarget
          const source = folderFieldSource(input.files ?? [])
          input.value = ""
          if (source) {
            onAdd([source])
          }
        }}
      />
      <DropdownMenu>
        <DropdownMenuTrigger
          disabled={copying}
          className={cn(
            buttonVariants({ size: "md", variant: prominent ? "prominent" : undefined }),
            "me-auto",
            prominent ? sheetProminent : sheetButton
          )}
        >
          <PlusIcon aria-hidden />
          Add…
        </DropdownMenuTrigger>
        <DropdownMenuContent align="start">
          <DropdownMenuItem onClick={() => files.current?.click()}>Map Files…</DropdownMenuItem>
          <DropdownMenuItem onClick={() => void chooseFolder()}>Mod Folder…</DropdownMenuItem>
        </DropdownMenuContent>
      </DropdownMenu>
    </>
  )
}

/* How players without the server's files get them. Under zPAM's rules the web address is zPAM's own. */
export function PlayerDownloads({ hosting, server, update }: SettingsProps) {
  const [packing, setPacking] = useState(false)
  const content = hosting.content(server.id)
  const { problem } = checkDownloadAddress(server.downloadAddress)
  if (!content.length) {
    return null
  }
  const download = async () => {
    setPacking(true)
    const found = await hosting.downloadFiles(server.id, true)
    setPacking(false)
    if (found) {
      saveFile(found)
    }
  }
  return (
    <Section heading="h2" title="Player downloads">
      <Group>
        <WideRow
          title="Let players download these files"
          detail={downloadsLine(server, content, browserRate)}
        >
          <Switch
            className={switchLook}
            aria-label="Let players download these files"
            checked={server.allowDownload}
            onCheckedChange={(allowDownload) => update({ allowDownload })}
          />
        </WideRow>
        {server.rules !== "zpam" && (
          <WideRow
            title="Web address for faster downloads"
            dimmed={!server.allowDownload}
            detail={
              <span className="flex flex-col gap-1.5">
                <Input
                  className={cn(fieldInput, "w-full", problem && "border-negative")}
                  value={server.downloadAddress}
                  placeholder="https://"
                  maxLength={256}
                  disabled={!server.allowDownload}
                  onChange={(event) => update({ downloadAddress: event.target.value })}
                  aria-label="Web address for faster downloads"
                  aria-invalid={!!problem || undefined}
                  inputMode="url"
                  autoComplete="off"
                  spellCheck={false}
                />
                {problem ? <Problem>{problem}</Problem> : downloadAddressDetail(server, content, browserRate)}
              </span>
            }
          >
            <a
              className={buttonVariants({ size: "sm" })}
              href="https://github.com/cod2unbound/cod2-unbound/blob/main/docs/server.md#custom-maps-and-mods"
              target="_blank"
              rel="noopener noreferrer"
            >
              How To
            </a>
          </WideRow>
        )}
      </Group>
      <Button
        variant="quiet"
        className="mbs-1 h-auto px-1.5 font-normal"
        disabled={packing}
        onClick={() => void download()}
      >
        {packing ? "Preparing the files…" : "Download These Files"}
      </Button>
    </Section>
  )
}
