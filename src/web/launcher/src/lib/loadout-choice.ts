import { ProfileFiles } from "./configs-files.ts"
import { Configs } from "./configs.ts"

/** Makes a loadout the one for the next game, by the rules of Configs. Answers why it couldn't, or null. */
export async function chooseLoadout(id: string): Promise<string | null> {
  const configs = new Configs(new ProfileFiles(), "cod2x")
  await configs.use(id)
  const { failure } = configs.state
  return failure && `${failure.title}. ${failure.message}`
}
