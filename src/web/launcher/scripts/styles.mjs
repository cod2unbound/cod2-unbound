// Check authored source, including the CSS emitted by tokens.mjs. Tailwind variants
// such as data-[state=open]: and [&>*+*]: select elements, not arbitrary values.
const checks = [
  [/\dpx\b/i, "pixel length"],
  [/\bstyle\s*=/, "inline style"],
  [/[\w-]+-\[[^\]\n]+\](?![:/])|(?:^|[\s"'\u0060:])\[(?:--)?[a-z][\w-]*:[^\]]+\](?!:)/, "arbitrary value"],
]

const suppression =
  /(?:\/{2,}|\/\*+|^\s*\*|<!--)\s*(?:@ts-(?:ignore|expect-error|nocheck)|(?:eslint|oxlint)-disable)\b/i

export function checkSource(path, text) {
  if (path.startsWith("src/") && /\.[cm]?jsx?$/.test(path)) {
    throw Error(`${path} must use TypeScript.`)
  }

  // Registry components keep their upstream styles. The directive rule applies everywhere.
  const checkStyles =
    (path === "index.html" || path.startsWith("src/")) && !/^src\/components\/ui\/[^/]+\.tsx$/.test(path)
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
    if (
      /\.css$/.test(path) &&
      /(?:^|[;{])\s*(?:(?:margin|padding|border)-)?(?:left|right|top|bottom)(?:-(?:width|color|style))?\s*:/.test(
        line
      )
    ) {
      throw Error(`${path}:${index + 1} needs a logical CSS property.`)
    }
    if (
      /(?:^|[\s"'\u0060:])-?(?:(?:pl|pr|ml|mr|scroll-pl|scroll-pr|scroll-ml|scroll-mr|left|right)-(?:\d|auto|full|px)|text-(?:left|right)\b)/.test(
        line
      )
    ) {
      throw Error(`${path}:${index + 1} needs an inline start or end utility.`)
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
