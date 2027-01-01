import { cva } from "class-variance-authority"
import type { VariantProps } from "class-variance-authority"
import { cn } from "cn"
import type { ComponentProps } from "react"

/* A small outlined label: the edition on a server row, a mod name. */
const badgeVariants = cva(
  "inline-flex h-[18px] shrink-0 items-center rounded-key border px-[7px] text-[11px] font-semibold whitespace-nowrap",
  {
    variants: {
      variant: {
        default: "border-track text-muted-foreground",
        accent: "border-selection-stroke text-brand",
        positive: "border-positive/55 text-positive",
        negative: "border-negative text-negative",
      },
    },
    defaultVariants: { variant: "default" },
  }
)

function Badge({
  className,
  variant,
  ...props
}: ComponentProps<"span"> & VariantProps<typeof badgeVariants>) {
  return <span data-slot="badge" className={cn(badgeVariants({ variant }), className)} {...props} />
}

export { Badge, badgeVariants }
