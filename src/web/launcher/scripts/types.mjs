// TypeScript accepts explicit any even under strict mode. Use Vite's TS parser
// so comments, user-facing text and identifiers named "any" stay legal.
import { parseSync } from "vite"

export function checkTypes(path, source) {
  if (!/\.[cm]?tsx?$/.test(path)) {
    return
  }
  const { program, errors } = parseSync(path, source)
  if (errors.length) {
    throw Error(path + ": " + errors[0].message)
  }
  function visit(node) {
    if (!node || typeof node !== "object") {
      return
    }
    if (node.type === "TSAnyKeyword") {
      const prefix = source.slice(0, node.start)
      const line = prefix.split("\n").length
      const column = prefix.length - prefix.lastIndexOf("\n")
      throw Error(`${path}:${line}:${column} has an explicit any type. Narrow unknown input before using it.`)
    }
    for (const child of Object.values(node)) {
      visit(child)
    }
  }
  visit(program)
}
