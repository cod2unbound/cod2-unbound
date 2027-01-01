// Check authored source, including the CSS emitted by tokens.mjs. Tailwind variants
// such as data-[state=open]: and [&>*+*]: select elements, not arbitrary values.
const checks = [
  [/\dpx\b/i, "pixel length"],
  [/\bstyle\s*=/, "inline style"],
  [/[\w-]+-\[[^\]\n]+\](?![:/])|(?:^|[\s"'\u0060:])\[(?:--)?[a-z][\w-]*:[^\]]+\](?!:)/, "arbitrary value"],
]

const physicalUtility =
  /(?:^|[\s"'\u0060:])-?(?:(?:(?:scroll-)?[pm][lrtb]|left|right|top|bottom)-(?:\d|auto|full|px|safe-|sheet-)|text-(?:left|right)\b|(?:border-[lrtb]|rounded-(?:[bt][lr]|[blrt]))\b)/
const physicalProperty =
  /(?:^|[;{])\s*(?:(?:margin|padding|border)-)?(?:left|right|top|bottom)(?:-(?:width|color|style))?\s*:/

const suppression =
  /(?:\/{2,}|\/\*+|^\s*\*|<!--)\s*(?:@ts-(?:ignore|expect-error|nocheck)|(?:eslint|oxlint)-disable|(?:prettier|oxfmt)-ignore)\b/i

// These are the registry items documented in README.md. Other components in ui/ are authored here.
const registry = new Set(
  [
    "checkbox",
    "dialog",
    "field",
    "input",
    "label",
    "progress",
    "separator",
    "switch",
    "tabs",
    "textarea",
    "toggle",
    "toggle-group",
  ].map((name) => `src/components/ui/${name}.tsx`)
)

export function checkSource(path, text) {
  if (path.startsWith("src/") && /\.[cm]?jsx?$/.test(path)) {
    throw Error(`${path} must use TypeScript.`)
  }

  // Registry components keep their upstream styles. The directive rule applies everywhere.
  const checkStyles = (path === "index.html" || path.startsWith("src/")) && !registry.has(path)
  for (const [index, line] of text.split("\n").entries()) {
    if (suppression.test(line)) {
      throw Error(`${path}:${index + 1} contains a lint or type suppression.`)
    }
    if (!checkStyles) {
      continue
    }
    // Only this one keeps the browser's own password manager out.
    if (path !== "src/components/secret-input.tsx" && /\btype=(?:"password"|\{[^}]*"password")/.test(line)) {
      throw Error(`${path}:${index + 1} has a password field of its own. Use SecretInput.`)
    }
    if (/\.css$/.test(path) && physicalProperty.test(line)) {
      throw Error(`${path}:${index + 1} needs a logical CSS property.`)
    }
    if (physicalUtility.test(line)) {
      throw Error(`${path}:${index + 1} needs an inline start or end utility or its block equivalent.`)
    }
    for (const [pattern, problem] of checks) {
      const match = pattern.exec(line)
      if (match) {
        throw Error(
          `${path}:${index + 1} has a ${problem} (${match[0].trim()}). Use a scale utility or theme token.`
        )
      }
    }
  }
}
