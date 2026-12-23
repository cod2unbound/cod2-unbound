import type {Download} from './hosting.ts';

/** Hand a file to the browser's downloads. */
export function saveFile({name, data}: Download) {
  const link = document.createElement('a');
  link.download = name;
  link.href = URL.createObjectURL(data);
  link.click();
  setTimeout(() => URL.revokeObjectURL(link.href), 30_000);
}
