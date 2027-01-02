// The button component can replace onclick when the panel renders. Keep
// one listener on the mounted control, even when Retry Save replaces Reload.
const actions = new WeakMap<HTMLElement, () => void>()

export function setRecoveryAction(button: HTMLElement, action: () => void) {
  if (!actions.has(button)) {
    button.addEventListener("click", () => actions.get(button)?.())
  }
  actions.set(button, action)
}
