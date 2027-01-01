import { segmentGroup, segmentItem } from "@/components/controls"
import { ToggleGroup, ToggleGroupItem } from "@/components/ui/toggle-group"

/* One choice of a few, as the registry's toggle group: choosing the chosen segment again keeps it chosen. */
export function Choice<Value extends string>({
  options,
  value,
  onValueChange,
  ...props
}: {
  "aria-label": string
  "aria-describedby"?: string
  options: ReadonlyArray<{ value: Value; label: string; disabled?: boolean }>
  value: Value
  onValueChange: (value: Value) => void
}) {
  return (
    <ToggleGroup
      {...props}
      className={segmentGroup}
      value={[value]}
      onValueChange={(next) => {
        const chosen = options.find((option) => option.value === next[0])
        if (chosen && !chosen.disabled) {
          onValueChange(chosen.value)
        }
      }}
    >
      {options.map((option) => (
        <ToggleGroupItem
          key={option.value}
          value={option.value}
          disabled={option.disabled}
          className={segmentItem}
        >
          {option.label}
        </ToggleGroupItem>
      ))}
    </ToggleGroup>
  )
}
