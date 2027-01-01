/** Brave tells every site the same 2 GiB, so that no player can be known by the figure. It allows far more. */
const sameForAll = 2 ** 31

/** What the browser says about this site's room, without a limit where the one it names means nothing. */
export async function siteEstimate(storage: Pick<StorageManager, "estimate">): Promise<StorageEstimate> {
  const { quota, usage } = await storage.estimate()
  return {
    ...(quota !== undefined && quota !== sameForAll && { quota }),
    ...(usage !== undefined && { usage }),
  }
}
