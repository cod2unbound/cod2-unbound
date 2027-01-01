import { utf8Text } from "./bytes.ts"

export type JsonValue = null | boolean | number | string | ReadonlyArray<JsonValue> | JsonObject
export interface JsonObject {
  readonly [key: string]: JsonValue
}

// With no reviver, the native parser returns only JSON values. Keep that contract
// here so callers have to check the shape before using a particular field.
const parseText: (source: string) => JsonValue = JSON.parse

export const isJsonArray = (value: JsonValue | undefined): value is ReadonlyArray<JsonValue> =>
  Array.isArray(value)

/** Parsed JSON whose shape is still unknown. Throws SyntaxError. */
export function parseJson(input: Uint8Array | string): JsonValue {
  const text = typeof input === "string" ? input : utf8Text(input)
  return parseText(text)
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
  if (isJsonArray(left) && isJsonArray(right)) {
    return (
      left.length === right.length && left.every((value: JsonValue, index) => sameJson(value, right[index]))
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
