import { Button as ButtonPrimitive } from "@base-ui/react/button"
import { cva } from "class-variance-authority"
import type { VariantProps } from "class-variance-authority"
import { cn } from "cn"

/* The launcher's capsule buttons, as the design system draws them: a glass-tinted capsule, the one gold action of a
   view (prominent), a quiet link-like button and a red-lettered one for removing things. Title case always. */
const buttonVariants = cva(
  "group/button inline-flex shrink-0 cursor-pointer items-center justify-center gap-2 rounded-capsule border font-semibold whitespace-nowrap transition-[background-color,border-color,color,filter] duration-150 outline-none select-none focus-visible:outline-3 focus-visible:outline-solid focus-visible:outline-offset-2 focus-visible:outline-ring/75 disabled:pointer-events-none disabled:opacity-40 aria-disabled:pointer-events-none aria-disabled:opacity-40 [&_svg]:pointer-events-none [&_svg]:shrink-0",
  {
    variants: {
      variant: {
        default:
          "border-button-stroke bg-button text-foreground shadow-[inset_0_1px_0_var(--glass-highlight)] hover:bg-button-hover active:bg-press aria-expanded:bg-button-hover",
        prominent:
          "border-prominent-edge bg-linear-to-b from-prominent-top to-prominent-bottom text-prominent-text shadow-[inset_0_1px_0_rgb(255_255_255/0.5),0_10px_26px_var(--prominent-glow)] hover:brightness-106 disabled:border-button-stroke disabled:bg-none disabled:bg-button disabled:text-foreground disabled:shadow-none",
        danger:
          "border-button-stroke bg-button text-negative shadow-[inset_0_1px_0_var(--glass-highlight)] hover:bg-button-hover active:bg-press",
        quiet: "border-transparent bg-transparent px-1.5 text-link shadow-none hover:underline",
        icon: "border-transparent bg-transparent text-chip-icon hover:bg-button",
        // The registry's names, used by its dialog: ghost for a lone symbol, outline for a plain capsule.
        ghost: "border-transparent bg-transparent text-chip-icon hover:bg-button",
        outline:
          "border-button-stroke bg-button text-foreground shadow-[inset_0_1px_0_var(--glass-highlight)] hover:bg-button-hover active:bg-press",
      },
      size: {
        sm: "h-6 px-2.5 text-xs [&_svg:not([class*='size-'])]:size-3",
        default: "h-7 px-3.5 text-[13px] [&_svg:not([class*='size-'])]:size-3",
        md: "h-9 px-[18px] text-[13px] [&_svg:not([class*='size-'])]:size-3.5",
        lg: "h-[54px] gap-2.5 px-7 text-[17px] backdrop-blur-[22px] backdrop-saturate-[1.7] [&_svg:not([class*='size-'])]:size-[17px]",
        icon: "size-9 rounded-full p-0 [&_svg:not([class*='size-'])]:size-4",
        "icon-sm": "size-7 rounded-full p-0 [&_svg:not([class*='size-'])]:size-3.5",
      },
    },
    defaultVariants: { variant: "default", size: "default" },
  }
)

function Button({
  className,
  variant = "default",
  size = "default",
  ...props
}: ButtonPrimitive.Props & VariantProps<typeof buttonVariants>) {
  return (
    <ButtonPrimitive
      data-slot="button"
      className={cn(buttonVariants({ variant, size, className }))}
      {...props}
    />
  )
}

export { Button, buttonVariants }
