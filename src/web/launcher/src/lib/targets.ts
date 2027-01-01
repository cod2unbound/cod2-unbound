// A focus change can cross documents, whose constructors are different.
export function isNode(target: EventTarget | null | undefined): target is Node {
  return (
    target !== null && target !== undefined && "nodeType" in target && typeof target.nodeType === "number"
  )
}

export function isElement(target: EventTarget | null | undefined): target is Element {
  return isNode(target) && target.nodeType === 1
}

export function isHtmlElement(target: EventTarget | null | undefined): target is HTMLElement {
  return isElement(target) && target.namespaceURI === "http://www.w3.org/1999/xhtml"
}
