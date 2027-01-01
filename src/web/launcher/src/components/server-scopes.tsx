import type { Ref } from "react"

export type ServerScope = "servers" | "favorites" | "recent" | "hosting"

const scopes: ReadonlyArray<{ id: ServerScope; label: string }> = [
  { id: "servers", label: "All" },
  { id: "favorites", label: "Favorites" },
  { id: "recent", label: "Recent" },
  { id: "hosting", label: "Hosting" },
]

/* The switch at the start of every Servers page: the lists, and the servers the player hosts. */
export function ServerScopes({
  current,
  currentRef,
}: {
  current: ServerScope | null
  currentRef?: Ref<HTMLAnchorElement>
}) {
  return (
    <nav aria-label="Which servers" className="glass flex h-11 items-center gap-0.5 rounded-capsule px-1">
      {scopes.map((scope) => (
        <a
          key={scope.id}
          ref={current === scope.id ? currentRef : undefined}
          href={"#" + scope.id}
          aria-current={current === scope.id ? "page" : undefined}
          className="flex h-9 items-center rounded-capsule px-4.5 text-control max-lg:px-3 font-semibold text-muted-foreground no-underline outline-none hover:text-heading focus-visible:outline-3 focus-visible:outline-solid focus-visible:outline-offset-1 focus-visible:outline-ring/75 aria-[current=page]:bg-button-hover aria-[current=page]:text-heading aria-[current=page]:shadow-highlight"
        >
          {scope.label}
        </a>
      ))}
    </nav>
  )
}
