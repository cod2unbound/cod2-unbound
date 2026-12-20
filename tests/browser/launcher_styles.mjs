import assert from 'node:assert/strict';
import test from 'node:test';
import {checkStyles} from '../../src/web/launcher/scripts/styles.mjs';

test('launcher screens use the scale and theme, including under variants', () => {
  const screen = 'src/components/home.tsx';
  checkStyles(screen, 'data-[size=default]:h-6 [&>*+*]:row-divider rounded-(--radius-field) text-heading');
  assert.throws(() => checkStyles(screen, 'md:max-w-[45rem]'), /arbitrary value/);
  assert.throws(() => checkStyles(screen, 'focus:[color:red]'), /arbitrary value/);
  assert.throws(() => checkStyles(screen, '<div style={{ height }} />'), /inline style/);
  assert.throws(() => checkStyles('src/styles/tokens.css', '--radius: 0.5px'), /pixel length/);
  checkStyles('src/components/ui/button.tsx', 'h-[24px]');
});
