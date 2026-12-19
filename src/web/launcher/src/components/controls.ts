/*
  The boards' look for the registry's components (components/ui/dialog, input, switch, tabs, toggle-group), given as
  classes where they are used so the fetched files stay as they came. Radii go through the tokens' variables
  (rounded-(--radius-…)) because the class merger only replaces Tailwind's own radius names.
*/

/* A dialog panel: a plain block, 14 px text at the page's line height, no ring (the callers draw edge and shadow). */
export const dialogPanel = "gap-0 p-0 text-[14px] ring-0 sm:max-w-none"
export const dialogTitle = "m-0 leading-[inherit] text-heading"
export const dialogText = "m-0 text-[13px] leading-[1.45] text-pretty"
export const dialogFooter = "m-0 flex-row items-center justify-end rounded-none border-0 bg-transparent p-0 pt-0.5 sm:justify-end"

/* A text field: 28 px with the field radius, or a 36 px capsule where it stands next to capsule buttons. */
const inputBase =
  "min-w-0 bg-field py-0 text-[13px] text-foreground placeholder:text-tertiary md:text-[13px] dark:bg-field disabled:bg-field disabled:opacity-45 dark:disabled:bg-field"
export const fieldInput = `${inputBase} h-7 rounded-(--radius-field) px-3`
export const capsuleInput = `${inputBase} h-9 rounded-full px-4`

/* Yes or no is a switch, 40 by 24, with no written On or Off. */
export const switchLook =
  "cursor-pointer data-[size=default]:h-6 data-[size=default]:w-10 data-unchecked:bg-track dark:data-unchecked:bg-track data-disabled:opacity-45"

/* A segmented control: one choice of a few. The chosen segment is neutral, never gold. */
export const segmentGroup = "inline-flex h-7 shrink-0 items-stretch gap-0 rounded-full border border-input bg-muted p-0.5"
export const segmentItem =
  "h-auto min-w-0 cursor-pointer rounded-full px-3.5 text-xs font-semibold text-muted-foreground hover:bg-transparent hover:text-muted-foreground aria-pressed:bg-button-hover aria-pressed:text-heading aria-pressed:shadow-[inset_0_1px_0_var(--glass-highlight)]"

/* Settings' pane switcher: icon over label, as a Mac settings window lays its toolbar. */
export const paneList = "h-auto gap-0.5 rounded-none bg-transparent p-0 group-data-horizontal/tabs:h-auto"
export const paneTab =
  "h-auto w-21 flex-none cursor-pointer flex-col gap-1 rounded-(--radius-well) border-0 px-0 pt-[7px] pb-1.5 text-[11px] text-muted-foreground dark:text-muted-foreground hover:bg-hover data-active:bg-button data-active:text-brand dark:data-active:bg-button dark:data-active:text-brand group-data-[variant=default]/tabs-list:data-active:shadow-[inset_0_1px_0_var(--glass-highlight)] [&_svg:not([class*='size-'])]:size-5"
/* A pane: its text at the page's 14 px and line height. */
export const paneContent = "flex flex-col gap-5 text-[14px]"

/* A system sheet (Connect to an address, the downloads list): flat sheet colour, 20 px corners, a hairline edge.
   It sits below the top of the page rather than in the middle, as the boards draw it. */
export const sheetPanel =
  "flex w-[520px] flex-col gap-4 rounded-[20px] border border-(--system-sheet-edge) bg-(--system-sheet) p-[22px] shadow-[0_22px_60px_var(--glass-shadow)] [--tertiary:var(--on-system-sheet-tertiary)]"
export const sheetHead = "flex items-start gap-3.5"
export const sheetSymbol = "flex size-11 shrink-0 items-center justify-center rounded-well bg-selection text-brand [&_svg]:size-[22px]"
/* Buttons on a sheet are flat: no glow, the gold one a plain mix of its two golds. */
export const sheetButton = "shadow-none"
export const sheetProminent = "bg-none bg-[color-mix(in_srgb,var(--prominent-top)_50%,var(--prominent-bottom))] shadow-none"
