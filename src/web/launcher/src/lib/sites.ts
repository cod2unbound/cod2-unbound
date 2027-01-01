// The project's own pages, opened in a new tab.

export const helpAddress = "https://cod2unbound.com/guides"
export const newsPageAddress = "https://cod2unbound.com/whats-new"
export const releaseNotesAddress = "https://github.com/cod2unbound/cod2-unbound/releases"
export const privacyAddress = "https://cod2unbound.com/privacy"

export const openSite = (address: string): void => {
  window.open(address, "_blank", "noopener,noreferrer")
}
