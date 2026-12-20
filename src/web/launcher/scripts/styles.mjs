// Check authored source, including the CSS emitted by tokens.mjs. Tailwind variants
// such as data-[state=open]: and [&>*+*]: select elements, not arbitrary values.
const checks = [
  [/\dpx\b/i, 'pixel length'],
  [/\bstyle\s*=/, 'inline style'],
  [/[\w-]+-\[[^\]\n]+\](?![:/])|(?:^|[\s"'\x60:])\[(?:--)?[a-z][\w-]*:[^\]]+\](?!:)/, 'arbitrary value'],
];

export function checkStyles(path, text) {
  // The unmodified shadcn registry files keep their upstream utility classes.
  if (/^src\/components\/ui\/[^/]+\.tsx$/.test(path)) return;
  for (const [index, line] of text.split('\n').entries()) {
    for (const [pattern, problem] of checks) {
      const match = pattern.exec(line);
      if (match) throw Error(`${path}:${index + 1} has a ${problem} (${match[0].trim()}). Use a scale utility or theme token.`);
    }
  }
}
