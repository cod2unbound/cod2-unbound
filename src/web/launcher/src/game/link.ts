// A redirect from a server can arrive during an unrelated gesture. Only
// the launcher’s fixed update destination may use the menu’s click.
export function openGameURL(link: HTMLAnchorElement, text: string, releasePage?: string) {
  link.hidden = true
  let url: URL
  try {
    url = new URL(text)
  } catch {
    return
  }
  if (!["https:", "http:"].includes(url.protocol) || url.username || url.password) {
    return
  }
  link.href = url.href
  link.textContent = "Open " + url.host
  link.onclick = () => {
    link.hidden = true
  }
  if (url.href === releasePage && navigator.userActivation?.isActive) {
    link.click()
    return
  }
  link.hidden = false
}
