/** The rest of a copy or a download, in words. */
export function timeLeft(seconds: number): string {
  const minutes = Math.round(seconds / 60)
  return minutes < 1
    ? "less than a minute left"
    : `about ${minutes} ${minutes === 1 ? "minute" : "minutes"} left`
}
