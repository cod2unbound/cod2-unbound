import { cn } from "cn"
import { createContext, useCallback, useContext, useRef, useState } from "react"
import type * as React from "react"

import { Mark } from "@/components/parts"
import { Button } from "@/components/ui/button"
import { dialogPanel, dialogText, dialogTitle } from "@/components/controls"
import { Dialog, DialogClose, DialogContent, DialogDescription, DialogTitle } from "@/components/ui/dialog"

type Ask = { title: string; body: string; action: string; danger?: boolean }
const ConfirmContext = createContext<(ask: Ask) => Promise<boolean>>(async () => false)

/* A short question before something that cannot be undone, as a Mac alert: the app mark, the question, and the two
   buttons side by side with Cancel on the left. A browser has no Trash, so removing here deletes for good. */
export function ConfirmProvider({ children }: { children: React.ReactNode }) {
  const [ask, setAsk] = useState<Ask | null>(null)
  const answer = useRef<(value: boolean) => void>(() => {})
  const confirm = useCallback((next: Ask) => {
    setAsk(next)
    return new Promise<boolean>(resolve => {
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
    <Dialog open={!!ask} onOpenChange={open => { if (!open) close(false) }}>
      <DialogContent
        showCloseButton={false}
        role="alertdialog"
        className={cn(
          dialogPanel,
          "glass bg-glass top-[230px] z-[60] flex w-[300px] translate-y-0 flex-col items-center gap-2 rounded-(--radius-window) px-[18px] pt-[22px] pb-4 text-center"
        )}
      >
        <Mark size={56} />
        <DialogTitle className={cn(dialogTitle, "pt-1.5 text-sm font-bold")}>{ask?.title}</DialogTitle>
        <DialogDescription className={cn(dialogText, "pb-2 text-xs leading-[1.4]")}>{ask?.body}</DialogDescription>
        <div className="flex w-full gap-2">
          <DialogClose render={<Button className="h-8 flex-1" autoFocus={ask?.danger} />}>Cancel</DialogClose>
          <Button className="h-8 flex-1" variant={ask?.danger ? "danger" : "prominent"} onClick={() => close(true)} autoFocus={!ask?.danger}>
            {ask?.action}
          </Button>
        </div>
      </DialogContent>
    </Dialog>
  )
}

export const useConfirm = () => useContext(ConfirmContext)
