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
    // Removing the frame may fire events after the result has settled.
    const abort = lines.find(line => line.startsWith('Aborted('));
    expect(!abort, abort);
    expect(result.next === next, request + ' exited with ' + result.code);
    if (next) {
      expect(lines.some(line => /^Campaign WebGL (\d+)\/\1 linked, \d+ material stages, 0 failed$/.test(line)
        && !line.startsWith('Campaign WebGL 0/')), 'Check the browser shader log.');
    }
    return lines.join('\n');
  }
  try {
    // A soldier's first grenade can load its world model during a VM
    // tick, before the player has picked up a grenade of that type.
    const combat = await stage('test crossroads', 'done', {drive:600, seed:1});
    expect(combat.includes('Drive end 600 outcome 0 blocked 0'), 'Crossroads drive stopped.');
    // A training recording alone must use the same fixed clock as an
    // explicit drive. Include the first variable-pitch footstep.
    const training = '344 0 0 .;';
    const replay = await stage('test moscow', 'done', {training});
    const drive = await stage('test moscow', 'done', {training, drive:345, seed:1});
    const sounds = log => log.match(/^Sound .+ duration .* ms$/gm)?.join('\n');
    expect(replay.includes('Drive client seed 1') && replay.includes('Drive end 345') &&
      sounds(replay) && sounds(replay) === sounds(drive), 'Recording used a different sound clock.');
    // Repeat the same commands with extra draws. The seed clocks audio,
    // so comparing only the final position could hide a repeated event.
    const walk = {training:'141 0 0 w;179 0 0 .;', drive:180, seed:1};
    const normal = await stage('test moscow', 'done', {...walk, measure:true});
    const triple = await stage('test moscow', 'done', {...walk, triple:true});
    const steps = log => log.match(/^(?:tick |Mix |Sound |Footstep |Hit |Shot |Drive end ).+$/gm)?.join('\n');
    expect(normal.includes('Drive end 180 outcome 0 blocked 0') && steps(normal) === steps(triple),
      'Drawing extra pictures changed a command or sound.');
    const pictures = triple.split('\n').filter(line => line.startsWith('Picture ')).map(line => line.split(' '));
    expect(pictures.length === 540, 'Expected three pictures per step.');
    let moving = 0;
    for (let i = 0; i < pictures.length; i++) {
      const row = pictures[i], tick = Math.floor(i / 3) + 1;
      expect(Number(row[1]) === tick && Number(row[2]) === (tick - 1) * 50 + [17, 33, 50][i % 3],
        'Unexpected picture time.');
      if (tick <= 141 || i % 3 === 2) continue;
      const before = pictures[i - i % 3 - 1], after = pictures[i - i % 3 + 2];
      for (const axis of [4, 5]) {
        const a = Number(before[axis]), b = Number(after[axis]);
        if (Math.abs(b - a) < 0.1) continue;
        expect(Math.abs(Number(row[axis]) - (a + (b - a) * (i % 3 + 1) / 3)) < 0.002,
          'The moving camera did not divide the step into thirds.');
        ++moving;
      }
    }
    expect(moving > 10, 'The picture check needs a moving camera.');
    const keys = Array.from({length:20}, (_, i) => i + 4).join(' ');
    const options = '2 3.5 -0.02 0.6 1 ' + keys + ' 1\n';
    for (const bad of [options + 'extra', options.replace(' 4 ', ' 5 '),
                       options.replace(' 6 ', ' 41 '), options.replace('0.6', '1.1'),
                       options.replace('3.5', 'NaN'), options.replace(' 1\n', ' 2\n')]) {
      expect(!windowOptions(bad), 'Invalid window options accepted.');
    }
    const menu = await stage('menu', 'done', {
      observe: module => module.FS.writeFile('/run/options', options)
    });
    expect(menu.includes('Campaign menu checked:'), 'Menu check failed.');
    expect(!await readProfile(db), 'Changing options created a checkpoint.');
    expect(await readProfile(db, 'options') === options, 'Menu options lost.');
    await stage('menu', 'continue', {session:'new 1'});
    let settings;
    const film = await stage('continue', 'continue', {
      session:'continue', observe: module => { settings = module.ENV; }
    });
    expect(settings.COD2_CAMPAIGN_REDUCED === '1' && settings.COD2_CAMPAIGN_KEYS === keys &&
      settings.COD2_CAMPAIGN_SENSITIVITY === '3.5', 'Options lost on mission change.');
    expect(/Briefing ended at tick \d+, \d+ rendered, next moscow/.test(film), 'No handoff to Moscow.');
    expect(/Mix .* peak 0\.[0-9]*[1-9]/.test(film), 'The film mixer was silent.');
    const opening = await stage('continue', 'done');
    const saves = [...opening.matchAll(/^Checkpoint tick (\d+) saved$/gm)];
    const tick = saves.at(-1)?.[1];
    expect(tick && Number(tick) > 0, 'No saved checkpoint.');
    const checkpoint = await readProfile(db);
    const header = new TextDecoder().decode(checkpoint.subarray(0, 256));
    expect(/BD1[01]{13}\0/.test(header), 'Reduced Battle detail missing from checkpoint.');
    await stage('menu', 'continue', {session:'continue', observe: module => {
      module.FS.writeFile('/run/options', options.replace(' 1\n', ' 0\n'));
    }});
    const unchanged = await readProfile(db);
    expect(unchanged.length === checkpoint.length && unchanged.every((v, i) => checkpoint[i] === v),
      'Changing Battle detail rewrote the checkpoint.');
    const resumed = await stage('continue', 'done');
    expect(resumed.includes('Checkpoint tick ' + tick + ' verified') &&
      resumed.includes('Campaign pause and resume checked at tick ' + tick + ' '), 'Continue failed.');
    const before = await readProfile(db);
    const credits = await stage('credits', 'done', {drive:150, seed:0, route:'0 150 0 0 0 0 .;'});
    expect(credits.includes('Drive client seed 0'), 'Missing test player seed.');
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
