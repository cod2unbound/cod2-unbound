import { Tabs as TabsPrimitive } from "@base-ui/react/tabs"
import { cn } from "cn"

/* Settings' pane switcher: icon over label, as a Mac settings window lays its toolbar. Arrow keys move between them. */
function Tabs({ className, ...props }: TabsPrimitive.Root.Props) {
  return <TabsPrimitive.Root data-slot="tabs" className={cn("flex flex-col", className)} {...props} />
}

function TabsList({ className, ...props }: TabsPrimitive.List.Props) {
  return <TabsPrimitive.List data-slot="tabs-list" className={cn("flex gap-0.5", className)} {...props} />
}

function TabsTrigger({ className, ...props }: TabsPrimitive.Tab.Props) {
  return (
    <TabsPrimitive.Tab
      data-slot="tabs-trigger"
      className={cn(
        "flex w-21 cursor-pointer flex-col items-center gap-1 rounded-well pt-[7px] pb-1.5 text-[11px] font-medium text-muted-foreground outline-none hover:bg-hover focus-visible:outline-3 focus-visible:outline-offset-1 focus-visible:outline-ring/75 data-active:bg-button data-active:text-brand data-active:shadow-[inset_0_1px_0_var(--glass-highlight)] [&_svg]:size-5",
        className
      )}
      {...props}
    />
  )
}

function TabsContent({ className, ...props }: TabsPrimitive.Panel.Props) {
  return <TabsPrimitive.Panel data-slot="tabs-content" className={cn("outline-none", className)} {...props} />
}

export { Tabs, TabsList, TabsTrigger, TabsContent }
