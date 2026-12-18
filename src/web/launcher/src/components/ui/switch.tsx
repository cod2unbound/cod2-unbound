import { Switch as SwitchPrimitive } from "@base-ui/react/switch"
import { cn } from "cn"

/* Yes or no is always a switch, with no written On or Off. */
function Switch({ className, ...props }: SwitchPrimitive.Root.Props) {
  return (
    <SwitchPrimitive.Root
      data-slot="switch"
      className={cn(
        "relative inline-flex h-6 w-10 shrink-0 cursor-pointer items-center rounded-full bg-track p-0.5 transition-colors duration-200 outline-none focus-visible:outline-3 focus-visible:outline-offset-2 focus-visible:outline-ring/75 data-checked:bg-primary data-disabled:pointer-events-none data-disabled:opacity-45",
        className
      )}
      {...props}
    >
      <SwitchPrimitive.Thumb
        data-slot="switch-thumb"
        className="block size-5 rounded-full bg-knob shadow-[0_1px_3px_rgb(0_0_0/0.35)] transition-transform duration-200 data-checked:translate-x-4"
      />
    </SwitchPrimitive.Root>
  )
}

export { Switch }
