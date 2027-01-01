import { cn } from "cn"
import { FileTextIcon } from "lucide-react"
import { useState } from "react"

import {
  dialogFooter,
  dialogPanel,
  dialogText,
  dialogTitle,
  sheetButton,
  sheetHead,
  sheetPanel,
  sheetProminent,
  sheetSymbol,
  sheetTop,
  switchLook,
} from "@/components/controls"
import { Group, Row, Status } from "@/components/parts"
import { Button } from "@/components/ui/button"
import {
  Dialog,
  DialogClose,
  DialogContent,
  DialogDescription,
  DialogFooter,
  DialogTitle,
} from "@/components/ui/dialog"
import { Switch } from "@/components/ui/switch"
import type { HostedServer } from "@/core/hosted-server"
import { serverConfigName } from "@/core/hosting-config"
import type { Hosting } from "@/lib/hosting"
import { saveFile } from "@/lib/save-file"

/* The files to run a server on another computer, with or without its passwords. They are off each time. */
export function ExportSheet({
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
  return (
    <Dialog
      open={open}
      onOpenChange={(next) => {
        if (!next) {
          onClose()
        }
      }}
    >
      <DialogContent showCloseButton={false} className={cn(dialogPanel, sheetPanel, sheetTop, "w-140")}>
        <Export hosting={hosting} server={server} onClose={onClose} />
      </DialogContent>
    </Dialog>
  )
}

function Export({
  hosting,
  server,
  onClose,
}: {
  hosting: Hosting
  server: HostedServer
  onClose: () => void
}) {
  const [passwords, setPasswords] = useState(false)
  const [matchSettings, setMatchSettings] = useState(true)
  const [writing, setWriting] = useState(false)
  const [problem, setProblem] = useState("")
  const download = async () => {
    setWriting(true)
    setProblem("")
    try {
      saveFile(await hosting.export(server, { passwords, matchSettings }))
      onClose()
    } catch {
      setProblem("Couldn’t save the server files. Try again.")
    } finally {
      setWriting(false)
    }
  }
  const included = <Status>Included</Status>
  return (
    <>
      <div className={sheetHead}>
        <span className={sheetSymbol}>
          <FileTextIcon aria-hidden />
        </span>
        <div className="flex min-w-0 flex-col gap-1">
          <DialogTitle className={cn(dialogTitle, "text-subhead font-panel wrap-anywhere")}>
            Export “{server.name || "My Server"}” for another machine
          </DialogTitle>
          <DialogDescription className={dialogText}>
            Downloads one .zip file with a folder for a Linux or Windows server. Nothing is uploaded.
          </DialogDescription>
        </div>
      </div>
      <Group inGlass className="shrink-0">
        <Row
          tight
          title={serverConfigName}
          detail="Name, rules, maps and limits, with a comment on every line."
        >
          {included}
        </Row>
        <Row
          tight
          title="Start commands"
          detail={`One for Linux, one for Windows, for ${server.engine === "cod2x" ? "CoD2x" : "the original 1.3"}.`}
        >
          {included}
        </Row>
        {server.rules === "zpam" && (
          <Row
            tight
            title="zPAM match settings"
            detail="The match mode and its rules. zPAM’s files are not copied; the read-me links the release to download."
          >
            <Switch
              className={switchLook}
              aria-label="Include zPAM match settings"
              checked={matchSettings}
              onCheckedChange={setMatchSettings}
            />
          </Row>
        )}
        <Row
          tight
          title="Passwords"
          detail={
            passwords
              ? "On, the file holds your passwords. Share it with care."
              : "Off, the file says CHANGE_ME where each password goes."
          }
        >
          <Switch
            className={switchLook}
            aria-label="Include passwords"
            checked={passwords}
            onCheckedChange={setPasswords}
          />
        </Row>
      </Group>
      {problem && (
        <p role="alert" className="t-help text-negative">
          {problem}
        </p>
      )}
      <DialogFooter className={dialogFooter}>
        <span className="me-auto text-xs text-tertiary">Game files are never included.</span>
        <DialogClose render={<Button size="md" className={sheetButton} />}>Cancel</DialogClose>
        <Button
          variant="prominent"
          size="md"
          className={sheetProminent}
          disabled={writing}
          onClick={() => void download()}
        >
          Download
        </Button>
      </DialogFooter>
    </>
  )
}
