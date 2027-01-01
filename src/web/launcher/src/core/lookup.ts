/** Match only declared entries. Browser input can also spell an inherited property name. */
export function hasKey<Table extends object>(table: Table, key: PropertyKey): key is keyof Table {
  return Object.hasOwn(table, key)
}

export function lookup<Table extends object>(table: Table, key: PropertyKey): Table[keyof Table] | undefined {
  return hasKey(table, key) ? table[key] : undefined
}
