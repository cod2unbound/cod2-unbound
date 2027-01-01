import assert from 'node:assert/strict';
import test from 'node:test';
import {checkSource} from '../../src/web/launcher/scripts/styles.mjs';

test('launcher screens use the scale and theme, including under variants', () => {
  const screen = 'src/components/home.tsx';
  checkSource(screen, 'data-[size=default]:h-6 [&>*+*]:row-divider rounded-(--radius-field) text-heading');
  assert.throws(() => checkSource(screen, 'md:max-w-[45rem]'), /arbitrary value/);
  assert.throws(() => checkSource(screen, 'focus:[color:red]'), /arbitrary value/);
  assert.throws(() => checkSource(screen, '<div style={{ height }} />'), /inline style/);
  assert.throws(() => checkSource('src/styles/tokens.css', '--radius: 0.5px'), /pixel length/);
});

test('game and touch controls use the theme and the spacing scale', () => {
  const panel = 'src/game/controls.css';
  for (const value of ['#101510dc', '#faf2ce', 'white', 'rebeccapurple', 'rgb(0 0 0 / 0.45)']) {
    assert.throws(() => checkSource(panel, 'background: ' + value + ';'), /colour/, value);
  }
  for (const value of ['0.0625rem', '1em', '0.82rem', '1px']) {
    assert.throws(() => checkSource(panel, 'padding: ' + value + ';'), /length/, value);
  }
  checkSource(panel, 'padding: --spacing(2); color: var(--color-game-notice-text); background: transparent;');
  checkSource('src/styles/game-theme.css', '--color-game-notice-surface: #101510dc;');
});

test('launcher rejects lint and type suppressions even in upstream components and tools', () => {
  for (const [path, directive] of [
    ['src/components/ui/button.tsx', '// @ts-ignore'],
    ['src/lib/env.ts', '/// <reference types="vite/client" />\n// @ts-expect-error reason'],
    ['src/lib/env.d.ts', '/* @ts-nocheck */'],
    ['vite.config.ts', '/* eslint-disable no-console */'],
    ['oxlint.shared.ts', '// oxfmt-ignore'],
    ['src/components/ui/dialog.tsx', '{/* prettier-ignore */}'],
    ['scripts/tokens.mjs', 'run(); // oxlint-disable-line no-console'],
    ['src/components/home.tsx', '{/* oxlint-disable-next-line */}'],
    ['src/components/setup.tsx', '/*\n * eslint-disable-next-line no-console\n */'],
  ]) {
    assert.throws(() => checkSource(path, directive), /suppression/, path);
  }
  checkSource('src/lib/setup.ts', '// TypeScript ignores this field when it is absent.');
  checkSource('src/lib/setup.ts', 'const warning = "Do not use @ts-ignore";');
});

test('launcher runtime modules must stay in TypeScript', () => {
  for (const suffix of ['js', 'jsx', 'mjs', 'cjs']) {
    assert.throws(() => checkSource('src/lib/setup.' + suffix, 'export {}'), /TypeScript/);
  }
  checkSource('scripts/tokens.mjs', 'export {}');
  checkSource('src/lib/setup.ts', 'export {}');
});

test('every covered field is the one that browsers neither save nor fill in', () => {
  const screen = 'src/components/servers.tsx';
  assert.throws(() => checkSource(screen, '<Input type="password" autoComplete="off" />'), /SecretInput/);
  assert.throws(() => checkSource(screen, '<Input type={shown ? "text" : "password"} />'), /SecretInput/);
  checkSource('src/components/secret-input.tsx', 'type={shown ? "text" : "password"}');
  checkSource(screen, '<SecretInput shown={shown} value={password} />');
});

test('launcher styling uses logical properties and inline spacing without flagging ordinary data', () => {
  for (const utility of ['md:pl-3', '-mr-2', 'hover:text-right', 'left-1/2', 'scroll-pr-3', 'short-window:top-4', '-bottom-1', 'mt-3', 'scroll-pb-px', 'border-l', 'rounded-tr-lg']) {
    assert.throws(() => checkSource('src/app.tsx', utility), /inline start or end/);
  }
  for (const style of ['left: 0', '.panel { margin-top: 1rem }', 'border-right-width: 0']) {
    assert.throws(() => checkSource('src/styles/global.css', style), /logical CSS/);
  }
  checkSource('src/app.tsx', 'const entry = {left: 0, right: 2};');
  checkSource('src/app.tsx', 'md:ps-3 -me-2 hover:text-end start-1/2 scroll-pe-3 inset-bs-4 inset-be-1 mbs-3 border-s rounded-se-lg');
  checkSource('src/styles/global.css', '--caption-left: 0; padding-block-start: 1rem;');
});

test('only the named registry components keep upstream styling', () => {
  for (const file of ['button', 'badge', 'dropdown-menu', 'new-panel']) {
    assert.throws(() => checkSource('src/components/ui/' + file + '.tsx', 'h-[24px]'), /arbitrary value|pixel length/);
  }
  checkSource('src/components/ui/dialog.tsx', 'max-w-[calc(100%-2rem)]');
});
