// Builds the launcher's screens into dist/, the files CMake and tools/web/pair_site.py copy beside the game.
//   node scripts/build.mjs           check the tokens, then build into dist/
//   node scripts/build.mjs --check   build into a temporary folder and fail unless dist/ is exactly that build
// dist/ is committed, so a build of the game needs neither Node nor this folder's packages.
import {checkStyles} from './styles.mjs';
import {execFileSync} from 'node:child_process';
import {mkdtempSync, readdirSync, readFileSync, rmSync, statSync} from 'node:fs';
import {tmpdir} from 'node:os';
import {join} from 'node:path';
import {fileURLToPath} from 'node:url';

const root = fileURLToPath(new URL('../', import.meta.url));
const check = process.argv.includes('--check');
const vite = join(root, 'node_modules', 'vite', 'bin', 'vite.js');

execFileSync(process.execPath, [join(root, 'scripts', 'tokens.mjs'), '--check'], {stdio: 'inherit', cwd: root});

function files(folder, prefix = '') {
  return readdirSync(folder).sort().flatMap(name => {
    const path = join(folder, name);
    return statSync(path).isDirectory() ? files(path, prefix + name + '/') : [prefix + name];
  });
}

for (const path of ['index.html', ...files(join(root, 'src'), 'src/')]) {
  if (/\.(css|html|tsx?)$/.test(path)) checkStyles(path, readFileSync(join(root, path), 'utf8'));
}

const out = check ? mkdtempSync(join(tmpdir(), 'cod2-launcher-')) : join(root, 'dist');
try {
  execFileSync(process.execPath, [vite, 'build', '--logLevel', 'error'], {
    stdio: 'inherit', cwd: root, env: {...process.env, LAUNCHER_OUT_DIR: out, NODE_ENV: 'production'},
  });
  if (check) {
    const want = files(out), have = files(join(root, 'dist'));
    const differ = [...new Set([...want, ...have])].filter(name =>
      !want.includes(name) || !have.includes(name) ||
      !readFileSync(join(out, name)).equals(readFileSync(join(root, 'dist', name))));
    if (differ.length) {
      console.error('dist/ is not the build of these sources: ' + differ.join(', ') + '. Run: node scripts/build.mjs');
      process.exitCode = 1;
    } else console.log('dist/ matches a fresh build (' + want.join(', ') + ')');
  } else console.log('built dist/: ' + files(out).join(', '));
} finally {
  if (check) rmSync(out, {recursive: true, force: true});
}
