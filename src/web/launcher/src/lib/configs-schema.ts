// A successful HTTP response may still be a stale or damaged catalogue. Check the three
// files before caching any of them, including the fields used only by Check-up or Rules.
import { z } from "zod"
import type { ConfigCatalogData } from "../core/config-catalog.ts"
import type { ConfigRulesData } from "../core/config-rules.ts"
import type { ConfigOptimizerData } from "../core/checkup.ts"

// The page runs without eval.
z.config({ jitless: true })
const text = z.string()
const strings = z.array(text)
const optionalText = text.nullish()
const optionalNumber = z.number().nullish()
const fact = z.object({
  status: z.enum(["literal", "dynamic", "ambiguous"]),
  value: z.json().optional(),
  expression: optionalText,
})
const site = z.object({ name: text, path: text, line: z.number(), mechanism: text })
const setting = z.object({
  sites: z.array(
    site.extend({
      type: text,
      default: fact,
      minimum: fact.nullish(),
      maximum: fact.nullish(),
      enumValues: fact.nullish(),
      flags: optionalNumber,
      flagCandidates: z.array(z.number()).nullish(),
      flagsExpression: optionalText,
    })
  ),
  flags: z.number(),
  flagNames: strings,
  flagsDynamic: z.boolean(),
  serverControlled: z.boolean(),
  editable: z.boolean(),
})
const command = z.object({ sites: z.array(site) })
const entry = z.object({
  name: text,
  title: text,
  summary: text,
  details: text,
  group: text,
  availability: z.enum(["registered", "dispatchOnly", "referenceOnly", "scriptOrMod", "unavailable"]),
  origins: strings,
  cod2x: z.enum(["unchanged", "changed", "added"]),
  sources: strings,
  effectSources: strings.nullish(),
})
export const catalogSchema = z.object({
  schemaVersion: z.number(),
  sourceRevision: text,
  groups: z.array(z.object({ id: text, title: text })),
  settings: z.array(
    entry.extend({
      variants: z.object({ stock: setting.optional(), cod2x: setting.optional() }),
      control: z.object({
        kind: z.enum(["segmented", "slider", "menu", "colour", "text", "number", "vector", "switch"]),
        step: optionalNumber,
        unit: optionalText,
        labels: z.record(text, text).nullish(),
        practicalRange: z.object({ min: z.number(), max: z.number() }).nullish(),
      }),
      guided: z.boolean(),
      menuExposed: z.boolean().nullish(),
      runtimeNotes: strings.nullish(),
    })
  ),
  commands: z.array(
    entry.extend({
      variants: z.object({ stock: command.optional(), cod2x: command.optional() }),
      bindable: z.boolean(),
      menuLabel: optionalText,
    })
  ),
}) satisfies z.ZodType<ConfigCatalogData>

const sources = z.array(
  z.object({
    sourceURL: text,
    sourceDate: text,
    quoteReference: text,
    quote: text,
    enforcedBy: z.enum(["code", "modScript", "paper"]),
    archiveTimestamp: optionalText,
  })
)
const constraint = z.object({
  kind: z.enum(["range", "exact", "forbiddenValues", "disabledCommand", "ownership"]),
  minimum: optionalNumber,
  maximum: optionalNumber,
  value: optionalText,
  forbiddenValues: strings.nullish(),
  resetValue: optionalText,
  integer: z.boolean().nullish(),
})
const rule = z.object({
  id: text,
  setting: text,
  constraint,
  serverOwned: z.boolean(),
  advisory: z.boolean(),
  reason: text,
  sources,
})
export const rulesSchema = z.object({
  schemaVersion: z.number(),
  version: text,
  researchedOn: text,
  rulesets: z.array(
    z.object({
      id: text,
      title: text,
      version: text,
      alsoVersions: strings.nullish(),
      mode: z.enum(["stock", "cod2x"]),
      baseID: optionalText,
      scope: text,
      rules: z.array(rule),
      sources,
    })
  ),
  conflicts: z.array(z.object({ id: text, setting: text, rulesetIDs: strings, reason: text, sources })),
}) satisfies z.ZodType<ConfigRulesData>

const change = z.object({
  setting: text,
  suggest: z.object({ stock: text.optional(), cod2x: text.optional() }),
})
export const optimizerSchema = z.object({
  schemaVersion: z.number(),
  version: text,
  rules: z.array(
    change.extend({
      id: text,
      area: z.enum(["movement", "aim", "connection", "visibility"]),
      when: z.enum(["outsideCompetitiveBand", "different", "greaterThan"]),
      additionalChanges: z.array(change).nullish(),
      title: text,
      why: text,
      notice: text,
      evidence: text,
      sources,
      tuneFor: z.array(z.enum(["competitive", "balanced", "bestLooking"])),
    })
  ),
}) satisfies z.ZodType<ConfigOptimizerData>
