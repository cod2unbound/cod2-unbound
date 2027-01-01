// Days as the shared files write them, 2026-12-23, always in UTC.

export const dayOf = (date: Date): string => date.toISOString().slice(0, 10)

export function isDay(text: string): boolean {
  if (!/^\d{4}-\d{2}-\d{2}$/.test(text)) {
    return false
  }
  const date = new Date(`${text}T00:00:00Z`)
  return !Number.isNaN(date.getTime()) && dayOf(date) === text
}

export const dayWords = (day: string, month: "short" | "long"): string =>
  isDay(day)
    ? new Intl.DateTimeFormat("en-GB", { day: "numeric", month, year: "numeric", timeZone: "UTC" }).format(
        new Date(`${day}T00:00:00Z`)
      )
    : day
