import { cn } from "cn"
import { createContext, useCallback, useContext, useRef, useState } from "react"
import type * as React from "react"

import { Mark } from "@/components/parts"
import { Button } from "@/components/ui/button"
import { dialogPanel, dialogText, dialogTitle } from "@/components/controls"
import { Dialog, DialogClose, DialogContent, DialogDescription, DialogTitle } from "@/components/ui/dialog"

export type Ask = {
  title: string
  body: string
  action: string
  /** The button that changes nothing, when Cancel doesn't say it. */
  keep?: string
  danger?: boolean
  single?: boolean
  focusCancel?: boolean
  /** Puts the buttons under each other, for an action with a long name. */
  stacked?: boolean
  /** Something worth doing first, such as saving what is about to be deleted. The question stays. */
  first?: { label: string; run: () => void }
}
const ConfirmContext = createContext<(ask: Ask) => Promise<boolean>>(async () => false)

/* A short question before something that cannot be undone, as a Mac alert: the app mark, the question, and the two
   buttons side by side with Cancel on the left. A browser has no Trash, so removing here deletes for good. */
export function ConfirmProvider({ children }: { children: React.ReactNode }) {
  const [ask, setAsk] = useState<Ask | null>(null)
  const answer = useRef<(value: boolean) => void>(() => {})
  const confirm = useCallback((next: Ask) => {
    setAsk(next)
    return new Promise<boolean>((resolve) => {
      answer.current = resolve
    })
  }, [])
  const close = (value: boolean) => {
    answer.current(value)
    answer.current = () => {}
    setAsk(null)
  }
  return (
    <ConfirmContext.Provider value={confirm}>
      {children}
      <ConfirmDialog ask={ask} close={close} />
    </ConfirmContext.Provider>
  )
}

export function ConfirmDialog({ ask, close }: { ask: Ask | null; close: (accepted: boolean) => void }) {
  return (
    <Dialog
      open={!!ask}
      onOpenChange={(open) => {
        if (!open) {
          close(false)
        }
      }}
    >
      <DialogContent
        showCloseButton={false}
        role="alertdialog"
        className={cn(
          dialogPanel,
          "glass bg-glass z-60 flex max-h-dialog w-75 flex-col overflow-y-auto items-center gap-2 rounded-(--radius-window) px-4.5 pbs-5.5 pbe-4 text-center"
        )}
      >
        <Mark size={56} />
        <DialogTitle className={cn(dialogTitle, "pbs-1.5 text-sm font-bold wrap-anywhere")}>
          {ask?.title}
        </DialogTitle>
        <DialogDescription className={cn(dialogText, "pbe-2 wrap-anywhere text-xs leading-help")}>
          {ask?.body}
        </DialogDescription>
        <div
          className={cn("flex w-full gap-2", (ask?.first || ask?.stacked) && "flex-col-reverse *:flex-none")}
        >
          {!ask?.single && (
            <DialogClose
              render={<Button className="h-8 flex-1" autoFocus={ask?.danger || ask?.focusCancel} />}
            >
              {ask?.keep ?? "Cancel"}
            </DialogClose>
          )}
          {ask?.first && (
            <Button className="h-8" onClick={ask.first.run}>
              {ask.first.label}
            </Button>
          )}
          <Button
            className="h-8 flex-1"
            variant={ask?.danger ? "danger" : "prominent"}
            onClick={() => close(true)}
            autoFocus={!ask?.danger && !ask?.focusCancel}
          >
            {ask?.action}
          </Button>
        </div>
      </DialogContent>
    </Dialog>
  )
}

export const useConfirm = () => useContext(ConfirmContext)
