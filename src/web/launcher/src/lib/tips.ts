// The page where a player can leave a tip. While `address` is empty the launcher shows nothing about tips anywhere.
// The three launchers have the same address and words (tools/tests/test_tip_page.py).

const address: string = ""

/** The address if it is one of Ko-fi's pages, null for anything else. */
export const tipPage = (value: string): string | null => /^https:\/\/ko-fi\.com\/[A-Za-z0-9_]+$/.test(value) ? value : null

export const tips = {
  page: tipPage(address),
  title: "Free, and staying free",
  before: "If you like CoD2 Unbound, you can ",
  link: "leave a tip",
  after: ". It buys nothing extra.",
  opens: "Opens Ko-fi in a new tab.",
  action: "Leave a Tip",
  contact: { who: "Ko-fi", when: "Only when you click to leave a tip, in Settings › About or What’s New. Your browser opens our tip page there. This page itself sends nothing." },
} as const
