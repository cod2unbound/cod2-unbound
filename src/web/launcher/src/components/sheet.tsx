import { cn } from "cn"
import type * as React from "react"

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
} from "@/components/controls"
import { Button } from "@/components/ui/button"
import {
  Dialog,
  DialogContent,
  DialogDescription,
  DialogFooter,
  DialogOverlay,
  DialogPortal,
  DialogTitle,
} from "@/components/ui/dialog"

/* A sheet over the page: a symbol, a title with a sentence, the content, and its buttons at the end. It opens near the
   top of the page and scrolls when the window is too short for it. */
export function Sheet({
  open,
  onClose,
  closable = true,
  overDialog = false,
  icon,
  iconClass,
  title,
  text,
  className,
  children,
  footer,
}: {
  open: boolean
  onClose: () => void
  closable?: boolean
  /** Opened from inside Settings, which has to go dark too. */
  overDialog?: boolean
  icon: React.ReactNode
  iconClass?: string
  title: string
  text?: React.ReactNode
  className?: string
  children?: React.ReactNode
  footer?: React.ReactNode
}) {
  return (
    <Dialog
      open={open}
      onOpenChange={(next) => {
        if (!next && closable) {
          onClose()
        }
      }}
    >
      {overDialog && (
        <DialogPortal>
          <DialogOverlay forceRender className="z-54" />
        </DialogPortal>
      )}
      <DialogContent
        showCloseButton={false}
        className={cn(dialogPanel, sheetPanel, "sheet-top z-55 translate-y-0 overflow-y-auto", className)}
      >
        <div className={sheetHead}>
          <span className={cn(sheetSymbol, iconClass)}>{icon}</span>
          <div className="flex flex-col gap-1">
            <DialogTitle className={cn(dialogTitle, "text-subhead font-panel")}>{title}</DialogTitle>
            {text && <DialogDescription className={dialogText}>{text}</DialogDescription>}
          </div>
        </div>
        {children}
        {footer && <DialogFooter className={dialogFooter}>{footer}</DialogFooter>}
      </DialogContent>
    </Dialog>
  )
}

type SheetButtonProps = React.ComponentProps<typeof Button>
export function SheetButton({ className, variant, ...props }: SheetButtonProps) {
  return (
    <Button
      size="md"
      variant={variant}
      className={cn(variant === "prominent" ? sheetProminent : sheetButton, className)}
      {...props}
    />
  )
}

/** One key as it is printed on the keyboard. */
export function KeyCap({ children }: { children: React.ReactNode }) {
  return (
    <kbd className="inline-flex h-5.5 min-w-5.5 items-center justify-center rounded-key border border-button-stroke bg-button px-1.5 font-sans text-xs font-semibold text-chip-text">
      {children}
    </kbd>
  )
}
