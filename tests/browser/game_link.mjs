// Exercise the page's actual game-link handler without navigating off the test page.
import {readFileSync} from 'node:fs';
import {test} from 'node:test';
import assert from 'node:assert/strict';
import {runInNewContext} from 'node:vm';

const html = readFileSync(new URL('../../src/web/shell.html', import.meta.url), 'utf8');
const handler = html.slice(html.indexOf('openGameURL('), html.indexOf('gameQuit() {'));

function page(isActive) {
  const opened = [];
  const link = {hidden:true, click() { this.onclick(); opened.push(this.href); }};
  const document = {getElementById(id) { assert.equal(id, 'openGameLink'); return link; }};
  const navigator = {userActivation:{isActive}};
  const {openGameURL} = runInNewContext('({'+handler+'})', {document, navigator, URL});
  return {link, opened, openGameURL};
}

// export-begin: app
const releases = 'https://github.com/cod2unbound/cod2-unbound/releases';

test('the confirmed update opens the release page once during a gesture', () => {
  const {link, opened, openGameURL} = page(true);
  openGameURL(releases);
  assert.deepEqual(opened, [releases]);
  assert(link.hidden);
});

test('a late update request still offers a clickable link', () => {
  const {link, opened, openGameURL} = page(false);
  openGameURL(releases);
  assert(!link.hidden && !opened.length);
  assert.equal(link.textContent, 'Open github.com');
  link.click();
  assert.deepEqual(opened, [releases]);
  assert(link.hidden);
});

// export-end

test('a server link waits for its own click even during an unrelated input', () => {
  const {link, opened, openGameURL} = page(true);
  const target = 'http://example.test:8080/maps/?edition=1';
  openGameURL(target);
  assert(!link.hidden && !opened.length);
  assert.equal(link.textContent, 'Open example.test:8080');
  link.click();
  assert.deepEqual(opened, [target]);
});

test('a rejected request cannot leave a previous destination on screen', () => {
  for (const invalid of ['relative', 'file:///test', 'https://user@example.test/']) {
    const {link, opened, openGameURL} = page(false);
    openGameURL('https://example.test/');
    openGameURL(invalid);
    assert(link.hidden && !opened.length);
  }
});
