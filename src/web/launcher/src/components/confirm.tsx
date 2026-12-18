import { cn } from "cn"
import { TriangleAlertIcon } from "lucide-react"
import { createContext, useCallback, useContext, useRef, useState } from "react"
import type * as React from "react"

import { Button } from "@/components/ui/button"
import { dialogFooter, dialogPanel, dialogText, dialogTitle } from "@/components/controls"
import { Dialog, DialogClose, DialogContent, DialogDescription, DialogFooter, DialogTitle } from "@/components/ui/dialog"

type Ask = { title: string; body: string; action: string; danger?: boolean }
const ConfirmContext = createContext<(ask: Ask) => Promise<boolean>>(async () => false)

/* A short question before something that cannot be undone, laid out as a sheet: the two buttons side by side. */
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
      <Dialog open={!!ask} onOpenChange={open => { if (!open) close(false) }}>
        <DialogContent
          showCloseButton={false}
          className={cn(dialogPanel, "z-[60] flex w-[480px] flex-col gap-4 rounded-(--radius-panel) border border-glass-stroke bg-glass-solid p-[22px] shadow-[0_22px_60px_var(--glass-shadow)]")}
        >
          <div className="flex items-start gap-3.5">
            <span className="flex size-11 shrink-0 items-center justify-center rounded-well bg-selection text-brand">
              <TriangleAlertIcon aria-hidden className="size-5" />
            </span>
            <div className="flex flex-col gap-1.5">
              <DialogTitle className={cn(dialogTitle, "text-[17px] font-[650]")}>{ask?.title}</DialogTitle>
              <DialogDescription className={dialogText}>{ask?.body}</DialogDescription>
            </div>
          </div>
          <DialogFooter className={dialogFooter}>
            <DialogClose render={<Button size="md" />}>Cancel</DialogClose>
            <Button size="md" variant={ask?.danger ? "danger" : "prominent"} onClick={() => close(true)} autoFocus>
              {ask?.action}
            </Button>
          </DialogFooter>
        </DialogContent>
      </Dialog>
    </ConfirmContext.Provider>
  )
}

export const useConfirm = () => useContext(ConfirmContext)
