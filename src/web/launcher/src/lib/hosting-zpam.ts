/* zPAM for a hosted server: which version its project offers, and its files, checked before they are kept. */
import {hex, latin1} from '../core/bytes.ts';
import {IwdDirectory} from '../core/iwd-directory.ts';
import type {ZpamRelease} from '../core/zpam-release.ts';
import {newestZpam, zpamReleasesUrl} from '../core/zpam-release.ts';
import type {Chosen} from './hosting-files.ts';

type Fetch = typeof fetch;
const plain: RequestInit = {cache: 'no-store', credentials: 'omit', referrerPolicy: 'no-referrer'};

/** The newest release of zPAM 3 (the original game) or 4 (CoD2x). It throws a sentence to show. */
export async function findZpam(line: 3 | 4, fetch: Fetch): Promise<ZpamRelease> {
  let listing: Uint8Array;
  try {
    const reply = await fetch(zpamReleasesUrl, {...plain, signal: AbortSignal.timeout(15000)});
    if (!reply.ok) throw Error();
    listing = new Uint8Array(await reply.arrayBuffer());
  } catch { throw Error('The zPAM project’s releases on GitHub couldn’t be reached. Check your connection and try again.'); }
  const release = newestZpam(line, listing);
  if (!release) throw Error('The zPAM project’s releases don’t list a download with a checksum right now.');
  return release;
}

/** Where this site passes the release on: GitHub doesn't let another site's page read its downloads. */
export function zpamAddress(release: ZpamRelease, home: string): string {
  const [tag = '', asset = ''] = new URL(release.url).pathname.split('/').slice(-2);
  return new URL(`/zpam/release/${tag}/${asset}`, home).href;
}

export async function getZpam(release: ZpamRelease, {fetch, home, signal, onBytes}: {
  fetch: Fetch; home: string; signal: AbortSignal; onBytes: (received: number) => void;
}): Promise<{version: string; template: string; parts: Chosen['parts']}> {
  const reply = await fetch(zpamAddress(release, home), {...plain, redirect: 'error', signal});
  if (reply.status === 404) throw Error('This site can’t pass on zPAM’s download.');
  if (!reply.ok || !reply.body) throw Error('The zPAM download was refused. Try again later.');
  const chunks: BlobPart[] = [];
  let received = 0;
  const reader = reply.body.getReader();
  for (let {done, value} = await reader.read(); !done; {done, value} = await reader.read()) {
    received += value!.length;
    if (received > release.bytes) {
      await reader.cancel();
      throw Error('The zPAM download is larger than its release says, so it wasn’t kept.');
    }
    chunks.push(value!);
    onBytes(received);
  }
  const archive = new Blob(chunks);
  const sum = hex(new Uint8Array(await crypto.subtle.digest('SHA-256', await archive.arrayBuffer())));
  if (received !== release.bytes || sum !== release.sha256)
    throw Error('The zPAM download doesn’t match the checksum its release publishes, so it wasn’t kept.');
  // Only plain files with the expected names leave the archive.
  const directory = await IwdDirectory.open(archive);
  const parts: Chosen['parts'] = [];
  for (const name of directory?.names ?? []) {
    if (!/^main\/zpam[A-Za-z0-9_.]*\.iwd$/i.test(name)) continue;
    const file = await directory!.file(name, 1024 ** 3);
    if (!file) throw Error('The zPAM download couldn’t be unpacked.');
    parts.push({path: 'main/' + name.slice(5), file});
  }
  const config = await directory?.file('main/server.cfg', 1024 ** 2);
  if (!config || !parts.length) throw Error('The zPAM download doesn’t hold the files a server needs.');
  return {version: release.version, template: latin1(new Uint8Array(await config.arrayBuffer())), parts};
}
