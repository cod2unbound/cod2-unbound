import { strict as assert } from "node:assert"
import { test } from "node:test"
import { checkTypes } from "./types.mjs"

void test("rejects explicit any in nested types with its source location", () => {
  assert.throws(() => checkTypes("a.tsx", "// ok\ntype T = Array<any>"), /a.tsx:2:16 has an explicit any/)
  assert.throws(() => checkTypes("a.ts", "type T = "), /a.ts:/)
})

void test("allows comments, strings and identifiers named any", () => {
  checkTypes("b.tsx", 'const any = "any"; // any\nconst view = <p>{any}</p>')
})
