// Optional late Continue check. Supply the test player's Moscow recording
// in play.training_input format. Never open the player's database.
async function checkResume(training) {
  const files = pickedFiles();
  const name = 'campaign-resume-' + crypto.randomUUID();
  let db = await openProfile(name);
  async function stage(request, next, options = {}) {
    const lines = [];
    const result = await runStage(db, files, request, {
      session:'continue', ...options,
      log(line) {
        if (/^(Checkpoint tick|Drive end|Campaign WebGL)/.test(line)) lines.push(line);
      }
    });
    if (result.next !== next ||
        !lines.some(line => /^Campaign WebGL ([1-9]\d*)\/\1 linked, \d+ material stages, 0 failed$/.test(line)))
      throw Error('Check the campaign log for ' + request + ' (exit ' + result.code + ').');
    return lines;
  }
  try {
    await stage('menu', 'continue', {session:'new 1'});
    await stage('continue', 'continue');
    // Play beyond the first rifle trace that can load a previously
    // unseen model during replay. Allow time for the save to commit.
    const rows = training.split(';').filter(row => row && parseInt(row, 10) < 5339);
    rows.push('5339 0 0 .');
    const played = await stage('continue', 'done', {training:rows.join(';') + ';'});
    const save = played.filter(line => line.endsWith(' saved')).at(-1);
    const tick = Number(save?.split(' ')[2]);
    if (!(tick > 5225)) throw Error('Recording did not reach a late Moscow checkpoint.');
    db.close();
    db = await openProfile(name);
    await stage('menu', 'continue');
    const resumed = await stage('continue', 'done', {training:(tick + 20) + ' 0 0 .;'});
    if (!resumed.includes('Checkpoint tick ' + tick + ' verified') ||
        !resumed.includes('Drive end ' + (tick + 21) + ' outcome 0 blocked 0'))
      throw Error('Failed to resume the late Moscow checkpoint.');
    return 'PASS Moscow Continue at tick ' + tick;
  } finally {
    db.close();
    indexedDB.deleteDatabase(name);
  }
}
