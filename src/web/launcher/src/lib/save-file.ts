import type { Download } from "./hosting.ts"
import { saveToComputer } from "./save-files.ts"

/** Hand a file of a hosted server to the browser's downloads. */
export const saveFile = ({ name, data }: Download) => saveToComputer(data, name)
