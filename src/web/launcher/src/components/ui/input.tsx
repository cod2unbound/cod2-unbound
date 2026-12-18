import { Input as InputPrimitive } from "@base-ui/react/input"
import { cn } from "cn"

/* A text field. `capsule` is the full-width rounded field a naming step uses. */
function Input({ className, capsule = false, ...props }: InputPrimitive.Props & { capsule?: boolean }) {
  return (
    <InputPrimitive
      data-slot="input"
      className={cn(
        "block min-w-0 border border-input bg-field text-[13px] text-foreground outline-none placeholder:text-tertiary focus-visible:outline-3 focus-visible:outline-offset-2 focus-visible:outline-ring/75 aria-invalid:border-negative disabled:opacity-45",
        // The design's own radius names are not known to the class merger, so only one radius is ever given.
        capsule ? "h-9 rounded-capsule px-4" : "h-7 rounded-field px-3",
        className
      )}
      {...props}
    />
  )
}

export { Input }
