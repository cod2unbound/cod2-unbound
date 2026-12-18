import { Radio as RadioPrimitive } from "@base-ui/react/radio"
import { RadioGroup as RadioGroupPrimitive } from "@base-ui/react/radio-group"
import { cn } from "cn"

/* A segmented control: one choice of a few, as a radio group. The chosen segment is neutral, never gold. */
function Segmented<Value extends string>({
  className,
  options,
  size = "default",
  ...props
}: Omit<RadioGroupPrimitive.Props<Value>, "children"> & {
  options: readonly { value: Value; label: string }[]
  size?: "default" | "lg"
}) {
  return (
    <RadioGroupPrimitive
      data-slot="segmented"
      className={cn(
        "inline-flex h-7 shrink-0 rounded-capsule border border-input bg-muted p-0.5",
        size === "lg" && "h-9",
        className
      )}
      {...props}
    >
      {options.map(option => (
        <RadioPrimitive.Root
          key={option.value}
          value={option.value}
          className={cn(
            "flex cursor-pointer items-center rounded-capsule px-3.5 text-xs font-semibold whitespace-nowrap text-muted-foreground outline-none focus-visible:outline-3 focus-visible:outline-offset-1 focus-visible:outline-ring/75 data-checked:bg-button-hover data-checked:text-heading data-checked:shadow-[inset_0_1px_0_var(--glass-highlight)]",
            size === "lg" && "px-[18px] text-[13px]"
          )}
        >
          {option.label}
        </RadioPrimitive.Root>
      ))}
    </RadioGroupPrimitive>
  )
}

export { Segmented }
