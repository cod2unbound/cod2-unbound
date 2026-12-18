import { Progress as ProgressPrimitive } from "@base-ui/react/progress"
import { cn } from "cn"

/* One bar: an 8 px track with the gold fill of the prominent action. */
function Progress({ className, ...props }: ProgressPrimitive.Root.Props) {
  return (
    <ProgressPrimitive.Root data-slot="progress" className={cn("w-full", className)} {...props}>
      <ProgressPrimitive.Track className="block h-2 overflow-hidden rounded-[4px] bg-track">
        <ProgressPrimitive.Indicator className="block h-full rounded-[4px] bg-linear-to-r from-prominent-bottom to-prominent-top transition-[width] duration-300 ease-out" />
      </ProgressPrimitive.Track>
    </ProgressPrimitive.Root>
  )
}

export { Progress }
