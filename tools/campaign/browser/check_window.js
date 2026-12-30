/* Optional integration check. Run in the isolated page after choosing the
   local game and catalogue. Never use the player's checkpoint database. */
(async function checkWindow() {
  const files = pickedFiles();
  const name = 'campaign-check-' + crypto.randomUUID();
  const db = await openProfile(name);
  function expect(condition, message) {
    if (!condition) throw Error(message);
  }
  async function stage(request, next, options = {}) {
    const lines = [];
    const result = await runStage(db, files, request, {
      ...options, log: line => lines.push(line)
    });
    expect(result.next === next, request + ' exited with ' + result.code);
    if (next) {
      expect(lines.some(line => /^Campaign WebGL (\d+)\/\1 linked, \d+ material stages, 0 failed$/.test(line)
        && !line.startsWith('Campaign WebGL 0/')), 'Check the browser shader log.');
    }
    return lines.join('\n');
  }
  try {
    expect((await stage('menu', 'done')).includes('Campaign menu checked:'), 'Menu check failed.');
    await stage('menu', 'continue', {session:'new 1'});
    const film = await stage('continue', 'continue', {session:'continue'});
    expect(/Briefing ended at tick \d+, \d+ rendered, next moscow/.test(film), 'No handoff to Moscow.');
    expect(/Mix .* peak 0\.[0-9]*[1-9]/.test(film), 'The film mixer was silent.');
    const opening = await stage('continue', 'done');
    const saves = [...opening.matchAll(/^Checkpoint tick (\d+) saved$/gm)];
    const tick = saves.at(-1)?.[1];
    expect(tick && Number(tick) > 0, 'No saved checkpoint.');
    await stage('menu', 'continue', {session:'continue'});
    const resumed = await stage('continue', 'done');
    expect(resumed.includes('Checkpoint tick ' + tick + ' verified') &&
      resumed.includes('Campaign pause and resume checked at tick ' + tick + ' '), 'Continue failed.');
    const before = await readProfile(db);
    const credits = await stage('credits', 'done', {drive:150});
    const after = await readProfile(db);
    expect(credits.includes('Drive end 150') && before.length === after.length &&
      before.every((v, i) => after[i] === v), 'Credits changed the saved game.');
    const old = before.slice();
    old[8] ^= 1;
    await publish(db, old, false);
    const error = await stage('menu', null);
    const kept = await readProfile(db);
    expect(error.includes('different version') && kept.length === old.length &&
      old.every((v, i) => kept[i] === v), 'A different save version was accepted or overwritten.');
    return 'PASS campaign window, Continue at tick ' + tick;
  } finally {
    db.close();
    indexedDB.deleteDatabase(name);
  }
})();
