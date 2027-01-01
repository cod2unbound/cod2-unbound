import type { ConfigDialect } from "@/core/config-document"
import { ReviewSheet } from "@/components/configs-import"
import { ProfileFiles } from "@/lib/configs-files"
import { loadConfigsData } from "@/lib/configs-data"
import { Configs } from "@/lib/configs"
import { SetupImport } from "@/lib/setup-import"
import { useStore } from "@/lib/use-store"

export { SetupImport }

/* The part of Setup that reads a config. It brings the rules of Configs along, so it loads when a config is chosen. */

export async function openSetupImport(dialect: ConfigDialect): Promise<SetupImport> {
  const { catalog } = await loadConfigsData()
  return new SetupImport(
    new Configs(new ProfileFiles(), dialect, GameConfig.firstRun),
    catalog,
    /Mac/.test(navigator.userAgent)
  )
}

/** Review… in Setup: what is ticked is kept, and written when setup ends. */
export function SetupReview({ own, onClose }: { own: SetupImport; onClose: () => void }) {
  const { review } = useStore(own.importer)
  return (
    review && (
      <ReviewSheet
        importer={own.importer}
        configs={own.configs}
        catalog={own.catalog}
        review={review}
        onKeep={onClose}
      />
    )
  )
}
