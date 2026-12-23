// What the rest of the page needs to know about Configs before Configs itself is loaded.

export const configsHash = "#configs"

export const isConfigsHash = (hash: string): boolean => hash === configsHash || hash.startsWith(`${configsHash}/`)
