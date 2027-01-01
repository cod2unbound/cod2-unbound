import { cn } from "cn"

/**
 * Browsers without a folder picker for sites read a folder through the field for uploads. Their window and the question after
 * it say "Upload", so the page says first what that means. The rest just open a folder, and nothing is said.
 */
export function FolderWord({
  lead = "Your browser may call this “upload”.",
  always = false,
  className,
}: {
  lead?: string
  /** This choice goes through that field in every browser. */
  always?: boolean
  className?: string
}) {
  if (!always && Cod2Fs.hasFsAccess()) {
    return null
  }
  return <span className={cn("t-help", className)}>{lead} The files stay on this computer.</span>
}
