import type { ConfigOptimizerData } from "../core/checkup.ts"
import { ConfigCatalog } from "../core/config-catalog.ts"
import type { ConfigCatalogData, ConfigCatalogSetting, ConfigSettingVariant } from "../core/config-catalog.ts"
import { ConfigRules } from "../core/config-rules.ts"
import type { ConfigRulesData } from "../core/config-rules.ts"
import { pageEnv } from "./env.ts"

// The lists the rules work with. They are files beside the page, read when Configs opens for the first time.

interface DataEnvironment {
  readonly fetch: typeof fetch
}

export interface ConfigsData {
  readonly catalog: ConfigCatalog
  readonly rules: ConfigRules
  /** The advice that Check-up can give. */
  readonly optimizer: ConfigOptimizerData
}

async function read<Data>(name: string, env: DataEnvironment): Promise<Data> {
  const response = await env.fetch(name, { credentials: "omit", redirect: "error" })
  if (!response.ok) {
    throw Error(`${name} answered ${response.status}.`)
  }
  const data: Data = await response.json()
  return data
}

/** The list describes the desktop game. In a browser the game starts without a cap, because the display sets the pace. */
export function forBrowser(data: ConfigCatalogData): ConfigCatalogData {
  const uncapped = (variant: ConfigSettingVariant | undefined): ConfigSettingVariant | undefined =>
    variant && {
      ...variant,
      sites: variant.sites.map((site) => ({ ...site, default: { status: "literal", value: 0 } })),
    }
  const own = (setting: ConfigCatalogSetting): ConfigCatalogSetting => {
    const { stock, cod2x } = setting.variants
    return {
      ...setting,
      summary: `${setting.summary} 0 follows your display.`,
      variants: { stock: uncapped(stock), cod2x: uncapped(cod2x) },
    }
  }
  return {
    ...data,
    settings: data.settings.map((setting) => (setting.name === "com_maxfps" ? own(setting) : setting)),
  }
}

let loading: Promise<ConfigsData> | null = null

/** A failed load is forgotten, so Try Again asks for the files once more. */
export function loadConfigsData(env: DataEnvironment = pageEnv): Promise<ConfigsData> {
  loading ??= Promise.all([
    read<ConfigCatalogData>("ConfigCatalog.json", env),
    read<ConfigRulesData>("ConfigRulesets.json", env),
    read<ConfigOptimizerData>("ConfigOptimizer.json", env),
  ])
    .then(([catalog, rules, optimizer]) => ({
      catalog: new ConfigCatalog(forBrowser(catalog)),
      rules: new ConfigRules(rules),
      optimizer,
    }))
    .catch((error: unknown) => {
      loading = null
      throw error
    })
  return loading
}
