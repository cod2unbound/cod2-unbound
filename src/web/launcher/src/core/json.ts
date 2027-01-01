import { utf8Text } from "./bytes.ts"

export type JsonValue = null | boolean | number | string | ReadonlyArray<JsonValue> | JsonObject
export interface JsonObject {
  readonly [key: string]: JsonValue
}

/** Parsed JSON whose shape is still unknown. Throws SyntaxError. */
export function parseJson(input: Uint8Array | string): JsonValue {
  const text = typeof input === "string" ? input : utf8Text(input)
  return JSON.parse(text) as JsonValue
}

export const isObject = (value: JsonValue | undefined): value is JsonObject =>
  typeof value === "object" && value !== null && !Array.isArray(value)

/** A member that the text itself has, never one from the object prototype. */
export const member = (value: JsonValue | undefined, name: string): JsonValue | undefined =>
  isObject(value) && Object.hasOwn(value, name) ? value[name] : undefined

export function sameJson(left: JsonValue | undefined, right: JsonValue | undefined): boolean {
  if (left === right) {
    return true
  }
  if (Array.isArray(left) && Array.isArray(right)) {
    return (
      left.length === right.length &&
      left.every((value: JsonValue, index) => sameJson(value, right[index] as JsonValue))
    )
  }
  if (!isObject(left) || !isObject(right)) {
    return false
  }
  const names = Object.keys(left)
  return (
    names.length === Object.keys(right).length &&
    names.every((name) => sameJson(left[name], member(right, name)))
  )
}
